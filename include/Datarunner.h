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
    cv::Mat snippet;                // ...that piece of the picture, to show beside it
    bool removed = false;           // taken out by the player
};

// What the picture of a list Bedrock read by itself is made of (watchTerminal):
// the first look cut to the terminal, and the cards later looks added, one
// piece each - every card whole, in the order they came. The picture is laid
// out of them each time rows join (montagePicture): the terminal on the
// left, the cards in columns as high as the picture right of it.
struct Montage {
    cv::Mat terminal;               // the first look's terminal (terminalOf), at the look's own size
    cv::Rect list;                  // where its list stands in it: the cards it showed, whole
    std::vector<cv::Mat> cards;     // one card each (cardPieces), in the order they came
    int frameHeight = 0;            // the looks' height: a 1440 game's picture comes 1080 tall
    bool empty() const { return terminal.empty(); }
};
// A picture at most this many times as wide as high: a viewer showing a
// wider one shrinks its cards past reading (UEX's reviewers)
constexpr double WIDEST = 2.7;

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
    // the game's, `shown` the picture (watchTerminal in Application). The
    // looks at one list go into one picture and one report while they fit
    // (Montage, takeLook); `look` is a look's own picture while it is
    // compared, nothing of a picture
    bool automatic = false;
    Montage montage;
    cv::Mat look;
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
// Bedrock's looks at one list put together (Montage). The terminal on a look
// whose list's cards stand at `cards` (whole): from 2.9 card widths left of
// the list to 0.4 right of it, the look's whole height - on each of his 27
// looks at seven kiosks, the screen within its frame (the frame is 2.2 to 2.8
// card widths left of the list, up to 0.4 right) -; never wider than WIDEST
// times the height, the list and what is right of it kept
cv::Rect terminalOf(const cv::Size& look, const std::vector<cv::Rect>& cards);
// A look's pieces for its cards at `rows` (whole, CommodityCard::whole), one
// card each: never into another of the look's cards (`cards`, whole) - two
// cards apart do not take the one between along. An empty one for a card
// not on the look.
std::vector<cv::Rect> cardPieces(const cv::Size& look, const std::vector<cv::Rect>& cards,
                                 const std::vector<cv::Rect>& rows);
// Where the cards go: right of the terminal, in columns as high as it, top
// to bottom and then the next column, a dark seam between - as many as keep
// the picture within `widest` times its height, in the order given
struct Layout {
    cv::Size size;                  // the picture's
    std::vector<cv::Rect> cards;    // each card's place; fewer than given where the rest do not fit
};
Layout layOut(const cv::Size& terminal, const std::vector<cv::Size>& cards, double widest = WIDEST);
// A list's first look and its cards (whole): the makings of its picture
Montage startMontage(const cv::Mat& look, const std::vector<cv::Rect>& cards);
// ...a later look's cards at `rows` joined, one piece each, where all of
// them fit (layOut) and the look is as high as the first: true. Else
// nothing joins - the look's rows start a picture of their own.
bool addToMontage(Montage& montage, const cv::Mat& look, const std::vector<cv::Rect>& cards,
                  const std::vector<cv::Rect>& rows);
// The picture laid out, at the looks' own size; empty for none
cv::Mat montagePicture(const Montage& montage);
// ...as UEX gets it: at the size a look of the montage's comes at (a 1440
// game's at 1080), one JPEG under UEX's 10 MB. Empty for none.
std::vector<unsigned char> montageForUex(const Montage& montage);
// A look's rows new to the pictures (`fresh`, read off `look`) for the
// list's picture not sent yet, `into` (null: none): they join it where their
// cards fit - true, `fresh` left without rows, the picture laid out anew.
// Else `fresh` is made a picture of its own, the look its terminal: false.
bool takeLook(Shot* into, Shot& fresh, const Shot& look);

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
// all its pictures from `since` on (Unix seconds): a long list fills more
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
// one of their names letter for letter, Check where it is one with a slip or
// two (commodityNamed) and no other comes as near - one the log listed for
// the terminal before one it did not -, Missing otherwise. Its id, 0 none.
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
// The report itself: the rows to send, the game version of the picture's
// channel, the picture's time and the picture
std::string reportBody(const Shot& shot, const std::vector<Sent>& sent, long long now, const std::string& gameVersion,
                       bool production);

}  // namespace Datarunner
}  // namespace SCMiner
