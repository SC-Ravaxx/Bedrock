#pragma once
// UEX Datarunner: a commodity terminal's prices reported to UEX the way
// SC-Datarunner-UEX goes about it. The player stands at the terminal, picks
// the terminal's own inventory with nothing selected, and takes a picture
// with the game's Print Screen; Bedrock finds it in the game's ScreenShots
// folder, reads it (CommodityTerminal.h) and shows each row beside its piece
// of the picture. Nothing goes until the player has looked at every value
// and clicked Send: then one report goes to UEX's data_submit, with that
// very picture. One picture, one report.
//
// What is here is the part without a window and without the network: which
// channel a screenshot folder belongs to, the rows a picture makes and how
// sure each of their values is, UEX's commodity and terminal for them, what
// still stands in the way of Send, and the record of what went - kept over
// a restart, for UEX's five minutes between two reports of a commodity.

#include "CommodityTerminal.h"
#include "TradeBook.h"
#include "UexReports.h"

#include <opencv2/core.hpp>

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace SCMiner {

class TextLineReader;

namespace Datarunner {

// The game's screenshot folder beside the log it writes:
// <channel>\Game.log -> <channel>\ScreenShots
std::filesystem::path screenshotsBeside(const std::filesystem::path& gameLog);
// The channel a screenshot folder belongs to, as UEX's game versions go:
// "LIVE" for LIVE and HOTFIX (the same servers as LIVE), "PTU" for PTU,
// EPTU and TECH-PREVIEW; "" for a folder that says neither
std::string channelOf(const std::filesystem::path& screenshots);

// UEX's five minutes: a commodity reported at a terminal is not taken
// again from the same player within them (duplicated_report)
constexpr long long COOLDOWN_SECONDS = 5 * 60;
// ...and how old a report's date may be
constexpr long long OLDEST_SECONDS = 30ll * 24 * 3600;
// The cargo box sizes UEX takes, in SCU
bool boxesUexTakes(const std::string& sizes);

// One row of a picture: a commodity's card, as the reader made it out and
// the player has it since
struct Row {
    std::string read;               // the name as read off the picture
    int commodity = 0;              // UEX's id; 0 not known
    std::string name;               // ...and UEX's name for it
    int level = -1;                 // 1 out of stock .. 7 max inventory
    int stock = -1;                 // SCU
    int price = -1;                 // aUEC per SCU
    bool perUnit = false;           // a cargo box was picked: the picture shows one box's price
    // ...one unit of the 1 SCU box: the price on the picture is a SCU's all
    // the same, and perUnit is not set - unless the log lists no 1 SCU box
    // for it, and "Total: 1 SCU" was misread (match)
    bool oneScuBox = false;
    // How sure each value is: Sure as read, or once the player has set or
    // confirmed it; Check to be compared with the picture; Missing to be
    // filled in
    Certainty nameSure = Certainty::Missing;
    Certainty levelSure = Certainty::Missing;
    Certainty stockSure = Certainty::Missing;
    Certainty priceSure = Certainty::Missing;
    std::string boxes;              // the cargo box sizes the log listed for it, "8,16,24,32"; "" none
    cv::Rect card;                  // where it stands on the picture
    cv::Rect whole;                 // ...the card whole, its frame (CommodityCard::whole)
    bool closed = false;            // ...whole on the picture, nothing of it cut (CommodityCard::closed)
    cv::Mat snippet;                // ...that piece of the picture, to show beside it
    bool removed = false;           // taken out by the player
};

// A top-level window above the game's in the z-order, in screen pixels
struct OverWindow {
    cv::Rect rect;
    bool visible = true, minimised = false, cloaked = false;
};
// What lies over the game where a look of it is cut (`cut`, screen pixels):
// Clear - none of the windows above the game (`above`) meets the cut, as
// far as it is visible, not minimised and not cloaked; Bedrock's own count
// too. Covered - one does. Unknown - what lies over it was not told
// (`known` false: no game window, Linux).
enum class View { Clear, Covered, Unknown };
View viewOf(bool known, const std::vector<OverWindow>& above, const cv::Rect& cut);
// The windows above the game's window `game` (its HWND), the nearest first:
// false where that cannot be told - no game window, not Windows
bool windowsOver(void* game, std::vector<OverWindow>& above);

// A picture and what came of it
struct Shot {
    enum class State { Check, Sending, Sent, Partly, Refused, Failed };
    int id = 0;
    std::filesystem::path file;     // the game's own picture: read, never changed
    // Star Citizen can save its screenshots black (seen with HDR on). Then
    // the rows are read off the picture Bedrock took of the game the moment
    // the game's came, and `own` is set; `shown` is where that picture was
    // written for the player to open (debug\uex_pictures), "" where it was
    // not. `black`: the picture read was black - Bedrock had none of its own
    bool own = false;
    bool black = false;
    std::filesystem::path shown;
    // Bedrock's own look at a terminal in use, no Print Screen: no file of
    // the game's, `shown` the picture (watchTerminal in Application). A page
    // of the list: one look of it, cut to the terminal (`cut`, where on the
    // look), with the rows whole on it (takeLook); `look` is a look's own
    // picture while it is compared, nothing of a page
    bool automatic = false;
    cv::Mat look;
    cv::Rect cut;
    // ...what lay over the game when the look was taken (windowsOver: known
    // or not, the windows above it), where the look stood on the screen, and
    // whether nothing lay over its cut (viewOf): only a page off a clear look
    // goes without a click
    bool overKnown = false;
    std::vector<OverWindow> over;
    cv::Point onScreen;
    bool clear = false;
    // ...when its rows last grew, and the newest steady look of its list
    // since that brought it no new row - the app's clock, ms (pageFinal)
    long long grewMs = 0, quietMs = 0;
    // ...its reports gone to UEX without a click (sendFinalPages), whether
    // the last one went so, and from when it may go once more so (Unix
    // seconds; 0 not)
    int autoTries = 0;
    bool autoLast = false;
    long long autoAgainAt = 0;
    long long taken = 0;            // when it was written, Unix seconds
    int width = 0, height = 0;
    std::string channel;            // "LIVE", "PTU"; "" not known
    // The list it shows: 1 BUY (what the terminal sells), 2 LOCAL MARKET
    // VALUE (what it buys); 0 not made out. Sure where read off its tab.
    int side = 0;
    bool sideSure = false;
    std::string shop, place;        // from the game's log, where it had them
    bool matched = false;           // UEX's lists and the log have been asked (match)
    std::vector<std::pair<int, std::string>> terminals;   // UEX's terminals that fit: id, name
    int terminal = 0;               // the one: the only one that fits, or the player's pick
    std::vector<Row> rows;
    std::vector<unsigned char> jpeg;   // the picture as UEX gets it (pictureForUex)
    State state = State::Check;
    std::string note;               // what UEX said, in the window's words
    std::vector<std::string> ids;   // the report ids UEX gave
};

// A picture as UEX gets it with a report: at most 1080 pixels tall - a
// 5120x1440 game comes out 3840x1080, its terminal readable - a JPEG well
// under UEX's 10 MB. Empty for an empty picture.
std::vector<unsigned char> pictureForUex(cv::Mat frame);
// Bedrock's own pictures of a list are pages, as SC-Datarunner-UEX has the
// player take them: each one look of the terminal as it was, cut to the
// terminal - nothing pasted, nothing drawn on it -, its report the rows
// whole on it. The terminal on a look whose list's cards stand at `cards`
// (whole): from 2.9 card widths left of the list to 0.4 right of it, the
// look's whole height - on each of his 27 looks at seven kiosks, the screen
// within its frame (the frame is 2.2 to 2.8 card widths left of the list, up
// to 0.4 right)
cv::Rect terminalOf(const cv::Size& look, const std::vector<cv::Rect>& cards);
// A look's rows whole on it (Row::closed): a card the list's edge cuts goes
// in a page where it stands whole. The rest of `look` as it is.
Shot wholeRowsOf(const Shot& look);
// ...a look's rows UEX has a commodity for (Row::commodity, from match): a
// name read that is none of UEX's - a word lost, "MDICAL S" for MEDICAL
// SUPPLIES while the pointer stands on it - cannot go to UEX and makes no
// page of Bedrock's own. Used once UEX's lists are in. The rest of `look`
// as it is.
Shot namedRowsOf(const Shot& look);
// Whether `look` shows every row of `page` whole, as the page has it: the
// same commodity (the name where either has none), level, stock and price
bool showsAll(const Shot& look, const Shot& page);
// A steady look's rows new to the pages (`fresh`, whole on `look`) for the
// list's open page, `open` (null: none). Where the look shows all of that
// page's rows whole, the page turns to the look - its picture the look's,
// its rows where the look has them - and the new rows join it: true,
// `fresh` left without rows. Else `fresh` is a page of its own, its picture
// that look: false.
bool takeLook(Shot* open, Shot& fresh, const Shot& look);

// A picture read: its rows as the reader made them out, each with its piece
// of the picture, the list it shows, and the picture as UEX gets it. No rows
// where it shows no commodity terminal - or cannot be read. Where the game's
// picture is black (blackPicture), `own` - Bedrock's picture of the game,
// taken when the game's came - is read instead, if there is one.
Shot readPicture(const std::filesystem::path& file, TextLineReader& reader, const cv::Mat& own = cv::Mat());
// ...the same, of a picture in hand (the self-test, the screenshots)
Shot readPicture(const cv::Mat& bgr, TextLineReader& reader);
// The Datarunner at a commodity terminal without Print Screen: Bedrock looks
// at the game every second or two while the log says a terminal is in use.
// The complete rows of a look - a name, the level, the stock and a price per
// SCU made out - that the look before it showed too, letter for letter and
// figure for figure, on the same list of the same shop: rows that stood
// still for two looks, however the list moved around them. The rest of
// `look` as it is.
Shot steadyRowsOf(const Shot& look, const Shot& before);
// ...a look's complete rows that no picture of the same shop's same list has
// from `since` on (Unix seconds), not one the player took out either: a
// picture of its own for them. Where both rows have UEX's commodity, it
// decides - a name read another way, or its second line missed, is the same
// commodity; else the names. A list not made out (side 0) may be either.
// The rest of `look` as it is; no rows where none is new.
Shot newRowsOf(const Shot& look, const std::vector<std::shared_ptr<Shot>>& shots, long long since);
// The lists the player sent or put away while at a terminal, shop and side:
// whether `shop`'s list on `side` is among them - one not made out (0)
// where either of that shop's is
bool listDone(const std::vector<std::pair<std::string, int>>& done, const std::string& shop, int side);
// Whether a later picture of `shot`'s list - Bedrock's own, of the same
// shop's same list - is still to be checked: sending or putting `shot` away
// leaves the reading of that list going then, not done (listDone)
bool laterPictureOpen(const std::vector<std::shared_ptr<Shot>>& shots, const Shot& shot);
// The rows of a list Bedrock read by itself - the shop's list on `side` - in
// all its pages from `since` on (Unix seconds): a long list fills more
// than one
int listRows(const std::vector<std::shared_ptr<Shot>>& shots, const std::string& shop, int side, long long since);
// How long the list a picture shows is, where the game's log says: the
// wares listed when the terminal's list filled (`fill`, the one at the
// picture's time) - for the BUY list of that very shop only; the log has
// nothing of LOCAL MARKET VALUE. 0 not known.
int listLength(const Shot& shot, const TradeBook::TerminalFill* fill);

// A picture with nothing on it, as Star Citizen saved its screenshots with
// HDR on: nought throughout. A dark scene still has its lights and its HUD.
bool blackPicture(const cv::Mat& bgr);

// The commodity among UEX's a name read off a terminal is: Sure where it is
// one of their names letter for letter - a raw material's by uexRawName -,
// Check where it is one with a slip or two (commodityNamed) and no other
// comes as near - one the log listed for the terminal before one it did not -,
// Missing otherwise. Its id, 0 none.
int matchCommodity(const std::string& read, const std::vector<std::pair<std::string, int>>& names,
                   const std::vector<int>& listed, std::string& name, Certainty& sure);
// UEX's commodities nearest a name read off a terminal, the nearest first:
// what the player picks from when it is not one of them
std::vector<std::pair<std::string, int>> nearestCommodities(const std::string& read,
                                                            const std::vector<std::pair<std::string, int>>& names,
                                                            size_t count);
// Everything about a picture that UEX's lists and the game's log can say:
// each row's commodity, the terminal (the only one that fits, or the ones
// to pick from), and the cargo box sizes the log listed for what the
// terminal sells - they go with the BUY list only (reportBody). `fill` is
// the terminal the log saw fill before the picture was taken; null where
// it saw none.
void match(Shot& shot, const UexDirectory& directory, const TradeBook::TerminalFill* fill);

// What went to UEX, row by row - kept in uex\reported.txt with the refinery
// jobs, a line each: "price|<terminal>|<side>|<commodity>|<sent>|<taken>"
struct Sent {
    int terminal = 0, side = 0, commodity = 0;
    long long sent = 0;             // when it went, Unix seconds
    long long taken = 0;            // when its picture was taken
};
std::string sentKey(const Sent& sent);
bool readSentKey(const std::string& key, Sent& sent);

// Why a row of a picture cannot go now: not at all, as another picture
// taken within UEX's five minutes of this one already carried it to UEX
// (Hold::Sent), or not yet, as it went less than five minutes ago
// (Hold::Wait, `seconds` until it may)
enum class Hold { None, Sent, Wait };
Hold holdOf(const Shot& shot, const Row& row, const std::vector<Sent>& sent, long long now, long long* seconds = nullptr);
// What still stands in the way of Send, in the window's words - "" where
// nothing does
std::string whyNotSend(const Shot& shot, const std::vector<Sent>& sent, long long now);
// The rows that go with Send: neither removed nor held
std::vector<const Row*> rowsToSend(const Shot& shot, const std::vector<Sent>& sent, long long now);
// A visit to a terminal: its pictures - Bedrock's own pages, Print Screen
// pictures - the player goes through as one report on the card, with one
// Send; each still goes to UEX as a report of its own, with its picture.
// Two pictures are of one visit where they are of the same game, taken
// within half an hour of each other, at the same terminal: UEX's, where
// both have one; else the same shop of the game's log, at the same place
// where both have one.
constexpr long long VISIT_SECONDS = 30 * 60;
bool sameVisit(const Shot& a, const Shot& b);
// The visits among `shots` (oldest first), each its pictures by their place
// in `shots`, in that order: a picture joins the first visit with a picture
// of its own visit (sameVisit), else it begins one
std::vector<std::vector<size_t>> visitsOf(const std::vector<const Shot*>& shots);
// ...the visit picture `index` is of; none where there is no such picture
std::vector<size_t> visitOf(const std::vector<const Shot*>& shots, size_t index);
template <class Pointer>
std::vector<const Shot*> shotsOf(const std::vector<Pointer>& shots) {
    std::vector<const Shot*> out;
    for (const auto& shot : shots) out.push_back(&*shot);
    return out;
}
// One Send on the card sends the visit `shown` is of: every picture of it
// with rows to send, each its own report (`send`, oldest first), and those
// with none left - each row removed or on UEX already - go away with them
// (`drop`). Only once nothing stands in the way of any of them: none on its
// way to UEX, each matched to UEX's lists, the game version of its channel
// known, nothing in its way (whyNotSend) - else, and where none has a row to
// send, nothing at all. Picture ids.
struct VisitSend {
    std::vector<int> send, drop;
};
VisitSend visitToSend(const std::vector<std::shared_ptr<Shot>>& shots, int shown, const std::vector<Sent>& sent,
                      long long now, const std::string& liveVersion, const std::string& ptuVersion);
// The note kept beside a report's picture in debug\uex_sent (the same name,
// .txt): the terminal, the list, each row as it went (`rows`, what UEX
// stored), when the picture was taken and the report sent (local and UTC),
// the game version, by a click or without one (`automatic`), and the ids UEX
// gave with their pages on UEX - to find the report there again
std::string sentNote(const Shot& shot, const std::vector<Sent>& rows, const std::vector<std::string>& ids,
                     const std::string& terminalName, const std::string& gameVersion, long long sentAt, bool automatic);
// The report itself: the rows to send, the game version of the picture's
// channel, the picture's time and the picture
std::string reportBody(const Shot& shot, const std::vector<Sent>& sent, long long now, const std::string& gameVersion,
                       bool production);

// Bedrock's own pages go to UEX without a click once final and sure - where
// the player has switched that on (AutoSend::on); any other picture, and
// every page while it is off, waits for Send. Final: a newer page of the
// same list has begun, the looking has ended, or 15 s of steady looks
// brought it no new row.
constexpr long long QUIET_MS = 15000;
bool pageFinal(const Shot& page, const std::vector<std::shared_ptr<Shot>>& shots, bool lookingEnded);
// Sure: Bedrock's own, matched to UEX's lists, nothing in the way of Send
// (whyNotSend), every row UEX's commodity with name, level, stock and price
// Sure and a price per SCU, the terminal and the list known, the game
// version known (`gameVersion`), the account and key without trouble
// (`accountFine`)
bool pageSure(const Shot& page, const std::vector<Sent>& sent, long long now, const std::string& gameVersion,
              bool accountFine);
// What came of a report, for the pages that go without a click: taken; a
// duplicate (the entry UEX names held as sent); turned down for something
// on the page; turned down as every report would be - the account or the
// key (until UEX takes the account again), PTU reports closed (an hour);
// no answer - no connection, a timeout, HTTP 5xx, too many requests
enum class Answer { Taken, Duplicate, AboutPage, Account, PtuClosed, None };
Answer answerOf(bool answered, int httpStatus, const std::string& status, const std::string& said, bool keyTrouble,
                const std::string& accountTrouble);
// How many go: at most 8 reports a visit to a terminal, 30 an hour - the
// rest wait. A page turned down for itself waits for the player; one with
// no answer, or turned down as every report would be, goes once more, 10
// minutes later at the earliest (PTU closed: an hour); nothing is switched
// off.
//
// Whether any goes at all is the player's: sending without a click has a
// switch of its own on the UEX card (`on`), off until he turns it on. While
// it is off no page goes without a click - none for the first time, none
// once more: every page waits for his Send like any other picture and
// counts among the pictures waiting (waitingForPlayer), and the caps have
// nothing to count. Switched on, the pages final and sure go from then on,
// within the caps.
struct AutoSend {
    static constexpr int PER_VISIT = 8;
    static constexpr int PER_HOUR = 30;
    static constexpr long long AGAIN_SECONDS = 10 * 60;
    static constexpr long long PTU_CLOSED_SECONDS = 60 * 60;
    bool on = false;                    // sending without a click switched on (region_config.txt datarunner_auto=1)
    int visit = 0;                      // reports gone without a click this visit
    std::vector<long long> lastHour;    // ...and when each of the last hour went, Unix seconds
    long long ptuClosedUntil = 0;       // PTU reports not taken: PTU pages wait till then
    bool allows(long long now) const;
    void went(long long now);
    void newVisit() { visit = 0; }
    // UEX's answer to a report of `page`, by a click or without one
    void answered(Shot& page, Answer answer, long long now);
    // Switched off while `page`'s report, sent without a click, waits in the
    // app's queue - not gone yet: the page is the player's again, as if it
    // had never been on its way (its Send reports it; switched on again, it
    // may go by itself), and the caps forget it. True where it was such a
    // page; one whose report has gone is left to UEX's answer.
    bool takeBack(Shot& page);
};
// The switch in region_config.txt, beside the Datarunner's own datarunner=:
// datarunner_auto=1 on, =0 off. A file without the line - every install
// from before the switch, its Datarunner on or not - leaves it off.
std::string autoSendLine(bool on);
// ...a line of the file: true where it is the switch's, `on` as it says (1
// on, anything else off)
bool readAutoSendLine(const std::string& line, bool& on);
// What the send rules below go by in one round, the same for both: the
// reports sent, the clock (s), whether the terminal's looking has ended, the
// game versions UEX knows for LIVE and PTU (pageSure), whether UEX takes
// reports from the account, and `left`: the pages that left the list
// (leaveIfOnUex), newer pages of theirs all the same (pageFinal). It holds
// references: built for one call, by the caller's own values.
struct Round {
    const std::vector<Sent>& sent;
    long long now;
    bool lookingEnded;
    const std::string& liveVersion;
    const std::string& ptuVersion;
    bool accountFine;
    const std::vector<std::shared_ptr<Shot>>& left;
};
// The pages to go now, oldest first, each handed to `send` - the Send
// click's own path in the app, a test's hook in the self-test -, as many as
// `guard` lets; true from `send` where it went. Their number. None while the
// switch is off (`guard.on`).
int sendFinalPages(const std::vector<std::shared_ptr<Shot>>& shots, AutoSend& guard, const Round& round,
                   const std::function<bool(Shot&)>& send);
// ...the round's values one by one: the self-test's calls (DatarunnerChecks)
int sendFinalPages(const std::vector<std::shared_ptr<Shot>>& shots, AutoSend& guard, const std::vector<Sent>& sent,
                   long long now, bool lookingEnded, const std::string& liveVersion, const std::string& ptuVersion,
                   bool accountFine, const std::function<bool(Shot&)>& send,
                   const std::vector<std::shared_ptr<Shot>>& left = {});

// At most KEPT pictures wait for the player: with as many waiting, Bedrock
// reads no other picture and makes or turns no page - the reading stops
// until he sends or puts some away. Waiting: every picture but Bedrock's own
// pages still being read (not final, pageFinal - the round's `lookingEnded`
// and `left`) or on their way to UEX by themselves - sure and not sent yet
// (pageSure) while sending without a click is on (`guard.on`), sending or
// sent without a click. A final page unsure, one turned down or waiting for
// its one more try waits; so does a final page sure while the switch is
// off, and any picture sent by a click until it is on UEX (leaveIfOnUex).
constexpr int KEPT = 20;
int waitingForPlayer(const std::vector<std::shared_ptr<Shot>>& shots, const AutoSend& guard, const Round& round);
// ...the round's values one by one: the self-test's calls (DatarunnerChecks)
int waitingForPlayer(const std::vector<std::shared_ptr<Shot>>& shots, const AutoSend& guard,
                     const std::vector<Sent>& sent, long long now, bool lookingEnded, const std::string& liveVersion,
                     const std::string& ptuVersion, bool accountFine,
                     const std::vector<std::shared_ptr<Shot>>& left = {});
// A picture on UEX leaves the list as soon as UEX's answer is in, sent by a
// click or without one: taken, or stopped at a duplicate with each of its
// rows on UEX or held as sent (rowsToSend none) - its copy and note in
// debug\uex_sent stay. Picture `id` goes out of `shots` into `gone`, without
// its pictures: there a page's rows still count among its list's
// (listRows), and it is still a newer page of its list (pageFinal), for half
// an hour. True where it left; one turned down, or with a row still to go,
// stays for the player. (One Send sends every picture of a visit: closing
// each one after it by hand would take the click back.)
bool leaveIfOnUex(std::vector<std::shared_ptr<Shot>>& shots, std::vector<std::shared_ptr<Shot>>& gone, int id,
                  Answer answer, const std::vector<Sent>& sent, long long now);

}  // namespace Datarunner
}  // namespace SCMiner
