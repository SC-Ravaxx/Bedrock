#pragma once
// DiscordLink: a player's Discord account linked to their in-game handle by
// a code from /link in Bedrock's Discord, and the handle's rep - what goes
// to the service, what its answers mean and the words the rep is shown
// with. Nothing here sends or draws: src/app/CommunityService.cpp sends,
// src/gui/CommunityPage.cpp and src/gui/LinkForm.cpp show.
//
// The routes, under the build's community address:
//
//     POST /v1/link              {"code": "K7QM4P", "handle": "Ravaxx", "version": "3.1.0"}
//       answered 200 {"ok": true, "handle": ..., "discord": ..., "rep": {"plus": n, "minus": n}}
//     GET  /v1/link/<handle>     {"ok": true, "linked": false}, or the link:
//       its handle, Discord name, since, rep and newest reasons (at most 5)
//
// The handle is the one Bedrock read off Game.log, never typed. Rep is
// given in Discord alone: Bedrock never gives or takes it, and has no
// unlink (that is /unlink in Discord).
#include <cstddef>
#include <string>
#include <vector>

namespace SCMiner {

struct JsonValue;

namespace DiscordLink {

inline constexpr size_t CODE_LENGTH = 6;
// The letters a code is made of - no 0 O 1 I L
inline constexpr const char* CODE_LETTERS = "ABCDEFGHJKMNPQRSTUVWXYZ23456789";
inline constexpr size_t CODE_TYPED_MOST = 16;    // characters the form's field takes
inline constexpr size_t BODY_MOST = 4 * 1024;    // bytes of a link's post
inline constexpr size_t RECENT_MOST = 5;         // reasons a handle's link lists
inline constexpr size_t REASON_LEAST = 8;        // characters of a reason
inline constexpr size_t REASON_MOST = 200;
inline constexpr size_t GIVER_MOST = 32;         // ...of a giver's display name

// A handle's rep: the votes for and against it, summed over every Discord
// account ever linked to it
struct Rep {
    long long plus = 0;
    long long minus = 0;
};

// One vote among the newest, as a handle's link lists them
struct Reason {
    int value = 0;          // 1 or -1
    std::string reason;     // one line, 8 to 200 characters
    std::string giver;      // the giver's display name, 1 to 32 characters
    long long at = 0;       // Unix seconds
};

// ---- what is typed --------------------------------------------------------

// The code as it goes, of what was typed: in upper case, white space and
// "-" taken out - and "" where what is left is not 6 of CODE_LETTERS
std::string code(const std::string& typed);
// The link's post (POST /v1/link), UTF-8; "" where the code cannot go
// (code()) or the handle has not the game's form
std::string body(const std::string& typedCode, const std::string& handle, const std::string& bedrockVersion);
// Where a handle's link is asked: "/v1/link/<handle>"; "" for a handle
// without the game's form
std::string statePath(const std::string& handle);
inline constexpr const char* LINK_PATH = "/v1/link";

// ---- what the service answers ---------------------------------------------

// What came of a code sent, by the status (0: no answer came) and the
// refusal's code:
//   Linked        2xx
//   BadCode       404 code: no such live code (wrong, used, or over its 10 minutes)
//   Taken         409 taken: the handle is linked to another Discord account
//   Limited       429: too many tries from this address for now
//   NoConnection  no answer, or 5xx: the service not reached or not up to it
//   Refused       anything else (400 and its code, 411, 413, 415)
enum class Outcome { Linked, BadCode, Taken, Limited, NoConnection, Refused };
Outcome outcome(int status, const std::string& code);

// A link made (the answer of 200), read strictly: `read` only where the
// handle, the Discord name and the rep have their form
struct Linked {
    bool read = false;
    std::string handle;
    std::string discord;
    Rep rep;
};
Linked linked(const std::string& json);

// What came of a code sent, as the app hands it to the window: the outcome
// - a 2xx whose answer has not the contract's form as no connection -, the
// status and a refusal's code, and the link where it was made
struct Sent {
    Outcome outcome = Outcome::NoConnection;
    int status = 0;
    std::string code;
    Linked link;
};
Sent sent(int status, const std::string& json);

// A handle's link (GET /v1/link/<handle>, 200), read strictly: `read` where
// the answer is {"ok": true, "linked": false}, or linked with its handle,
// Discord name, since and rep in form. The newest reasons come newest first;
// one out of form is left out, and no more than RECENT_MOST are taken.
struct State {
    bool read = false;
    bool linked = false;
    std::string handle;     // as Bedrock sent it when the link was made
    std::string discord;    // the linked account's name
    long long since = 0;
    Rep rep;
    std::vector<Reason> recent;
};
State state(const std::string& json);

// A crew's link as GET /v1/crews lists it: "linked", "rep" ({"plus",
// "minus"}) and "test", each false or 0 where the crew has none (a service
// from before the link). False where one of them has not its form.
bool crewLink(const JsonValue& crew, bool& linked, Rep& rep, bool& test);

// ---- the words ------------------------------------------------------------

// Whether a rep is shown at all: plus or minus above 0
bool repShown(const Rep& rep);
// The rep as text: "+12 \u22121" (a minus sign), "+3" alone, "\u22121" alone;
// "" where neither is above 0
std::string repWords(const Rep& rep);
// ...its two parts, each for an ink of its own: "+12" and "\u22121"; "" where 0
std::string plusWords(const Rep& rep);
std::string minusWords(const Rep& rep);
// A vote: "+1" or "\u22121"
std::string valueWords(int value);
// How long ago a reason was given: as a crew's age ("just now", "4 min
// ago", "1 h 12 min ago"), from a day on in days ("1 day ago", "3 days ago")
std::string ageWords(long long seconds);
// A handle as the service keys it: in lower case - two handles that differ
// in case alone are the same one
std::string handleKey(const std::string& handle);
bool sameHandle(const std::string& a, const std::string& b);

}  // namespace DiscordLink
}  // namespace SCMiner
