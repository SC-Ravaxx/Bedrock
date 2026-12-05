#pragma once
// Crews: players looking for others to play with, listed by Bedrock's
// service and shown on the Community page - what goes to the service, what
// its answers mean and the words a crew is shown with. Nothing here sends or
// draws: src/app/CommunityService.cpp sends, src/gui/CommunityPage.cpp shows.
//
// The service's routes, all under the build's community address
// (communityAddress) and only where the build has one:
//
//     GET  /v1/crews                 the crews live now, newest first
//     POST /v1/crews                 a crew of the player's own:
//         {"handle": "Ravaxx", "discord": ".ravaxx", "name": "Keeger Belt run",
//          "text": "...", "ship": "Argo MOLE", "place": "Nyx - Keeger Belt",
//          "tz": 60, "channel": "LIVE", "version": "3.1.0"}
//       answered 201 {"ok": true, "id": <16 hex>, "token": <32 hex>, "ends": <unix>}
//     POST /v1/crews/<id>/alive      every 5 minutes while it is listed
//     POST /v1/crews/<id>/extend     3 hours again, 12 at most from its post
//     POST /v1/crews/<id>/remove     on Remove, and when Bedrock closes
//       (these three with the header X-Bedrock-Crew: <token>)
//     POST /v1/crews/<id>/report     someone else's crew
//
// Every request carries the installation number's header as the others do
// (unless stats=0), a body {} where it has none. A refusal says why in
// {"ok": false, "error": "...", "code": "<code>"}: the app goes by the status
// and the code, never by the error's words.
#include <cstddef>
#include <ctime>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "DiscordLink.h"

namespace SCMiner {
namespace Crews {

inline constexpr size_t TEXT_MOST = 140;        // characters of a crew's text
inline constexpr size_t NAME_LEAST = 3;         // ...of its name (CONTRACT_voice.md)
inline constexpr size_t NAME_MOST = 32;
inline constexpr size_t SHIP_MOST = 40;         // ...of its ship
inline constexpr size_t PLACE_MOST = 60;        // ...of its place
inline constexpr size_t BODY_MOST = 4 * 1024;   // bytes of a post
inline constexpr size_t LIST_MOST = 100;        // crews in a list
inline constexpr int ZONE_WEST_MOST = -720;     // minutes from UTC a time zone may be
inline constexpr int ZONE_EAST_MOST = 840;
inline constexpr int LIST_SECONDS = 60;         // the list asked for again while the Crews tab shows
inline constexpr int ALIVE_SECONDS = 5 * 60;    // a sign of life while the player's own crew is listed
inline constexpr int CLOSE_MS = 3000;           // the crew removed as Bedrock closes: this long at most
inline constexpr int HOURS = 3;                 // a crew's time from its post, and from an extend
inline constexpr int MOST_HOURS = 12;           // ...extended up to this long after its post at most

// One crew as the list gives it
struct Crew {
    std::string id;        // 16 lowercase hex, the service's
    std::string handle;    // the in-game handle, as Game.log gives it
    std::string discord;   // the Discord name, as it went
    std::string text;      // one line, 1 to 140 characters
    std::string ship;      // "" where Bedrock knew none
    std::string place;     // "" where unknown
    int tz = 0;            // minutes east of UTC: 60 for UTC+1
    std::string channel;   // "LIVE", "PTU" ... or ""
    long long posted = 0;  // Unix seconds
    long long ends = 0;
    // Its handle linked to a Discord account by a code (DiscordLink.h) -
    // `discord` is then that account's name - and the handle's rep; a test
    // crew, which the service lists to test builds alone
    bool linked = false;
    DiscordLink::Rep rep;
    bool test = false;
    // Its name, the crew's title and its voice channel's ("" where a post
    // from before the name has none), and the channel's invite once the bot
    // made it: "https://discord.gg/<code>", "" while it has none
    std::string name;
    std::string voice;
};

// ---- the handle off the game ----------------------------------------------

// Whether a handle has the game's form: 3 to 60 of A-Z a-z 0-9 _ -
bool handleFits(const std::string& handle);
// The handle a line of Game.log gives at login - "<Legacy login response>
// [CIG-net] User Login Success - Handle[Ravaxx] - Time[...]", or the
// character line 5.0 writes without that one: "<AccountLoginCharacterStatus_
// Character> Character: createdAt ... - name Ravaxx - state STATE_CURRENT" -
// or "" on any other line, and where what it names has not the form
std::string handleIn(std::string_view line);

// ---- what is typed --------------------------------------------------------

// The Discord name as it goes, of what was typed: the white space off its
// ends, a leading "@" off, in lower case
std::string discordName(const std::string& typed);
// ...and whether it has Discord's form: 2 to 32 of a-z 0-9 _ . and no ".."
bool discordFits(const std::string& name);
// The text as it goes, UTF-8: one line - line breaks and tabs spaces, no
// other control character - with the white space off both ends
std::string crewText(const std::string& typed);
// How many characters (code points) a UTF-8 text has
size_t characters(const std::string& text);
// Whether a text holds a link as the service sees one, case aside: http://
// or https://, www., discord.gg and its kin, or a word like a domain
// ("crew.gg", "mine-together.com"). A letter beyond ASCII next to such a
// word counts as one of the word's - where the service might not, the
// service says so after the post.
bool hasLink(const std::string& text);
// ...and whether it may hold one where the service saw one and hasLink did
// not: a character beyond ASCII next to such a word as no letter of it. A
// post the service turned down for a link (code "link", for the name and the
// text alike) is told by it which of the two had the link.
bool mayHoldLink(const std::string& text);
// The crew's name as it goes, of what was typed: one line, the white space
// off both ends (as the text)
std::string crewName(const std::string& typed);
// Whether a crew's voice link is one Bedrock opens: "https://discord.gg/" and
// an invite's code of 2 to 32 of A-Z a-z 0-9 -
bool voiceFits(const std::string& link);

// Why what was typed cannot go, if it cannot: no handle off the game yet,
// no Discord name or one without its form, no name, one of fewer than 3 or
// more than 32 characters or with a link in it, no text or more than 140
// characters of it, a link in it
enum class Fault {
    None, NoHandle, NoDiscord, DiscordForm, NoName, NameLength, NameLink, TextEmpty, TextTooLong, Link
};
Fault fault(const std::string& handle, const std::string& typedDiscord, const std::string& typedName,
            const std::string& typedText);

// What goes along with a post - the ship, the place, the time zone and the
// game's channel, in a Crew with these four alone - as the post carries
// them: a ship or place longer than its room, or of more than one line, as
// unknown; a time zone outside -12 h to +14 h as UTC; a channel without its
// form (A-Z and "-", 20 at most) as none. The form shows its metaLine
// before the post goes.
Crew along(const std::string& ship, const std::string& place, int tz, const std::string& channel);

// A crew's post (POST /v1/crews), UTF-8, with along()'s ship, place, time
// zone and channel; "" where fault() says it cannot go
std::string body(const std::string& handle, const std::string& typedDiscord, const std::string& typedName,
                 const std::string& typedText, const std::string& ship, const std::string& place, int tz,
                 const std::string& channel, const std::string& bedrockVersion);

// ---- what the service answers ---------------------------------------------

// The list (GET /v1/crews, 200), read strictly: `read` where the answer is
// {"ok": true, "generated": <unix>, "crews": [...]}. Each crew keeps to the
// contract or is left out (`skipped`) - a member missing, of a wrong type
// or outside its bounds -, members it does not know are passed over, and
// no more than LIST_MOST are taken. A crew's name and voice link may be
// missing (a service from before them): "" then.
struct List {
    bool read = false;
    long long generated = 0;   // the service's clock when it answered
    std::vector<Crew> crews;
    int skipped = 0;
};
List list(const std::string& json);

// The answer to a post (201): the crew's id, its token - the key to alive,
// extend and remove, kept in memory only - and when it ends; `read` only
// where all three have their form
struct Posted {
    bool read = false;
    std::string id;
    std::string token;
    long long ends = 0;
};
Posted posted(const std::string& json);
// The end an answer to alive or extend gives ({"ok": true, "ends": <unix>});
// 0 where it gives none
long long endsOf(const std::string& json);
// The code of a refusal ({"ok": false, ..., "code": "text"}); "" where the
// answer has none
std::string codeOf(const std::string& json);

// What came of a request, by its status (0: no answer came) and the
// refusal's code:
//   Done          2xx
//   NoConnection  no answer, or 5xx: the service not reached or not up to it
//   Limited       429: too many for now
//   Gone          404 gone: no such live crew (ended, removed, hidden)
//   NotYours      403 token: the token is not this crew's
//   AtMost        409 most: extended to its 12 hours already
//   Own           409 own: a report of the sender's own crew
//   Refused       anything else: what was sent does not fit (400 and its
//                 code, 411, 413, 415)
enum class Outcome { Done, NoConnection, Limited, Gone, NotYours, AtMost, Own, Refused };
Outcome outcome(int status, const std::string& code);

// What came of a request about one crew, as the app hands it to the window
struct Answer {
    std::string what;                        // "post", "alive", "extend", "remove" or "report"
    Outcome outcome = Outcome::NoConnection;
    int status = 0;                          // the service's status; 0 where no answer came
    std::string code;                        // a refusal's code: "link", "limited" ...
    std::string id;                          // the crew's
    long long ends = 0;                      // the player's own: when it ends now (0: not said)
    Crew crew;                               // a post that went: the crew as it is listed (listedAs)
};

// What the form says of a post that did not go, by what came of it and the
// refusal's code: the service not reached, too many posts, a link or a word
// of the operator's list in the name or the text, a Discord name, a name or
// a text the service does not take, or turned down for anything else (its
// status shown)
enum class PostRefusal { NoConnection, Limited, Link, Words, Discord, Text, Name, Other };
PostRefusal postRefusal(Outcome outcome, const std::string& code);

// Where a crew's requests go - "/v1/crews/<id>/alive" for "alive"; "" for
// an id without its form - and the header that carries its token
bool idFits(const std::string& id);
std::string path(const std::string& id, const char* what);
std::string tokenHeader(const std::string& token);

// ---- the player's own crew, and the list as the page shows it -------------

// The player's crew as the service lists it once its post went: the handle,
// what was typed as it went, what went along (along()), and the answer's id
// and end - posted HOURS before its end
Crew listedAs(const std::string& handle, const std::string& typedDiscord, const std::string& typedName,
              const std::string& typedText, const Crew& along, const Posted& answer);
// Whether Extend can still move a crew's end: it ends before MOST_HOURS
// after its post (the service answers 409 most there)
bool extendable(const Crew& own);
// The crews the page lists under the player's own: the list as it came,
// newest first, without the crews kept off it this session (`off`: the ones
// reported, and the player's own once it went - see went) and without the
// player's own (`ownId`), which stands on top as LISTED
std::vector<Crew> others(const std::vector<Crew>& listed, const std::set<std::string>& off,
                         const std::string& ownId);
// The player's own crew gone - removed, ended, or no longer theirs: no more
// on top, and kept off the list with the reported ones. The list as it last
// came still holds it, and so may one asked for before the Remove; without
// this it stood there as another's, with Report, until the next list.
void went(Crew& own, std::set<std::string>& off);

// ---- the words a crew is shown with ---------------------------------------

// A time zone by its minutes east of UTC: "UTC", "UTC+1", "UTC\u22125" (a
// minus sign), "UTC+5:30"
std::string zoneWords(int minutesEast);
// How long ago it was posted: "just now", "4 min ago", "1 h 12 min ago", "2 h ago"
std::string agoWords(long long seconds);
// ...and how long it has to go: "ends in 2 h 52 min", "ends in 3 h", "ends
// in 1 min" (minutes rounded up); "ended" where it is over
std::string endsWords(long long seconds);
// The line under a crew's handle: "Argo MOLE  \u00B7  Nyx - Keeger Belt  \u00B7  UTC+1",
// the game's channel last where it is not LIVE's; empty parts left out
std::string metaLine(const Crew& crew);

// ---- the PC's time zone -----------------------------------------------------

// Its offset from UTC at `at`, in minutes east (60 for Central Europe in
// winter): the local time's fields against UTC's
int utcOffsetMinutes(std::time_t at);
// ...the arithmetic of it, for two readings of one moment: rounded to the
// whole minute
int minutesBetween(const std::tm& local, const std::tm& utc);

// ---- where the requests go --------------------------------------------------

// The community address, where the crews and the Discord link go: the dev
// switch's (SCMINER_COMMUNITY_URL) where it is set - an empty one leaves the
// page off, as SCMINER_REFINERY_URL does the refinery service -, else the
// build's own (BEDROCK_COMMUNITY_URL), else the refinery service's
std::string communityAddress(const char* devSwitch, const std::string& built, const std::string& refinery);
// What a build shows of the Community page by its two addresses: the page -
// its entry in the rail - where the community address is not empty, its
// Feedback tab where the refinery service's is not
struct Shown {
    bool page = false;
    bool feedback = false;
};
Shown shownWith(const std::string& community, const std::string& refinery);
// The header of a test request: the service lists test crews to it, and a
// crew posted with it goes to the test channel instead of #crew-finder
inline constexpr const char* TEST_HEADER = "X-Bedrock-Test: 1";
// ...which a build with the developer tools sends on every crews and link request
#ifdef BEDROCK_DEV_TOOLS
inline constexpr bool TEST_BUILD = true;
#else
inline constexpr bool TEST_BUILD = false;
#endif
// A crews or link request's headers: the installation number's (none with
// stats=0), and TEST_HEADER where `test`
std::vector<std::string> headers(std::vector<std::string> install, bool test);

}  // namespace Crews
}  // namespace SCMiner
