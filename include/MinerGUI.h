#pragma once

#define NOMINMAX
#include <Windows.h>
#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011   // Windows 10 2004: shown, but in no capture of the screen
#endif
#include <array>
#include <cmath>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <memory>
#include <optional>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <chrono>
#include <gdiplus.h>
#include "TypeSetting.h"
#include "LangFeed.h"
#include "ColourScheme.h"
#include "GameTelemetry.h"
#include "Wallet.h"
#include "WalletSplit.h"
#include "WalletGoal.h"
#include "PhoneServer.h"
#include "MiningData.h"
#include "MarkerLabel.h"
#include "MiningAdvice.h"
#include "RockContents.h"
#include "RefineryOrders.h"
#include "TradeBook.h"
#include "Datarunner.h"
#include "FabricatorWatch.h"
#include "UexPrices.h"
#include "UexMarket.h"
#include "WhereToBuy.h"
#include "HaloRoute.h"
#include "NoteBook.h"
#include "Plugins.h"
#include "Reputation.h"
#include "Feedback.h"
#include "Crews.h"
#include "TextField.h"
#include "OverlayStrip.h"
#include "HeldKeys.h"

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "dwmapi.lib")

namespace SCMiner {

// What a window looks like under frosted glass, kept from one paint to
// the next: blurring is the dear part of painting glass, and most paints
// (the pointer moving over a sheet, the caret, the live pulse) change
// nothing under it. `key` is a fingerprint of the page a blur was made from;
// a page that comes out the same pixel for pixel is not blurred again. Two
// of them, because the page under glass often goes back and forth between
// two looks - the live pulse, a caret - and each would otherwise throw the
// other one's blur away. Given back as soon as no glass is up, and in
// ~MinerGUI while GDI+ still stands.
struct FrostCache {
    struct Slot {
        std::unique_ptr<Gdiplus::Bitmap> blur;
        std::unique_ptr<Gdiplus::TextureBrush> brush;   // the blur as paint, made when a pane needs it
        std::uint64_t key = 0;
        int w = 0, h = 0;
    };
    Slot slot[2];
    int last = 0;   // the slot used last; the other one is the one to reuse
    void clear() {
        for (Slot& s : slot) {
            s.brush.reset();
            s.blur.reset();
            s.key = 0;
            s.w = s.h = 0;
        }
    }
};

// Forward declaration
class MinerGUI;
struct OreLocation;   // MiningLocations.h
struct WalletPeriodSums;   // WalletPeriods.h
struct ActivitySums;       // WalletActivity.h
class ShopCatalogue;       // ShopSearch.h

// Global instance for the window procedure
inline MinerGUI* g_guiInstance = nullptr;

class MinerGUI {
public:
    MinerGUI();
    ~MinerGUI();

    // Creates the window
    bool initialize(HINSTANCE hInstance);

    // Shows the window
    void show();

    // Hides the window
    void hide();

    // Updates the display with new analysis results.
    // confidence: OCR confidence in percent, or < 0 for manual input.
    // `outOfPlace` says the place the log names explains none of these -
    // then they are shown as they are rather than greyed out of the way,
    // with a word about it: the tables name the ores a place is known for,
    // and a marker can hold one they do not list.
    void updateResults(int signature, const std::vector<AnalysisResult>& results,
                       double confidence = -1.0, bool outOfPlace = false);

    // The game's scan panel is up, and this is what it says. The window swaps
    // to the rock view for as long as it stays up.
    void updateRock(const RockStats& rock);
    // ...and it is gone. Back to the signature view, without anyone clicking.
    void clearRock();
    bool rockInView() const { return rockInView_; }
    // The marker label (MarkerLabel.h; src/gui/MarkerLabelPaint.cpp): its words
    // as the overlay's first row has them, whether the list wants that ore
    // (blinkFor), and its picture - the overlay's card, dot and name at the
    // overlay's text size and opacity, for the DPI of the game's monitor
    std::optional<MarkerLabel::Words> markerLabelWords() const;
    bool markerLabelWanted() const;
    MarkerLabel::Picture paintMarkerLabel(const MarkerLabel::Words& words, bool rim, unsigned dpi);
    int signatureOnShow() const { return currentSignature_; }
    bool pulseOn() const { return pulseOn_; }
    bool overlayInCapturesOn() const { return overlayInCaptures_; }
    // What that rock is made of, as the panel lists it under its figures
    // (RockContents.h): each part's share and its quality. Shown with the
    // rock and gone with it; a list without parts takes the last one off.
    void setRockContents(const RockContents& contents);
    // What the player bought and sold at the commodity terminals, the oldest
    // first (TradeBook): the Ore Finder lists an ore's own under its places
    void setTrades(std::vector<Trade> trades);
    // The work orders the refinery's terminal showed (RefineryOrders), the
    // soonest done first, for the Refinery window's own view of them; and
    // who is told when one is ticked off as collected
    void setRefineryOrders(std::vector<RefineryOrder> orders);
    void setRefineryOrderDoneCallback(std::function<void(const RefineryOrder&)> done) {
        onRefineryOrderDone_ = std::move(done);
    }
    // UEX's prices for the Ore Finder (UexPrices): whether it is asked at all
    // (uex= in region_config.txt), what it said, when the price list was
    // fetched (Unix seconds), and what went wrong the last time it was asked
    // ("" when nothing did). Null prices while nothing has come yet.
    void setUexPrices(bool enabled, std::shared_ptr<const UexPrices> prices, long long fetchedAt,
                      const std::string& note);
    // Whether the Ore Finder is open: UEX is only asked while it is
    bool plannerOpen() const { return planner_ != nullptr && plannerVisible_; }
    // ...or the plugin whose page the main window shows, minimised or not;
    // "" while it shows the plugins' list, another page or the overlay
    std::string pluginPageOpen() const { return pluginPageUp() ? pluginShown_ : std::string(); }
    // The plugins' pages open, for what they fetch: the main window's
    // (pluginPageOpen) and the one a phone or tablet shows
    std::vector<std::string> pluginPagesOpen() const {
        return pluginPagesOpen(pluginPageOpen(), phone_.get(), phonePage_.plugin);
    }
    // ...out of what they are made of: the window's page, the phone's server
    // and the plugin its plugin view shows. A phone's counts while a page
    // asks for that view (PhoneServer::wanted), not after it has gone.
    static std::vector<std::string> pluginPagesOpen(const std::string& window, const PhoneServer* phone,
                                                    const std::string& phonePlugin);
    // The UEX marketplace's listings of an ore (UexMarket.h), and what went
    // wrong asking; null listings while nothing has come
    void setUexMarket(const std::string& ore, std::shared_ptr<const std::vector<UexListing>> listings,
                      long long fetchedAt, const std::string& note);
    // The ore the Ore Finder's UEX tab shows the marketplace for; "" while it shows none
    std::string uexMarketWanted() const;
    // The shops that sell the mining gear - laser heads, modules, gadgets -
    // as UEX lists them (WhereToBuy.h), asked for from the start: the lists
    // that came - null while none has - and what went wrong the last time
    // they were asked for ("" when nothing did); the Gear page drawn anew
    // with them
    void setGearShops(std::shared_ptr<const UexShops> shops, const std::string& note) {
        gearShops_ = std::move(shops);
        gearShopsNote_ = note;
        refreshWalletGoalGear();
        if (gearPage_ && hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
    }
    // The Shops page's catalogue (ShopSearch.h), null while none has come, and
    // why the last ask brought none or no fresh one ("" when it did)
    void setShopCatalogue(std::shared_ptr<const ShopCatalogue> catalogue, const std::string& note) {
        shopCatalogue_ = std::move(catalogue);
        shopCatalogueNote_ = note;
        if (shopsPage_ && hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
    }
    // Whether the Shops page was opened in this run: its lists are read and
    // asked for only then
    bool shopsPageOpened() const { return shopsPageOpened_; }
    // Where the player is, for the order of those shops (nearestFirst): the
    // place as GamePlaces names it ("ARC-L1", "Levski"; "" in open space or
    // before the log has named one) and its system ("Stanton"; "" unknown)
    void setWhereAt(const std::string& place, const std::string& system) {
        const bool moved = place != wherePlace_ || system != whereSystem_;
        wherePlace_ = place;
        whereSystem_ = system;
        if (moved && (gearPage_ || shopsPage_) && hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
        // (and the Aaron Halo's way in sets off from there)
        if (moved && plannerVisible_ && planner_) InvalidateRect(planner_, nullptr, FALSE);
    }
    // The quantum route the player plotted in the star map, from the game
    // log: where it set off and the destination picked, as GamePlaces names
    // them ("" for a start out in space, a destination the map does not
    // know, or no route). Where it crosses the Aaron Halo, the scan page
    // names the band to leave quantum travel in - until the next scan -, and
    // the Ore Finder plans the way in from it.
    void setRoute(const std::string& from, const std::string& to);
    // The player's own conversations there (read with their key): a listing
    // they are talking about says so, and opens at their thread
    void setUexThreads(std::shared_ptr<const UexThreads> threads);
    // Reporting to UEX, as the Ore Finder's Report to UEX shows it
    // (Application::pushUexAccount)
    struct UexAccount {
        bool on = false;
        long long since = 0;         // when the player agreed, Unix seconds
        std::string keyEnd;          // the key's last four characters; "" without a key
        bool keyTrouble = false;     // UEX turned the key away
        std::string accountTrouble;  // ...or the account: "datarunner", "blocked", "unverified" (UexReports)
        std::string note;            // what came of the last report or press
        long long noteAt = 0;
        std::string user;            // the name UEX answered with
        bool hasToken = false;       // the build carries Bedrock's app token: without it nothing is reported
        int keyChanges = 0;          // counts every key kept, so a card waiting for one sees it come
        bool datarunner = false;     // the UEX Datarunner is on (Datarunner.h)
        long long datarunnerSince = 0;
        bool datarunnerAuto = false;  // ...and its pages final and sure go without a click (Datarunner::AutoSend::on)
        bool introOff = false;       // "Don't show next time" ticked under the Datarunner's introduction
    };
    void setUexAccount(const UexAccount& account);
    // What was pressed: 1 a key pasted (the clipboard's text), 2 the key
    // forgotten, 3 agreed - reporting on, 4 declined or switched off, 5 the
    // first start's offer made (whatever came of it), 6 the UEX Datarunner
    // turned on, 7 turned off, 8 its introduction not to come up by itself
    // any more, 9 to come up again, 10 sending without a click switched on,
    // 11 off
    using UexAccountCallback = std::function<void(int action, const std::string& text)>;
    void setUexAccountCallback(UexAccountCallback callback) { onUexAccount_ = std::move(callback); }
    // Where the Datarunner's introduction stands `ms` after it began, each
    // step read for `reads` ms and INTRO_MOVE_MS taken to move on to the
    // next: the step lit, the one it is moving away from (-1 none) and how
    // far (0..1), whether the last step is reached, and when the next change
    // is due (ms since the beginning; 0 none). Pure, for the self-test.
    struct IntroAt {
        int step = 0;
        int from = -1;
        float move = 1.0f;
        bool done = false;
        long long nextMs = 0;
    };
    static IntroAt introAt(long long ms, const std::vector<int>& reads);
    static int introReadMs(size_t characters);   // a step's reading time, by its words' length
    static constexpr int INTRO_MOVE_MS = 800;
    static constexpr int INTRO_LEAD_MS = 1500;   // the first step's, on top of its reading time
    // --screenshot only: the introduction up over the Datarunner's page, the
    // step being read where the clock reaches it (< 0: at the end), the box
    // ticked or not; and put away again, nothing kept
    void datarunnerIntroForShot(int step, bool ticked);
    void closeDatarunnerIntroForShot();
    // At the first start, UEX offered over the main window, once it is free -
    // no other card, no news window (the application calls tickStartCards
    // each tick)
    void offerUex() { uexOfferPending_ = true; }
    // ...and Bedrock explained, once per install (Application::startShows): offered at the start, opened when the
    // window is free - after What's New or the 3.1 tour, before the UEX offer (nextStartCard) - and the app told as
    // it opens, however it was opened (setExplainedShownCallback): opened once, it is not offered again
    void offerExplained() { explainedPending_ = true; }
    void tickStartCards();
    using ExplainedShownCallback = std::function<void()>;
    void setExplainedShownCallback(ExplainedShownCallback callback) { onExplainedShown_ = std::move(callback); }
    // Which of the start's waiting things opens now, one at a time (his word 22 Dec 2026): none while the window is
    // busy - a card over it (What's New), the news window (the 3.1 tour), the overlay -, then Bedrock explained, then
    // the UEX offer. Public for the self-test.
    enum class StartCard { None, Explained, UexOffer };
    static StartCard nextStartCard(bool windowBusy, bool explainedWaiting, bool uexWaiting);
    // UEX Datarunner (Datarunner.h): the pictures of a commodity terminal the
    // player took with the game's Print Screen, waiting for them to be
    // checked, and what came of those sent (Application::pushDatarunner).
    // The foot of the main window says they are waiting; its card shows
    // them a visit to a terminal at a time (Datarunner::visitsOf), all of
    // its rows as one report.
    struct DatarunnerState {
        std::vector<std::shared_ptr<const Datarunner::Shot>> shots;   // oldest first
        std::vector<std::string> blocked;          // per picture: what stands in the way of Send; "" nothing
        std::vector<std::vector<int>> holds;       // per picture and row: Datarunner::Hold
        std::vector<std::string> versions;         // per picture: the game version it is of; "" not known
        std::vector<int> lengths;                  // per picture: its list's length as the game's log has it; 0 not known
        // to pick from: UEX's commodities, and every commodity terminal
        std::shared_ptr<const std::vector<std::pair<std::string, int>>> commodities;
        std::shared_ptr<const std::vector<std::pair<int, std::string>>> terminals;
        bool signUp = false;                       // UEX takes no reports from this account yet
        std::string note;                          // a picture just read that showed no terminal; "" none
        bool reading = false;                      // a terminal in use is being read (no Print Screen)
        int readingShot = 0;                       // ...the id of the picture of the list being read; 0 none yet
        int readingRows = 0;                       // ...the rows of that list in all its pictures; 0 not said
        bool full = false;                         // ...but none of it read: as many wait as are kept (Datarunner::KEPT)
    };
    void setDatarunner(const DatarunnerState& state);
    // Cockpit: Community and Datarunner - the rules their pages lay out by.
    // The names of the Discord card's channel line, split at its middle dots
    static std::vector<std::wstring> channelNames(const std::wstring& line);
    // The Datarunner's status sentence as its light's word and the rest, split
    // at its first " - " (no word where it has none)
    static std::pair<std::wstring, std::wstring> datarunnerStatusParts(const std::wstring& sentence);
    // A crew's panel: its baselines, its buttons' middle and its height under
    // its top, px at 100 %, by how many rows each part takes
    struct CrewPlaces {
        float name = 0, facts = 0, text = 0, status = 0, buttons = 0, height = 0;
    };
    static CrewPlaces crewPlaces(bool named, bool own, int factRows, int textRows, int statusRows);
    // Which row each fact stands in where the next does not fit `room`
    static std::vector<int> wrappedRows(const std::vector<float>& widths, float gap, float room);
    // The foot's words for the Datarunner: while a terminal is read, the
    // rows in the picture of the list being read, out of the list's length
    // where it is known (0 not) - none of it read, as many pictures waiting
    // as are kept (`full`), the reading paused; after, the pictures waiting -
    // with the rows of the one, where it is one. "" for nothing to say.
    static std::wstring datarunnerFootWords(bool reading, int waiting, int rows, int length, bool full = false);
    // The card's READY line: the rows its Send reports, of every picture of
    // the visit (Datarunner::visitToSend)
    static std::wstring datarunnerReadyWords(int rows);
    // What the player did on the card, of the picture with that id: 1 Send,
    // 2 Discard (Close, once sent), 3 a row removed or put back, 4 a row's
    // values to check confirmed, 5 a row's level set (value 1..7), 6 its
    // stock, 7 its price, 8 its commodity (value: UEX's id), 9 the terminal
    // (value: UEX's id), 10 the list (value: 1 BUY, 2 SELL)
    using DatarunnerCallback = std::function<void(int action, int shot, int row, int value)>;
    void setDatarunnerCallback(DatarunnerCallback callback) { onDatarunner_ = std::move(callback); }
    // The card for a screenshot: picture `index`, with a list dropped (5 the
    // levels, 8 the commodities, 9 the terminals) or a value being typed
    // (6 stock, 7 price) at `row`; closed with index -1
    void openDatarunnerForShot(int index, int kind = 0, int row = -1, const std::wstring& entry = L"");

    // ---- Plugins (PluginHost.h): a window of their own ----
    // A plugin as the window lists it: installed, offered by the server, or both
    struct PluginEntry {
        std::string id, name, version, description;
        bool installed = false;
        bool running = false;
        std::string problem;        // why it cannot run, "NOT SIGNED - ..."; "" where it can
        std::string error;          // what stopped it while it ran
        std::string offered;        // the version the server has; "" none
        std::string offeredNeeds;   // ...and the Bedrock that one needs
        std::string offeredText;    // ...and what the server says of it
        bool busy = false;          // being fetched and put in
        bool shown = true;          // on the rail: its Show box ticked
        std::string icon;           // its icon there (plugin.json's "icon"); "" its first letter
        int historyDone = 0, historyAll = 0;   // older logs read, of all; both 0 when done
    };
    // What the window shows of a plugin: its title, the line under it, its pieces
    struct PluginView {
        std::string title, subtitle;
        std::vector<Plugins::UiItem> items;
    };
    using PluginViewCallback = std::function<PluginView(const std::string& id, Plugins::UiState& state)>;
    // A plugin and what to do with it: "install", "remove", "restart", "show"
    // or "hide" (on the rail), or "refresh" with no plugin - the server's
    // list asked for again
    using PluginActionCallback = std::function<void(const std::string& id, const std::string& action)>;
    void setPluginCallbacks(PluginViewCallback view, PluginActionCallback action) {
        pluginView_ = std::move(view);
        pluginAction_ = std::move(action);
    }
    // The plugins, and what the server's list says ("" all well)
    void setPlugins(std::vector<PluginEntry> list, const std::string& serverNote);
    // A plugin's window drawn anew: something in it changed
    void pluginChanged(const std::string& id);
    // A plugin's line for the foot of the main window, for a minute
    void setPluginNote(const std::string& id, const std::string& note);
    void togglePlugins();
    // The window opened on a plugin; "" the list
    void openPlugin(const std::string& id);
    // ...or, as the rail has it, a page of the main window
    void showPluginPage(const std::string& id);

    // ---- the rail: the full window's pages and tools, down its left ----
    // Scan, Gear, Datarunner, Community, Plugins and each plugin are pages of
    // the main window; the others open their windows. Not in the overlay,
    // nor in a phone's picture of the window.
    enum class RailItem {
        Scan, Datarunner, Refinery, Finder, Blueprints, Notes, Plugin, Plugins, Settings, Gear, Community, Wallet,
        Missions, Shops
    };
    // ...a click on one, for a picture (`id`: the plugin's)
    void railPickForShot(RailItem item, const std::string& id = "") { railPick(item, id); }
    // The order the player dragged the tools and plugins into (RailOrder.h),
    // and where a new one goes to be kept
    using RailOrderCallback = std::function<void(const std::vector<std::string>& order)>;
    void setRailOrder(std::vector<std::string> order);
    void setRailOrderCallback(RailOrderCallback callback) { onRailOrder_ = std::move(callback); }
    // ...an item held and dragged onto another's place, for a picture;
    // `drop` lets it go there
    void railDragForShot(const std::string& key, const std::string& onto, bool drop);

    // ---- the Community page: crews, Bedrock's Discord and the feedback ----
    // The player's in-game handle off the game's log (GameHandle.h): a crew
    // of their own goes with it; "" while none is known
    void setCrewHandle(const std::string& handle);
    // What the page asks of Bedrock's service (Crews.h), off the UI thread:
    // the list - when the page opens and every minute while its Crews tab
    // shows -, the player's crew posted with the Discord name, the crew's
    // name and the text as typed, removed ("remove"),
    // and someone else's reported. What came of it comes back through
    // crewsAnswered and crewAnswered.
    struct CrewCalls {
        std::function<void()> list;
        std::function<void(const std::string& discord, const std::string& name, const std::string& text)> post;
        std::function<void(const std::string& what)> own;
        std::function<void(const std::string& id)> report;
    };
    void setCrewCalls(CrewCalls calls) { crewCalls_ = std::move(calls); }
    // The list as the service gave it, or why there is none this time
    // (`outcome` not Done: the last one stays)
    void crewsAnswered(const Crews::List& list, Crews::Outcome outcome);
    // What came of a request about one crew - "post", "alive",
    // "remove" or "report" (Crews::Answer)
    void crewAnswered(const Crews::Answer& answer);
    // What goes along with a post as the application has it now - the
    // ship, the place, the time zone and the channel (Crews::along): the
    // post form shows it
    void setCrewAlong(const Crews::Crew& along);
    // The Discord name the player typed the last time (region_config.txt)
    void setCrewDiscord(const std::string& name) { crewDiscord_ = name; }
    // --screenshot only: the page on a tab (0 the crews, 1 the feedback)
    // with `crews` listed as the service's clock had them at `now` -
    // nothing asked of the service
    void communityForShot(int tab, const std::vector<Crews::Crew>& crews, long long now);
    // ...the post form up (`open`) with the Discord name and the text typed,
    // the caret in `typing` (1 the name, 2 the text, 3 the crew's name) and
    // the post as it stands: 0 not sent, 1 on its way, 2 refused as `answer` says
    void crewFormForShot(bool open, const std::wstring& discord, const std::wstring& text, int typing, int state = 0,
                         const Crews::Answer& answer = {});
    // ...the crew's name typed into the form
    void crewNameForShot(const std::wstring& name);
    // ...the player's own crew listed (an empty id: none listed)
    void ownCrewForShot(const Crews::Crew& crew);
    // ...a crew's Discord name (1) or handle (2) just copied; 0 nothing
    void crewCopiedForShot(const std::string& id, int what);
    // ...the last ask for the list unanswered, the list before it shown
    void crewsRefreshFailedForShot();
    // Whether the build has a community address (Crews::shownWith): the
    // rail has the Community page's entry only then - its Feedback tab is
    // setFeedback's
    void setCommunity(bool available);
    // The Discord link (DiscordLink.h): a code sent for the player's handle,
    // and a handle's link and rep asked - the player's own when the page
    // opens and right after a link, a crew's when its rep is clicked. What
    // came of them comes back through linkAnswered and linkStateAnswered.
    struct LinkCalls {
        std::function<void(const std::string& code)> link;
        std::function<void(const std::string& handle)> ask;
    };
    void setLinkCalls(LinkCalls calls) { linkCalls_ = std::move(calls); }
    void linkAnswered(const DiscordLink::Sent& sent);
    // A handle's link as the service has it; `state` not read: no answer came
    void linkStateAnswered(const std::string& handle, const DiscordLink::State& state);
    // --screenshot only: the link form up (`open`) with the code typed and
    // the link as it stands: 0 not sent, 1 on its way, 2 refused as `answer` says
    void linkFormForShot(bool open, const std::wstring& code, int state = 0, const DiscordLink::Sent& answer = {});
    // ...the player's own handle's link as the service has it (not read: none known)
    void ownLinkForShot(const DiscordLink::State& state);
    // ...a crew's rep unfolded (an empty id: none) with its handle's link
    void repOpenForShot(const std::string& crewId, const DiscordLink::State& state);

    // ---- the Feedback page: a message for the developer (Feedback.h) ----
    // Whether the build carries the service's address - the rail has the
    // page's entry only then -, the game's version as a message carries it
    // (41003; 0 not known) and whether the installation number goes along
    void setFeedback(bool available, int gameVersion, bool installSent);
    // Send clicked: the message and the name as typed, UTF-8, and whether
    // the debug folder goes along (the page's tick). What came of it comes
    // back through feedbackAnswered.
    using FeedbackCallback = std::function<void(const std::string& text, const std::string& name, bool debugFolder)>;
    void setFeedbackCallback(FeedbackCallback callback) { onFeedback_ = std::move(callback); }
    // How far the debug folder's upload is: its bytes out and its size, 0
    // before it starts. The page is drawn again where the MB it shows change.
    void feedbackProgress(std::int64_t sent, std::int64_t total);
    // What came of it: the message's status (0 where no answer came) and its
    // debug folder's
    void feedbackAnswered(const Feedback::Result& result);
    // --screenshot only: the page's fields and state for a picture, nothing
    // sent - what is typed, which field has the caret (0 none, 1 the
    // message, 2 the name), and the state: 0 nothing sent, 1 sending, 2
    // answered with `status`. The tick on, no debug folder's state.
    void feedbackForShot(const std::wstring& text, const std::wstring& name, int typing, int state, int status);
    // ...then the tick, and the debug folder's state: what came of it
    // (answered) or how far its upload is (sending; `total` 0: not begun) -
    // nothing picked, nothing sent
    void feedbackDebugForShot(bool attach, Feedback::DebugOutcome debug, int debugStatus, std::int64_t sent,
                              std::int64_t total);
    // ...and what the fields hold, where the caret stands and what is
    // marked, as one line of text
    std::string feedbackStateForShot() const;
    void paintPluginsTo(HDC hdc);
    // ...a plugin's window for a picture: cards open, a tab and chip
    // picked, a search typed - nothing saved
    void pluginStateForShot(const std::string& id, const std::vector<std::string>& open,
                            const std::map<std::string, int>& picks, const std::map<std::string, std::string>& typed);
    HWND pluginsWindow() const { return plugins_; }
    // Text onto the clipboard, for a plugin; true where it went there
    bool copyText(const std::string& text);

    // What the ship carries. Set once; the rock view can do nothing without it.
    void setLoadout(const MiningLoadout& fit) { loadout_ = fit; }
    void setFittedGadget(const MiningGadget* gadget) { fittedGadget_ = gadget; }
    // One of the player's ships as they fit it: a name of their own, the
    // kind of ship, its heads. A kind can have several fits, such as one
    // Prospector for heavy rocks and one for fiddly ones.
    struct ShipFit {
        std::string name;                        // never empty once read: the ship's own by default
        const MiningShip* ship = nullptr;
        std::vector<MiningLoadout> heads;
        // The game's ids of the hulls it was flown in, newest last (see
        // GameState::hull): sitting down in one of them picks this fit
        std::vector<std::string> hulls;
        bool last = false;                       // the one of its kind flown last
        // Its hull was destroyed with the player in it: the next hull of its
        // kind that no fit knows is taken for the claim that replaced it
        bool lost = false;
        // What a crafted laser this ship carried before prints on itself:
        // put aside when the ship's HUD shows another laser fitted, back on
        // the head when it shows that one again (fitTakes)
        std::vector<std::pair<const MiningLaser*, float>> crafted;
    };
    static constexpr int MAX_FITS = 12;
    static constexpr int MAX_HULLS = 8;           // per fit: a claim makes a new id every so often
    static constexpr int MAX_CRAFTED_KEPT = 4;    // per fit: lasers put aside with a figure of their own
    // loadout.txt, read and written without a window or a file - public for
    // the self-test. Each [ship] section is one fit. The files of before
    // read as fits named after their ship: one section per kind of ship,
    // and before that one ship's heads with no section at all.
    struct LoadoutFile {
        const MiningShip* ship = nullptr;        // ship=: the chosen fit's kind, all an older Bedrock reads
        std::string fit;                         // fit=: the chosen fit, by its name
        const MiningGadget* gadget = nullptr;
        std::vector<ShipFit> fits;
    };
    static LoadoutFile readLoadoutFile(std::istream& in);
    static void writeLoadoutFile(std::ostream& out, const LoadoutFile& file);
    // Whether the Edit ship card has the keys: its crafted % or its title
    // being typed, or one of its lists down (a module slot's, the laser
    // head's). processMessages hands every key to the window then - no
    // shortcut, and no IsDialogMessage, which makes Esc IDCANCEL and closes
    // Bedrock instead of the list. Public for the self-test.
    static bool editShipTakesKeys(bool cardOpen, bool craftedEditing, bool nameEditing, int moduleListSlot,
                                  bool laserListOpen);
    // Whether processMessages' window keys (MainKey) take a key sent to `target`: the main window's and its
    // controls', never a tool window's - its keys are its own, Delete in the Blueprints search deletes there.
    // Public for the self-test.
    static bool shortcutsTake(HWND target, HWND mainWindow);
    // What a key those keys take does: F1 the keys card, O the overlay and back, Delete Bedrock's windows in front
    // (Windows), Ctrl with + - 0 the size, a card's scroll keys and Esc. No other letter: those went on 22 Dec
    // 2026, unused. Public for the self-test.
    enum class MainKey {
        None, KeysCard, Overlay, WindowsInFront, Larger, Smaller, DefaultSize, CardScroll, Escape
    };
    static MainKey mainKeyOf(WPARAM key, bool ctrlDown);
    // A row of Edit ship's module list: what the module does, in the words
    // and order of the Gear page's i (moduleEffects), the parts joined by
    // "  \u00B7  ", led by Active for one that is fired. Public for the
    // self-test.
    static std::wstring moduleListWords(const MiningModule& m);
    // Trims heads to what a ship can fly: its number of hardpoints, heads
    // that fit them, no more modules than slots
    static void fitHeads(const MiningShip& ship, std::vector<MiningLoadout>& heads);
    // `wanted`, or - when another fit (not `except`) has that name - it
    // with " 2", " 3" ... after it
    static std::string uniqueFitName(const std::vector<ShipFit>& fits, const std::string& wanted, int except = -1);
    // A hull destroyed with the player in it: taken off the fit that flew it,
    // which is marked lost. The fit's index, or -1 when no fit knew the hull.
    static int fitLosingHull(std::vector<ShipFit>& fits, const std::string& hull);
    // A hull no fit knows, of `kind`: when exactly one fit of that kind is
    // lost, it is the replacement - given to that fit, which is lost no more.
    // The fit's index, or -1 (known already, no lost fit, or two of them).
    static int takeReplacement(std::vector<ShipFit>& fits, const MiningShip* kind, const std::string& hull);
    // The fit of `kind` with this laser and these modules on its first head:
    // `current` when that is one, else the one of them flown last. -1 when
    // no fit has them.
    static int fitForSeen(const std::vector<ShipFit>& fits, int current, const MiningShip* kind,
                          const MiningLaser* laser, const std::vector<const MiningModule*>& modules);
    // The fit of `kind` that is the ship flown, where none has what its HUD
    // shows: the one the hull the log names belongs to; else the one fit of
    // that kind there is. -1 for a ship of its own - no fit of the kind yet,
    // or a hull none of several has flown - and FIT_UNSURE where there are
    // several and the log has not named the hull yet. It is not guessed: a
    // wrong guess overwrites the other ship's modules, and its hull, once
    // named, goes to the fit the guess made.
    static constexpr int FIT_UNSURE = -2;
    static int fitToAdapt(const std::vector<ShipFit>& fits, int current, const MiningShip* kind,
                          const std::string& hull, const MiningLaser* laser,
                          const std::vector<const MiningModule*>& modules);
    // The fit of `kind` a hull belongs to, or -1
    static int fitOfHull(const std::vector<ShipFit>& fits, const MiningShip* kind, const std::string& hull);
    // How many fits of `kind` have this laser and these modules on their
    // first head
    static int fitsWithSeen(const std::vector<ShipFit>& fits, const MiningShip* kind, const MiningLaser* laser,
                            const std::vector<const MiningModule*>& modules);
    // Whether a ship of this kind can carry that: its own laser where one is
    // built in, a head its mount takes, no more modules than the head has
    // slots - and one head, the only kind of ship whose HUD shows its own
    static bool kindCarries(const MiningShip& kind, const MiningLaser& laser,
                            const std::vector<const MiningModule*>& modules);
    // ...and a fit given what the HUD shows: the laser and the modules on its
    // one head. A crafted laser's bonus stays with its laser - put aside
    // when another is fitted, back when that one returns. False, and
    // nothing changed, when a ship of its kind cannot carry that.
    static bool fitTakes(ShipFit& fit, const MiningLaser& laser, const std::vector<const MiningModule*>& modules);
    // Bedrock's Discord: the address Join on the Community page and the
    // tour's link open - Bedrock's own, which passes it on to the server's
    // invitation, so the invitation can change without a new Bedrock
    static const wchar_t* discordUrl();
    // The address a click of the tour's `kind` opens in the browser; none
    // for a click that stays in Bedrock
    static const wchar_t* tourLinkUrl(int kind);
    // The What's New card's list, every release newest first, as the card draws it (WhatsNew.cpp)
    struct ReleaseLine {
        enum Kind { Version, Group, Item, Note, Gap };
        Kind kind;
        std::wstring text;    // a Version's number
        std::wstring date;    // a Version's
        float gap = 0.0f;     // a Gap's height, px at 100 %
    };
    static std::vector<ReleaseLine> releaseNotes();
    // ...a panel for each release and where its lines start, px at 100 % from the list's top; `rows`: how many
    // each line is wrapped into (a break counts only before a line of its release)
    struct ReleasePanel { float top = 0.0f, height = 0.0f; };
    struct ReleaseLayout { std::vector<ReleasePanel> panels; std::vector<float> tops; float height = 0.0f; };
    static ReleaseLayout layoutReleases(const std::vector<ReleaseLine>& lines, const std::vector<int>& rows);
    static constexpr float RELEASE_ROOM = 400.0f;   // a line's room in a panel, px at 100 %
    // ...and two facts a translation sets in one line, apart at "  \u00B7  " (one without it: all in the first)
    static std::pair<std::wstring, std::wstring> splitAtDot(const std::wstring& words);
    // A laser put on a head - by the HUD or picked on the card: the figure a
    // crafted one prints on itself goes aside with the laser that leaves,
    // into `kept`, and comes back with one that returns
    static void putLaser(std::vector<std::pair<const MiningLaser*, float>>& kept, MiningLoadout& head,
                         const MiningLaser* laser);
    // --screenshot only: put the window into a state worth a picture
    void pickShipForShot(const char* id) {
        if (const MiningShip* kind = shipById(id)) {
            pickShipKind(*kind, true);
            everRead_ = true;
        }
    }
    // ...a second fit of a kind, under a name of its own
    void addFitForShot(const char* id, const char* name) {
        const MiningShip* kind = shipById(id);
        const int added = kind ? addFit(*kind) : -1;
        if (added < 0) return;
        fits_[added].name = uniqueFitName(fits_, name, added);
        pickFit(added, true);
    }
    // ...and the title being typed over, as a new fit opens its card
    void renameFitForShot(const wchar_t* typed) {
        nameEditing_ = true;
        nameEntry_ = typed;
        nameSelected_ = false;
    }
    // ...the title as a new ship's card and a click on it open it: the
    // name marked; and what the field holds, for the shot log
    void startRenameForShot() { startNameEditing(); }
    std::wstring nameEntryForShot() const { return nameEntry_; }
    void stopRenameForShot() { endNameEditing(false); }   // ...and let go, the name as it was
    void showLoadoutForShot(bool open) { showLoadout(open); }
    // What the GUI holds of the gear's shop lists and of the player's place,
    // as the Gear page would read it
    std::shared_ptr<const UexShops> gearShopsForShot() const { return gearShops_; }
    // ...the Shops page's search and list (ShopSegment) as a picture has them
    void shopsForShot(const std::wstring& typed, int segment);
    // ...one of its lists' names clicked; false where it is not drawn
    bool clickShopsForShot(int segment);
    // ...the pointer put on an entry's row, or its Blueprint pill, and clicked
    // where `click` ("" takes the pointer off the page); false where the page
    // shows no such piece
    bool pointShopsForShot(const std::string& item, bool pill, bool click);
    std::string shopsTypedForShot() const { return Chars::toUtf8(Chars::fromWide(shopsTyped_)); }
    std::string whereAtForShot() const { return whereSystem_ + " - " + wherePlace_; }
    // The Gear page for a picture: its list (0 laser heads, 1 modules, 2
    // gadgets) and the item whose shops are unfolded ("" none), at the top
    void gearStateForShot(int tab, const std::string& open);
    // ...a click on one of its pieces (GearHit's kinds and values), through
    // the window's own handler; false where the page shows no such piece
    bool clickGearForShot(int kind, int value);
    // ...the pointer put on one (kind -1: taken off the page), as a move of
    // the mouse leaves it
    bool pointGearForShot(int kind, int value);
    int gearTabForShot() const { return gearTab_; }   // ...and the list it shows
    // ...and what the head shown carries, for the shot log
    std::string gearHeadForShot();
    // Types into the crafted-% field the way a keyboard does: real key
    // messages posted to the window, so they travel the whole path the
    // shortcuts and IsDialogMessage sit on. WM_CHAR delivered straight to
    // the procedure would skip that path.
    void typeCraftedForShot(const wchar_t* text) {
        craftedEditing_ = true;
        SetFocus(hwnd_);
        for (const wchar_t* c = text; *c; c++) {
            const UINT vk = (*c == L'.') ? VK_OEM_PERIOD : (UINT)*c;
            const LPARAM lp = 1 | ((LPARAM)MapVirtualKeyW(vk, MAPVK_VK_TO_VSC) << 16);
            PostMessageW(hwnd_, WM_KEYDOWN, vk, lp);
            PostMessageW(hwnd_, WM_KEYUP, vk, lp | 0xC0000000);
        }
    }
    float craftedForShot() const { return loadout_.craftedPower; }
    // Back to the state a new install opens in: the borderless notice still
    // up, nothing read yet.
    void firstRunForShot() {
        everRead_ = false;
        layoutControls();
    }
    void showShipPickerForShot(bool open) { setShipPickerOpen(open); }
    void showPlacePickerForShot(bool open) { setPlacePickerOpen(open); }
    // The matches the place rules out, opened from the line they fold into
    void matchesOpenForShot(bool open) {
        matchesOpen_ = open;
        if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
    }
    void setHeadForShot(int index, const MiningLoadout& fit) {
        if (index >= 0 && index < (int)heads_.size()) heads_[index] = fit;
        if (index == headShown_) loadout_ = fit;
    }

    // Sets the current star system
    void setCurrentSystem(const std::string& system);
    // The ship Game.log names, shown in the header; "" clears it. hull: which
    // one of its kind, when the log has said (GameState::hull), "" when not
    void setShip(const std::string& label, bool inSeat, const std::string& hull = "");
    // A hull the log says was destroyed with the player in it (GameState::lostHulls)
    void shipLost(const std::string& hull);
    // What the mining HUD of a one-seat ship shows fitted (LoadoutReader):
    // the fit of that kind with this laser and these modules is chosen, and
    // the hull the log names is its own from now on. Where no fit has them
    // and `own` says the reading is sure enough to change one, the ship
    // flown takes them for its own (fitToAdapt, fitTakes): a module swapped
    // on the ship is swapped here.
    // The fit's name - empty, and nothing changed, when none has them and
    // none may or can take them; *changed says a fit was given them.
    std::string setSeenLoadout(const MiningShip& kind, const MiningLaser& laser,
                               const std::vector<const MiningModule*>& modules, bool own = false,
                               bool* changed = nullptr);
    // The laser of the MOLE turret the player sits in, off its HUD
    // (readTurretLaser); null for none, or the pilot's seat. The rock view
    // then speaks to that head: the solo advice, the gadget line and the
    // resistance are its, where they were the safest head's or the card's.
    // The head's place, or -1 where the fit carries no such laser.
    int setTurretLaser(const MiningLaser* laser);
    // ...the turret's head by the seat Game Telemetry names (a MOLE's
    // Turret_Left, _Front, _Right: heads 1, 2, 3), which goes before the
    // HUD's line; -1 none known
    void setTurretSeat(int head);
    int turretSeat() const { return turretSeat_; }
    // Whether the fit's head carries that laser
    bool headCarries(int head, const MiningLaser* laser) const {
        return laser && head >= 0 && head < (int)heads_.size() && heads_[head].laser == laser;
    }
    int headCount() const { return (int)heads_.size(); }
    // Where Game.log puts the player ("Pyro - Monox"), shown in the header
    // as "You are at: ...", and the ore location the results are narrowed
    // to ("Pyro II (Monox)", "" when they are not) for the "not at" notes
    // The two rules that keep the quality slider's marks reachable - the
    // ends of the track and 500, where the item comes out exactly as the
    // shop version. Free-hand only; a snapped slider lands on the eight
    // values the material is mined at instead. Public because the
    // self-test asks them directly: they are arithmetic, and arithmetic
    // that lives in a window procedure never gets checked.
    //
    // magnetQuality: what a pointer `reach` quality-units from a mark reads
    // as. stepQuality: where one press of an arrow key lands, which is
    // never PAST a mark it would cross.
    static int magnetQuality(int quality, int qMin, int qMax, int reach);
    static int stepQuality(int quality, int qMin, int qMax, bool up, bool big);

    // `inSpace`: the ship is in open space, where no ground deposit can be -
    // the note on such a row says so rather than "not in NYX"
    void setPlace(const std::string& line, const std::string& oreLocation, bool inSpace = false);

    // Pumps Windows messages (non-blocking); returns false once the window closed
    bool processMessages();

    // Checks whether the window is still open
    bool isOpen() const;

    // Live mode status (updates the toggle button and the status pill)
    void setLiveModeActive(bool active);

    // Callback when the system selection changes
    using SystemChangedCallback = std::function<void(const std::string&)>;
    void setSystemChangedCallback(SystemChangedCallback callback);

    // The place, set by hand. "" hands it back to the game log. The log is
    // right nearly always and wrong in one way that matters: a hop to
    // something its map cannot name - a marker, a party member, one's own
    // parked ship - leaves the old place standing, and the ore filter with
    // it.
    using PlaceOverrideCallback = std::function<void(const std::string&)>;
    void setPlaceOverrideCallback(PlaceOverrideCallback callback) { onPlaceOverride_ = std::move(callback); }
    void setPlaceOverride(const std::string& placeName) {
        placeOverride_ = placeName;
        if (hwnd_) InvalidateRect(hwnd_, nullptr, TRUE);
    }
    const std::string& placeOverride() const { return placeOverride_; }

    // The box in the Blueprints window that puts Bedrock's marks into the
    // game's own contract texts (GameTexts), and what the last write said
    using GameTextsCallback = std::function<void(bool on)>;
    void setGameTextsCallback(GameTextsCallback callback) { onGameTexts_ = std::move(callback); }
    // ...and the box beside it: the components' class and grade, and the
    // missiles' tracking signal and size, before their names in those texts
    void setGameNamesCallback(GameTextsCallback callback) { onGameNames_ = std::move(callback); }
    // The two boxes wherever they are clicked - Settings > Star Citizen, the
    // Blueprints window, Bedrock explained's page on the language file: the
    // box turned over, the app told its new state through the box's callback
    enum class GameTextBox { Contracts, Names };
    static void gameTextBoxClicked(GameTextBox box, bool& contractsOn, bool& namesOn,
                                   const GameTextsCallback& contracts, const GameTextsCallback& names);
    // ...and a click on that page, `kind` its tour hit: the offer of
    // Bedrock's file ticks each box not ticked yet, a box turns over - both
    // as Settings' boxes do. Public for the self-test.
    static constexpr int TOUR_LANGUAGE_OFFER = 8, TOUR_CONTRACTS_BOX = 9, TOUR_NAMES_BOX = 10;
    static void tourLanguageFileClicked(int kind, bool& contractsOn, bool& namesOn,
                                        const GameTextsCallback& contracts, const GameTextsCallback& names);

    // Each refinery's workload as last seen - by the player at its terminal,
    // or by other players through the service (RefineryShare) - beside its
    // name in the Refinery window
    struct RefineryWorkload {
        int capacity = -1;       // per cent
        int workload = -1;       // 0 light .. 3 extreme
        long long observed = 0;  // UTC seconds
        int sources = 0;
        bool own = false;
    };
    void setRefineryWorkloads(std::map<std::string, RefineryWorkload> workloads);
    // The Refinery window's box that shares them: on or off, and whether the
    // build can share at all (it carries the service's address)
    using RefineryShareCallback = std::function<void(bool on)>;
    void setRefineryShareCallback(RefineryShareCallback callback) { onRefineryShare_ = std::move(callback); }
    void setRefineryShare(bool on, bool available);
    bool refineryShown() const;
    // The Settings window's box that shares rock scans (RockScans), the same way
    using RockShareCallback = std::function<void(bool on)>;
    void setRockShareCallback(RockShareCallback callback) { onRockShare_ = std::move(callback); }
    void setRockShare(bool on, bool available);
    // ...and its General page's languages: the codes there are files for
    // (Lang::available) and the one chosen, "" for English. A click on one
    // goes to the app, which keeps it for the next start; the card says so
    // while the choice is not the language Bedrock started in. No card
    // where there is no file, here or on the server.
    using LanguageCallback = std::function<void(const std::string& code)>;
    void setLanguageCallback(LanguageCallback callback) { onLanguage_ = std::move(callback); }
    // `by`: who translated each of `codes` (Lang::translatorOf), "" where the
    // file names nobody; the card thanks each by name
    void setLanguages(const std::vector<std::string>& codes, const std::string& chosen,
                      const std::vector<std::wstring>& by = {});
    // ...and the card's line on the file of the language in use: its date
    // ("YYYY-MM-DD HH:MM", UTC; "" unknown) and whether a newer one was taken
    // for the next start
    void setLanguageFile(const std::string& date, bool newerTaken) {
        languageFileLine_ = languageFileLine(date, newerTaken);
        if (settings_) InvalidateRect(settings_, nullptr, FALSE);
    }
    static std::wstring languageFileLine(const std::string& date, bool newerTaken);
    // ...the server's list (LangFeed.h): its languages there is no file of here join the chips. One
    // clicked is ticked only once its file has arrived; until then its chip says it is loading, and
    // after a failure a line says why.
    void setServerLanguages(const std::vector<std::string>& listed);
    bool languageOnServer(const std::string& code) const;
    void languageArrived(const std::string& code, const std::wstring& by, bool chosen);
    void languageFailed(const std::string& code, LangFeed::Taken why);
    // ...the card is in view: the app asks for the list then
    bool languagesShown() const { return settingsVisible_ && settingsPage_ == PAGE_GENERAL; }
    // ...a chip clicked (`index` into languagesOffered(), -1 English), and what a chip says
    void languageClicked(int index);
    std::wstring languageChipName(const std::string& code) const;
    const std::vector<std::string>& languagesOffered() const { return languagesOffered_; }
    const std::string& languageChosen() const { return languageChosen_; }
    const std::wstring& languageFailedLine() const { return languageFailedLine_; }
    // At the card's foot a faint line opens the translations folder on
    // GitHub: the file a new language starts from, and the steps
    static constexpr const wchar_t* TRANSLATE_URL = L"https://github.com/SC-Ravaxx/Bedrock/tree/main/translations";
    // How an address goes to the browser: ShellExecuteW (on Linux the
    // shim's, through Qt). The self-test puts its own in.
    using UrlOpener = std::function<void(HWND owner, const wchar_t* url)>;
    static UrlOpener& urlOpener();
    // A place to click in the Settings: kind 0 a set, 1 a colour, 2 the hex
    // field, 3 back to Bedrock's colour, 4 a slider (SettingsSlider), 5 the
    // preview seen as, 6 the phone off, to look at or to use (setPhoneMode),
    // 7 its address copied, 8 a new address for it, 9 rock scans shared, 10
    // a page, 11 Bedrock with the RSI Launcher, 12 refinery workloads
    // shared, 13 the window size a notch down (-1) or up (1) or back to its
    // own (0), 14 Game Telemetry, 15 the marks in the game's contracts, 16
    // the names in its texts, 17 the overlay in captures, 18 the target ping,
    // 19 its sound chosen, 20 its own sound back, 21 a language (-1
    // English), 22 the line to translate Bedrock, 23 the label under the
    // game's signal marker (HIT_MARKER_LABEL)
    struct SettingsHit { Gdiplus::RectF rect; int kind; int value; };
    // The LANGUAGE card laid out from `top` in a column `width` wide; `unit`
    // is a pixel at the window's scale, `chipWidths` each language's chip
    // (English first), `lines` the faint lines under the chips (thanks,
    // "Takes effect"), `linkWidth` the words of the line to translate
    // Bedrock. Public for the self-test.
    struct LanguageCard {
        std::vector<Gdiplus::RectF> chips;
        float linesTop = 0;            // the first faint line
        Gdiplus::RectF translate;      // the line to translate Bedrock, its words and the room round them
        float height = 0;
        std::vector<SettingsHit> hits() const;   // the chips (21) and the line (22)
    };
    static LanguageCard languageCard(float left, float top, float width, float unit,
                                     const std::vector<float>& chipWidths, int lines, float linkWidth);
    // What a click on `hit` opens in the browser: the line to translate
    // Bedrock its folder on GitHub, anything else nothing. True where it
    // opened one.
    static bool openFromSettings(HWND owner, const SettingsHit& hit);
    // ...one clicked, as the shot run shows it (the app is not told)
    void settingsLanguageForShot(const std::string& code) {
        languageChosen_ = code;
        if (settings_) InvalidateRect(settings_, nullptr, FALSE);
    }
    void setGameTexts(bool on, const std::string& note) {
        gameTextsOn_ = on;
        gameTextsNote_ = note;
        if (crafting_) InvalidateRect(crafting_, nullptr, TRUE);
        if (news_) InvalidateRect(news_, nullptr, FALSE);   // Bedrock explained's boxes and the note under them
    }
    void setGameNames(bool on) {
        gameNamesOn_ = on;
        if (crafting_) InvalidateRect(crafting_, nullptr, TRUE);
        if (news_) InvalidateRect(news_, nullptr, FALSE);
    }
    // The Settings' General page: Bedrock opened with the RSI Launcher
    // (LauncherStart) - on or off, whether this system has it, and why a
    // change did not take
    using LauncherStartCallback = std::function<void(bool on)>;
    void setLauncherStartCallback(LauncherStartCallback callback) { onLauncherStart_ = std::move(callback); }
    void setLauncherStart(bool on, bool available, const std::string& note);
    // ...its box that plays a sound for target ores (TargetPing): ticked or
    // not as the app says, and the app told of a click on it
    using TargetPingCallback = std::function<void(bool on)>;
    void setTargetPingCallback(TargetPingCallback callback) { onTargetPing_ = std::move(callback); }
    void setTargetPing(bool on) {
        targetPingOn_ = on;
        if (settings_) InvalidateRect(settings_, nullptr, FALSE);
    }
    // ...and on its Overlay page the box for the label under the game's
    // signal marker (MarkerLabel.h; Windows, and Linux for a game read
    // through X11): ticked or
    // not as the app says, and a click asks the app for the other state. Its
    // words (SettingsWindow.cpp) are drafts the owner sees before a release.
    static const wchar_t* const MARKER_LABEL_TICK;
    static const wchar_t* const MARKER_LABEL_LINE;
    static constexpr int HIT_MARKER_LABEL = 23;
#ifndef _WIN32
    // ...on Linux the box too; while the game is read through the desktop's
    // screen-cast portal without a place for its picture - where no label is
    // made (MarkerLabelX11.h) - its line says so instead
    static const wchar_t* const MARKER_LABEL_LINE_PORTAL;
    void setMarkerLabelPortal(bool portal) {
        if (portal == markerLabelPortal_) return;
        markerLabelPortal_ = portal;
        if (settings_) InvalidateRect(settings_, nullptr, FALSE);
    }
#endif
    using MarkerLabelCallback = std::function<void(bool on)>;
    void setMarkerLabelCallback(MarkerLabelCallback callback) { onMarkerLabel_ = std::move(callback); }
    void setMarkerLabelTick(bool on) {
        markerLabelTickOn_ = on;
        if (settings_) InvalidateRect(settings_, nullptr, FALSE);
    }
    // A click on `hit` with the box `ticked` or not: on the box, the app is
    // told of the other state. Public for the self-test.
    static void markerLabelClicked(const SettingsHit& hit, bool ticked, const MarkerLabelCallback& tell);
    // The room its words have on their one line at `unit`, a pixel at the
    // window's scale: the OVERLAY card's row less tickRow's box and margins
    // (paintSettings). Public for the self-test.
    static float overlayTickWordsRoom(float unit);
    // A font of the overlay or of the marker label, which keep sizes of their
    // own: `px` at 100 % grown by the overlay's text size, at a DPI and Window
    // size (textF), in a picture drawn at `zoom` (the overlay's grip), through
    // fontPixels where it is drawn as the window's fonts go - at 125 % the
    // overlay's 10-px labels were 12.5 px, and at 100 % with the grip at 125 %
    // too. Public for the self-test.
    static float overlayFontPixels(float px, float overlayText, UINT dpi, int uiScale, float zoom = 1.0f) {
        return fontPixelsAtZoom(scaledPixels(px * overlayText, dpi, uiScale), zoom);
    }
    // ...a font of `size` in a picture drawn at `zoom` (a ScaleTransform): its
    // size there, size x zoom, through fontPixels; a size fontPixels leaves as
    // it is stays the same float
    static float fontPixelsAtZoom(float size, float zoom) {
        const float drawn = size * zoom, even = fontPixels(drawn);
        return even == drawn ? size : even / zoom;
    }
    // Whether a match the Scan page shows is a target: a row that blinks
    bool targetOnScanPage() const { return anyWantedResult(); }
    // ...and under the box an own sound in the ping's place (TargetSound.cpp):
    // "Choose sound" opens the file dialog without holding the app up, and
    // the app takes the file chosen (takeTargetSoundPick, once a round); it
    // says what is in use - the file's name, "" for the ping - or why a file
    // was refused (TargetPing::SoundFault as a number). "Use default" goes to
    // the app.
    using TargetSoundCallback = std::function<void()>;
    void setTargetSoundDefaultCallback(TargetSoundCallback callback) { onTargetSoundDefault_ = std::move(callback); }
    void setTargetSound(const std::string& name);
    void setTargetSoundRefused(int fault);
    bool takeTargetSoundPick(std::wstring& file);
    // ...and its Star Citizen page: Game Telemetry in each channel
    // (GameTelemetry) once a look has been made, what was asked for and
    // waits to be written (-1 nothing, 0 off, 1 on), whether the game
    // runs, and what went wrong
    using GameTelemetryCallback = std::function<void(bool on)>;
    void setGameTelemetryCallback(GameTelemetryCallback callback) { onGameTelemetry_ = std::move(callback); }
    void setGameTelemetry(std::vector<GameTelemetry::Channel> channels, bool looked, int wanted, bool gameRunning,
                          const std::string& note);
    // ...and the running game's server not started, as its log says: the
    // log's channel and the port it could not open (0 none)
    void setGameTelemetryRefused(const std::string& channel, int port);
    // ...and the log's channel where the game turned Bedrock's call down ("" none)
    void setGameTelemetryTurnedDown(const std::string& channel);
    // ...and the passphrase of the player's own its field keeps ("" none;
    // TelemetryPassphrase.cpp), told as the field is let go of
    using TelemetryPassphraseCallback = std::function<void(const std::string& passphrase)>;
    void setTelemetryPassphraseCallback(TelemetryPassphraseCallback callback) {
        onTelemetryPassphrase_ = std::move(callback);
    }
    void setTelemetryPassphrase(const std::string& passphrase);
    // The Settings' pages, down the window's left
    enum SettingsPage { PAGE_GENERAL, PAGE_COLOURS, PAGE_OVERLAY, PAGE_PHONE, PAGE_GAME, PAGE_COUNT };
    // The Star Citizen page in view: the app looks at the channels then
    bool gamePageShown() const { return settingsVisible_ && settingsPage_ == PAGE_GAME; }
    // ...and the tour's first page, which shows Game Telemetry's state too
    bool tourTelemetryShown() const { return newsVisible_ && newsTour_ && !newsExplained_ && tourPage_ == 0; }

    // ---- the Wallet page: the aUEC from Game Telemetry (Wallet.h) ----
    struct WalletView {
        // the game closed; the balance coming in; the game running, the
        // stream not up yet; the game running with Game Telemetry off; the
        // game running, its Game Telemetry server not started (`port`
        // blocked, as its log says)
        enum Mode { Closed, Live, Waiting, Off, Refused };
        Mode mode = Closed;
        int port = 0;
        std::vector<Wallet::Session> sessions;   // oldest first; while Live the last is the one going on
        long long now = 0;                       // Unix seconds, where a live session's chart ends
        std::string channel;                     // the channel the wallet is of, where not LIVE's ("PTU")
    };
    void setWallet(WalletView view);
    // The page in view - or its window (WalletWindow.cpp): the app sends it more often then
    bool walletPageShown() const { return walletPageUp() || walletWindowUp(); }
    // ...for a picture: the page up on a tab (0 the day, 1 Summary, 2 History), an
    // earlier day picked there (-1 none), scrolled so far down
    void walletPageForShot(int tab, int day, float scroll = 0.0f);
    // ...the Summary's period picked (0 Today, 1 the last 7 days, 2 the last
    // 30, 3 all: WalletPeriod)
    void walletPeriodForShot(int period);
    // ...a row of the card BY ACTIVITY opened (WalletActivity: 0 Mining, 1
    // Contracts, 2 Trading, 3 Other), -1 none
    void walletActivityForShot(int activity);
    // Where the phone's Wallet view has the hit of `kind` and `value`
    // (WalletHit), in the pixels of the picture last drawn of it; false none
    bool walletSpotForShot(int kind, int value, int& x, int& y);
    // ...the panel open under the change made at `at` (Unix seconds; 0 none): KIND or SPLIT, by what it is
    void walletOpenForShot(long long at);
    // ...the SPLIT panel among `players`, its button saying "Copied" or not
    void walletSplitForShot(int players, bool copied);
    // ...the Wallet window (WalletWindow.cpp) opened or shut as its icon on the overlay's strip does it; the window,
    // and the window painted into `hdc`
    void walletWindowForShot(bool open);
    HWND walletWindowHandle() const { return walletWindow_; }
    void paintWalletWindowTo(HDC hdc);
    // ...and no ship to name (the overlay at its least: fitTitle() empty) for `fit` -1, the fit `fit` named again
    // else; gives the fit named before
    int fitShownForShot(int fit);
    // The part of a scroll view from `viewTop` to `viewBottom` a line from `top` to `bottom` shows in: the view, its
    // edge pulled before the line where it would cut it - whole or not at all (wholeLineClip). Public for the self-test.
    static std::pair<float, float> wholeLineSpan(float viewTop, float viewBottom, float top, float bottom);
    // What one Esc closes on the Wallet page: the open thing shown - a change's panel where the day shown holds the
    // change, BY ACTIVITY's row on Summary (tab 1); another tab's or day's stays open. Public for the self-test.
    enum class WalletEsc { Nothing, Panel, Activity };
    static WalletEsc walletEscCloses(int tab, const WalletDay* dayShown, long long panelAt, int activityOpen);
    // ---- Cockpit: Wallet (WalletPage.cpp) ----
    // A change's second line: WalletLog's label split at its dots, each part with what it is
    enum class WalletFactKind { Cart, Cube, Flask, Shield, Ship, Pin, Coin, Document };
    struct WalletFact { WalletFactKind kind; std::wstring words; };
    static std::vector<WalletFact> walletFacts(const std::string& what);
    // ...the room of each on its row, the first giving way first
    static std::vector<float> walletFactRooms(std::vector<float> wide, float gap, float room, float least);
    // Whether the day's change takes a line of its own under the balance, which never shrinks
    static bool walletChangeWraps(float balanceWidth, float changeWidth, float room, float gap);
    // The savings goal's picker (WalletGoalCard.cpp): UEX's ship prices as the
    // app fetched them - null while none came - and why not ("" when all went
    // well); the goal's price follows them. Wanted while the picker is up on
    // Ship at the PC.
    void setWalletGoalShips(std::shared_ptr<const std::vector<GoalItem>> ships, const std::string& note);
    bool walletGoalShipsWanted() const;
    // ...for a picture: the goal, not kept; the picker up on a tab (0 Ship,
    // 1 Gear, 2 Amount) with `typed` in its field, or down
    void walletGoalForShot(const WalletGoal& goal);
    void walletGoalPickForShot(bool open, int tab, const std::wstring& typed);
    // A kind set by hand on a change (WalletKinds.h), for the app to keep
    using WalletKindCallback = std::function<void(long long at, const std::string& kind)>;
    void setWalletKindCallback(WalletKindCallback callback) { onWalletKind_ = std::move(callback); }

    // Callback when live mode is toggled
    using LiveModeCallback = std::function<void(bool)>;
    void setLiveModeCallback(LiveModeCallback callback);

    // Callback for manual analysis
    using ManualAnalyzeCallback = std::function<void(int)>;
    void setManualAnalyzeCallback(ManualAnalyzeCallback callback);

    // Callback for a single scan request (SCAN button / S key)
    using ScanRequestedCallback = std::function<void()>;
    void setScanRequestedCallback(ScanRequestedCallback callback);

    // Callback when auto-tracking is toggled
    using TrackModeCallback = std::function<void(bool)>;
    void setTrackModeCallback(TrackModeCallback callback);

    // Reports whether tracking is enabled and whether the last scan actually
    // found the label, plus where it sits (virtual screen coordinates)
    void setTrackingStatus(bool enabled, bool locked, int x, int y);

    // Callback for the global "keep the recording" hotkey (Ctrl+Alt+K).
    // Registered system-wide on purpose: it has to be reachable from inside
    // the game, which is the only moment anyone knows the last minute is
    // worth keeping.
    using KeepRecordingCallback = std::function<void()>;
    void setKeepRecordingCallback(KeepRecordingCallback callback) {
        keepRecordingCallback_ = callback;
    }
    // Gives the system-wide Ctrl+Alt+K back (no recording, nothing to keep)
    void releaseKeepHotkey();
    // Whether the system-wide keys are actually held right now. A failed
    // registration is tried again (ensureHotkeys), since another app may hold
    // Ctrl+Alt+S only for a moment; this says how it stands so a report can
    // carry it.
    bool snapshotHotkeyHeld() const { return snapshotHotkey_; }
    void ensureHotkeys();

    // Callback for the global snapshot hotkey (Ctrl+Alt+S): the game picture
    // as the scan sees it, for a report from a machine that reads nothing
    using SnapshotCallback = std::function<void()>;
    void setSnapshotCallback(SnapshotCallback callback) { snapshotCallback_ = callback; }
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
    // Ctrl+Alt+R, system-wide (dev builds): a session recording on or off
    void setSessionRecordingCallback(std::function<void()> callback) {
        sessionRecordingCallback_ = std::move(callback);
    }
    // "REC 03:12" first in the status line (and a red dot in the overlay)
    // while a session records; "" when none does
    void setRecordingLabel(const std::wstring& label);
#endif
    // What the windows key and the overlay's strip did, for the pointer's log of dev builds (CursorLog::Logger::note):
    // another program holds the key, a press brought Bedrock in front or Windows refused it; a press on the strip
    void setCursorLogNote(std::function<void(const char*)> note) { cursorLogNote_ = std::move(note); }

    // The list in the Cockpit look (BlueprintsList.cpp): the pure parts
    struct CraftColumns { float time, contracts, stepper, actions; };
    static CraftColumns craftColumns(float right, float s);
    static std::wstring craftWords(const std::wstring& text);
    static std::pair<std::wstring, std::wstring> craftFigure(const std::wstring& words);
    static float craftSlotHeight(int values);                             // px at 100 %
    static float craftRecipeBottom(Gdiplus::Graphics& g, int blueprint);  // ...where its last slot ends
    static bool craftRecipeFits(Gdiplus::Graphics& g, int blueprint);     // ...inside the window

    // The player's blueprint library: one stamp per blueprint ("" = not
    // owned) and a note on where that knowledge comes from
    void setOwnedBlueprints(std::vector<std::string> stamps, const std::string& note);
    // The recipe card's line for an owned blueprint, out of its stamp
    // (BlueprintLibrary::stamps): where it came from and when, and that a
    // click unticks it. Public for the self-test.
    static std::wstring ownedSinceWords(const std::wstring& stamp);
    // The fabrication kiosk being read (FabricatorWatch::foot): the foot's
    // line and the blueprints read last while the player stands at it and a
    // few seconds after; no words for none
    void setFabricatorFoot(const FabricatorFoot& foot);
    // The Blueprints search (craftRows): whether recipe `blueprint` has every
    // word of `typed` in its name, its kind of item, an ore that goes into it
    // or a contract that hands it out. Public for the self-test.
    static bool craftFinds(int blueprint, const std::wstring& typed);
    // What a pick on the left - a material, a type, one of the groups, or
    // none of them (-1) - leaves to choose between in the filter bar: the
    // grades, sizes and classes its blueprints come in, how many of them a
    // contract hands out and how many none does, the systems those
    // contracts run in, and their outfits with how many recipes each gives,
    // most first. The bar draws its groups from this. Public for the self-test.
    struct CraftOffer {
        struct Outfit { std::string name; int recipes; };
        std::vector<char> grades;
        std::vector<int> sizes, classes;
        int dropped = 0, undropped = 0;
        unsigned systems = 0;
        std::vector<Outfit> factions;
        bool drawsSizes() const { return sizes.size() > 1; }
        bool drawsContract() const { return dropped && undropped; }
    };
    static CraftOffer craftOffer(int material, int type, int group);
    // The bar's own filters as a new pick on the left leaves them: each stays
    // only while the bar still draws it for that pick, so none can narrow the
    // list out of sight. Competition, picked on the shields, would otherwise
    // leave no trousers, and Trousers have no class to pick back. Public for
    // the self-test.
    struct CraftFilters { char grade = 0; int size = -1; int itemClass = -1; int contract = 0; };
    static CraftFilters craftFiltersKept(const CraftOffer& offer, CraftFilters filters);
    // The Grind Planner's finder (grindSets) over every set, wherever its
    // missions run and whatever is owned: the first CRAFT_SOURCES row of each
    // set it keeps. Public for the self-test.
    static std::vector<int> grindFinds(const std::wstring& typed);
    // The line under the Blueprints heading: the count, how to open one, and
    // what the library says. Where `room` (as `width` measures it) is too
    // short for all of it, the hint about clicking goes before what the
    // library says is cut: "No Game.log found" and what to do about it.
    static std::wstring craftSubtitle(int recipes, int owned, const std::wstring& note, float room,
                                      const std::function<float(const std::wstring&)>& width);
    // The player's rank with each outfit, out of their own logs (see
    // Reputation), for the Grind Planner. `known` false while the logs are
    // still being read, or with none found: nothing is marked open or locked
    // then. `fromVersion` is the game the counting starts at, LIVE's last wipe.
    void setRanks(std::vector<Standing> standings, bool known, int fromVersion);
    // A rank picked in the planner: outfit, ladder, rank; rank -1 goes back
    // to what the logs say
    using RankSetCallback = std::function<void(int, int, int)>;
    void setRankSetCallback(RankSetCallback callback) { rankSetCallback_ = callback; }
    void grindOpenOnlyForShot(bool on);   // --screenshot only: "Open to me" pressed
    // ...FROM held to these outfits, their chips showing or not
    void grindFromForShot(const std::vector<std::string>& outfits, bool open);
    // ...and FROM held to one outfit: what is wrong with the list it leaves
    // (a set it does not feed, a mission of another outfit), "" when nothing
    std::string grindFromCheckForShot(const std::string& outfit);
    // The contracts of the moment, off the game's log: the ones taken and not
    // over - the player's own, or shared with them - and the ones of their
    // own finished lately. A gathering order among the running ones (Shubin's
    // "Purchase Order: Ship Mined Ore") puts its ores among the ones to look
    // for; the Grind Planner marks a mission taken, and says when one just
    // finished, which its outfit blocks for a while, is back.
    struct ContractNow {
        const RepContract* contract = nullptr;
        bool running = false;
        bool shared = false;
        long long finishedAt = 0;   // of one finished: seconds since 1970, UTC
    };
    void setContractsNow(std::vector<ContractNow> list);
    // The clock moving on under such a wait: the planner is drawn again
    void tickContracts();
    // A mining gadget the log saw stuck on a rock - of the kind it names,
    // "MineableRock_AsteroidLegendary_Savrilium", that many seconds ago - or,
    // with null, taken off again. See GadgetOnRock.
    void setGadgetPlaced(const MiningGadget* gadget, const std::string& rockClass, long long ageSeconds);
    // What the updater is doing, pushed in from the Application. 0 idle,
    // 1 checking, 2 up to date, 3 available, 4 downloading, 5 ready,
    // 6 failed - the same order as Updater::State.
    void setUpdateStatus(int state, const std::string& version, const std::string& note,
                         int percent);
    using UpdateActionCallback = std::function<void()>;
    void setUpdateActionCallback(UpdateActionCallback cb) { updateAction_ = cb; }
    // --screenshot only: where the overlay's update chip ended up, so the
    // harness can press it. Whether a click reaches it is the whole point
    // of it - this mode drags the window from anywhere else.
    Gdiplus::RectF updateChipForShot() const { return updateHit_; }

    // Puts up the "what's new" card - once, after an update, decided by the
    // Application (see maybeShowWhatsNew). Not a question the window can
    // answer: it does not know which version was last seen.
    void showWhatsNew();
    void scrollWhatsNewForShot(float by);   // --screenshot only: part way down
    // The news, a window of its own, once after an update: 2.5 on its first
    // page, 2.0 a page on - see showNews
    void showNews();
    void showNewsForShot();
    void newsPageForShot(int page);   // --screenshot only: the other page
    void hideNewsForShot();
    // ...and 2.6.7's thank-you, the same window with one page of its own;
    // closed, it puts up the "what's new" card
    void showThanks();
    void showThanksForShot();
    // ...and 3.1's tour: the same window, twelve pages to turn with Back and
    // Next; the first two offer Game Telemetry and the RSI Launcher's start,
    // the last one leads to the "what's new" card
    void showTour();
    void showTourForShot();
    void tourPageForShot(int page);   // --screenshot only: page 0..tourPages()-1 of the tour shown
    // --screenshot only: how many places of the page shown take a click of `kind`
    int tourHitsForShot(int kind) const;
    static constexpr int TOUR_PAGES = 12;
    // each page's picture the program carries (bedrock.rc, EmbeddedData.cpp);
    // none where the page draws its own or has nothing beside its words
    static constexpr const char* TOUR_PICTURES[TOUR_PAGES] = {
        "TOUR_TELEMETRY", "TOUR_LAUNCHER", "TOUR_WALLET",  nullptr,      "TOUR_COMMUNITY", "TOUR_MISSIONS",
        "TOUR_FABRICATOR", "TOUR_HAULING", "TOUR_SIDEBAR", "TOUR_UEX",  "TOUR_LANGUAGES", nullptr};
    // ...and "Bedrock explained", the same way: the overlay, its strip, its size, the ore under the signal marker
    // and the game's language file. Once per install at a start (offerExplained), and from Settings > General any
    // time.
    void showExplained();
    void showExplainedForShot();
    // --screenshot only: Bedrock explained up in the news window
    bool explainedUpForShot() const { return newsVisible_ && newsExplained_; }
    // --screenshot only: a click on Settings > General's Open for Bedrock explained, as the mouse gives it; false
    // where the card is not drawn
    bool clickExplainedOpenForShot();
    // Settings > General's HELP card laid out in `card`: its row, and Open at the row's right, `openW` wide (the
    // word and its room); `unit` a pixel at the window's scale. Public for the self-test.
    struct HelpCard {
        Gdiplus::RectF row, open;
    };
    static HelpCard helpCard(const Gdiplus::RectF& card, float unit, float openW);
    // A Settings panel holding `body` px at 100 % under its head, at `unit`. Public for the self-test.
    static float settingsPanelHeight(float unit, float body);
    // Where the card behind an info mark lies, `w` by `h`: below the mark, above it where the page has no room.
    // Public for the self-test.
    static Gdiplus::RectF hintPlace(const Gdiplus::RectF& mark, float w, float h, float pageW, float pageH, float unit);
    // One setting's line and the SCAN panel as the Settings paint them, and the places that take a click after
    // them - the first that holds the pointer takes it. Public for the self-test.
    void drawSettingRow(Gdiplus::Graphics& g, const Gdiplus::RectF& row, const wchar_t* words, std::optional<bool> on,
                        int kind, const std::wstring& hint = {}, bool enabled = true, const std::wstring& below = {});
    float drawScanPanel(Gdiplus::Graphics& g, float x, float y);   // its bottom
    const std::vector<SettingsHit>& settingsHits() const { return settingsHits_; }
    static constexpr int EXPLAINED_PAGES = 5;
    // (the last page's is the 2.5 news page's: a contract in the mobiGlas)
    static constexpr const char* EXPLAINED_PICTURES[EXPLAINED_PAGES] = {
        "EXPLAINED_OVERLAY", "EXPLAINED_STRIP", "EXPLAINED_SIZE", "EXPLAINED_MARKER", "NEWS_2_5"};
    HWND newsHandle() const { return news_; }
    void paintNewsTo(HDC hdc);
    // The settings, a window of their own behind the gear in the header:
    // the colours every window and the overlay are painted in - Bedrock's
    // own, a set made for each kind of colour blindness, or the player's
    // own, picked on three sliders - and how the overlay looks over the
    // game, each with a preview beside it. Kept in colours.txt and
    // window.txt.
    void toggleSettings();
    HWND settingsHandle() const { return settings_; }
    void paintSettingsTo(HDC hdc);
    void openSettingsForShot();
    // --screenshot only: a set (Colours::Set; -1 leaves it), the colour on
    // the sliders and the preview seen as (Colours::Vision)
    void settingsForShot(int set, int role, int vision);
    void settingsColourForShot(int role, uint32_t rgb);   // ...a colour changed by hand
    void hideSettingsForShot();   // ...shut, and Bedrock's own colours back
    void settingsPageForShot(int page);   // ...at a page (SettingsPage)
    bool pointSettingsInfoForShot(int nth);   // ...the pointer on the page's nth info mark (-1 none): its card
    // ...WINDOW SIZE's slider held at a size, as while it is dragged; 0 lets
    // go of it without taking the size
    void windowSizeDragForShot(int percent);
    // ...the Star Citizen page's passphrase field, where it was last drawn
    Gdiplus::RectF passphraseFieldForShot() const { return passphraseRect_; }
    // --screenshot and --selftest: the phone switched on, listening on this
    // machine alone and saying it is at `lanAddress` (so a picture of the
    // settings has an address in it that is the same every time)
    bool phoneForShot(const std::string& lanAddress);
    void phoneOffForShot();
    // ...a tap on what a phone was sent of a view, at a place in its pixels,
    // as if it came from the phone - and where a thing is in that picture:
    // "looking" (the ores field), "live" (the LIVE button)
    void phoneTapForShot(PhoneServer::View view, int x, int y, bool right = false);
    bool phoneSpotForShot(PhoneServer::View view, const std::string& what, int& x, int& y);
    // ...what a phone would be sent of a view, as wide as `devicePixels`
    PhoneServer::Picture phonePictureForShot(PhoneServer::View view, int devicePixels);
    // ...the plugin its plugin view shows, as a page would ask for it
    void phonePluginForShot(const std::string& id) {
        phonePage_.plugin = id;
        phonePage_.pluginScroll = 0.0f;
        phonePage_.pluginCurrent = {};
    }
    int phonePort() const { return phone_ ? phone_->port() : 0; }
    const std::string& phoneToken() const { return phoneToken_; }
    // A blueprint ticked or unticked by hand (index, now owned)
    using OwnedToggleCallback = std::function<void(int, bool)>;
    void setOwnedToggleCallback(OwnedToggleCallback callback) { ownedToggleCallback_ = callback; }
    // A backup was put back: what the Application holds of the player's
    // data is read again from the files
    using DataRestoredCallback = std::function<void()>;
    void setDataRestoredCallback(DataRestoredCallback callback) { dataRestoredCallback_ = callback; }

    // Callback when the capture region is applied
    using RegionChangedCallback = std::function<void(int, int, int, int)>;
    void setRegionChangedCallback(RegionChangedCallback callback) { regionChangedCallback_ = callback; }
    void setRegionValues(int x, int y, int w, int h);
    // AUTO button: the box follows the game's viewport again
    using RegionAutoCallback = std::function<void()>;
    void setRegionAutoCallback(RegionAutoCallback callback) { regionAutoCallback_ = callback; }
    // Whether the box shown is the automatic one (label on the card)
    void setRegionAuto(bool automatic);

    // Compact always-on-top overlay mode (for use while the game is running)
    void toggleOverlayMode();
    bool isOverlayMode() const { return overlayMode_; }
    // ...its strip of Bedrock's windows, a window of its own (for the pointer's log and the pictures)
    HWND stripWindowHandle() const { return strip_; }
    // The overlay in screen captures (OBS, Discord, Virtual Desktop) unless
    // "Show in screen captures" is off, and then out of them while the scan
    // runs; the rule, and the setting on a new install (on)
    void keepOutOfCaptures();
    static bool keptOutOfCaptures(bool overlayMode, bool scanning, bool inCaptures);
    static const bool OVERLAY_IN_CAPTURES_DEFAULT;
    void setOverlayInCaptures(bool on);
    // ...and every click through it to the game while Bedrock is not the
    // window in front; Alt-Tab to Bedrock, and it takes clicks again
    void updateClickThrough();
    // Bedrock come in front or gone from it (WM_ACTIVATEAPP): the clicks through to the game follow it, and the
    // overlay's accent frame (OverlayStrip::framed)
    void frontChanged(bool inFront);
    // A rock's ores in the overlay: one to a row (true, the overlay two rows
    // taller) or all on one line; kept in window.txt
    void setOverlayOreRows(bool rows);
    bool overlayOreRows() const { return overlayOreRows_; }
    // Shows, places and names the overlay's switch for it
    void placeOreRowsButton();
    // The overlay's size after what it shows (src/gui/Overlay.cpp, keepOverlayHeight)
    void measureOverlay();
    void fitOverlay();
    int overlayMaxWidth() const;
    int overlayMaxHeight() const;
    void wantWidth(float right) { if (measuring_ && right > fitWantW_) fitWantW_ = right; }
    void wantHeight(float bottom) { if (measuring_ && bottom > fitWantH_) fitWantH_ = bottom; }

    // The ore planner: a second window to pick an ore BEFORE the trip and see
    // where its rocks are (F, or the ORE FINDER button)
    void togglePlanner();

    // The refinery table: tick what is in the hold and the stations sort
    // themselves by what they pay for it (R, or the REFINERY button)
    void toggleRefinery();
    // Paints the Ore Finder into any DC - the headless screenshot uses it,
    // because DWM does not always compose a window parked off every monitor
    void paintPlannerTo(HDC hdc);

    // The Blueprints window: every crafting recipe in the build, and for a
    // picked material what it goes into. Mining and crafting are one trip -
    // the ore in the hold is only worth what it builds.
    void toggleCrafting();
    // The Missions window: a Database of every mission in the game files, and
    // the grind planner - which reward set is worth working through, which
    // mission feeds it, and how many runs it takes. The sidebar opens it on
    // the tab last shown, the Blueprints window's button on the planner.
    void toggleGrind();
    void showMissions(int tab);   // 0 Database, 1 Grind Planner; opened if shut

    // The notebook: folders and notes of your own, in their own window (N)
    // What a note points at. Nothing is marked up: the names of ores, mining
    // places and recipes are recognised in the text as it stands.
    struct NoteLink {
        std::string name;   // as the table spells it
        int kind = 4;       // 0 ore, 1 blueprint, 2 place, 3 system
        int index = -1;     // into CRAFT_MATERIALS or CRAFT_BLUEPRINTS
        size_t at = 0;      // where it sits in the note, in characters
        size_t len = 0;
    };
    // Pure, and the reason both of these are testable:
    // what the writer might mean by what they have just typed...
    static std::vector<NoteLink> suggestionsAt(const std::wstring& text, int caret);

    // "" when every [[link]] in the text still names something this build
    // knows; otherwise a sentence saying which one does not. An import is
    // refused on that, because a link that names nothing is not a link any
    // more - it is a pair of brackets in the middle of a sentence.
    static std::wstring brokenLink(const std::wstring& text);

    // A row can name more than one thing: "Hephaestanite + FPS Minable x6"
    // is one find with two deposits in it. Picking Hephaestanite has to
    // light that up as surely as a row that says nothing else, so the name
    // is taken apart and each piece asked on its own - with the count and
    // the ground family's surface wording taken back off.
    static bool anyPart(const std::string& name,
                        const std::function<bool(const std::string&)>& wanted);
    // ...and the links they went on to confirm, which the note carries as
    // [[Name]] - written by the suggestion, never typed by hand
    static std::vector<NoteLink> bracketLinksIn(const std::wstring& text);
    // The note as the file wants it: every line break as CR+LF. The edit
    // control hands over lone CRs, a file from elsewhere may hold lone LFs.
    static std::wstring toFileText(const std::wstring& s);

    // A window may never ask for more room than the screen has. Pure.
    // scale(640) at 175 % is 1120 px, which a 1080p screen cannot show: the
    // bottom edge, borders and all, would end up under the taskbar.
    static int fitToWork(int want, int work) { return (work > 0 && want > work) ? work : want; }

    // The three groups the filter list is written in. A heading is a filter
    // of its own: every type under it at once.
    struct TypeGroup { const wchar_t* title; const char* const* names; int count; };
    static const TypeGroup* typeGroups();      // three of them
    static bool typeInGroup(int type, int group);
    // Which ores a system actually has, so the finder's list can hold
    // only those when one is picked
    static bool oreInSystem(const std::string& mineral, const std::string& system);
    static bool familyInSystem(int family, const std::string& system);

    // The zoom: read from the settings at start, changed with
    // Ctrl+plus and Ctrl+minus, and handed back so it can be saved.
    void setUiScale(int percent);
    int uiScale() const { return uiScale_; }
    using UiScaleCallback = std::function<void(int)>;
    void setUiScaleCallback(UiScaleCallback callback) { uiScaleCallback_ = callback; }

    void toggleNotes();
    void paintNotesTo(HDC hdc);
    // --screenshot only: opens the first note there is, so the picture
    // shows the thing rather than an empty pane
    void openOreForShot(const char* ore = "Laranite");     // --screenshot only: an ore worth looking at
    void openPlaceForShot();     // ...and the same list turned round
    // ...on the Aaron Halo's card: the way in from `from` to `to` ("" for
    // where the player is and the route plotted), and the list of places to
    // set off from (1) or to go to (2) open over it
    void openHaloForShot(const std::string& from, const std::string& to, int menu);
    // ...and the pointer on one of its hits (kind and value as in
    // planHits_), or that hit clicked, where the window paints it now:
    // false when it paints no such hit, and the pointer off it then
    bool pointInPlannerForShot(int kind, const std::string& value, bool click);
    // ...and the wheel turned over the list of places (or over the card),
    // the way a real wheel's message comes: false where none is drawn
    bool wheelPlannerForShot(bool places, int notches);
    // What a click on the market's sort words would choose, the column painted unseen (the self-test)
    std::vector<std::string> marketSortHitsForCheck(bool byRecent);
    // The Ore Finder's page as tall as its panels ask, never shorter than its window's design (px of the
    // window): their bottom and the footer's room
    static int oreFinderPageHeight(int designH, float contentBottom, float footRoom);
    // Where the rock table's columns stand in a panel `w` wide, from the names' left edge (px at 100 %):
    // the sheet's places while the words fit them, else the bar narrows, then goes (barW 0)
    struct RockColumns { float shareX = 0, barX = 0, barW = 0, rangeR = 0, end = 0; };
    static RockColumns oreFinderRockColumns(float w, float nameW, float shareW, float rangeW, float mostlyW);
    // A place's note is a ground it lies on (its icon the terrain), else names what is meant (a pin)
    static bool oreFinderGroundNote(const std::string& note);
    int plannerPlaceScrollForShot() const { return plannerPlaceScroll_; }
    const std::string& plannerPlaceForShot() const { return plannerPlace_; }
    const std::string& plannerSystemForShot() const { return plannerSystem_; }
    void suggestForShot();       // ...and the suggestion list, which only
    HWND suggestHandle() const { return notesSuggest_; }   // lives while typing
    // --screenshot only: `typed` added at the end of the open note, and the
    // list its last letters bring up, under the caret as while typing
    void suggestInNoteForShot(const std::wstring& typed);
    bool typingForShot_ = false;   // ...while it does: noteText() reads the editor
    // ...the list moved under the end of the note as the hidden run draws
    // it (its editor is not on screen, the text is drawn instead), and the
    // highlighted name taken, the way Enter takes it
    void placeSuggestForShot();
    void acceptSuggestForShot();
    Gdiplus::PointF noteEndShown_{0.0f, 0.0f};   // where the drawn note's last line ends
    void openNoteForShot();
    // --screenshot only: a picture put on the open note's media rail,
    // so the one part of the notebook that needs content to be worth
    // looking at has some
    void addMediaForShot(const std::wstring& file);
    void foldMediaForShot(bool open);   // ...and the rail folded away
    void startNamingForShot();
    void dragNoteForShot(bool on);   // ...and a note frozen in mid-drag
    void cartForShot();              // ...and a shopping list with things on it
    void cartOnlyForShot(const char* blueprint);   // ...or with one recipe, and no window opened
    void widestFilterForShot();      // ...and the filter bar at its most crowded,
                                     // outfits unfolded and all
    void narrowByContractForShot();  // ...and the list cut to one system and one outfit   // --screenshot only: the naming box open
    void openTrashForShot();     // ...and the trash unfolded, with a note in it
    HWND notesHandle() const { return notes_; }
    void paintCraftingTo(HDC hdc);
    void paintGrindTo(HDC hdc);
    HWND craftingHandle() const { return crafting_; }
    // --screenshot only: a tool window `designH` tall (unscaled; 0 = as it
    // opens), its page at the end or at the top - a screen with less room
    void toolHeightForShot(HWND hwnd, int designH, bool atEnd);
    HWND grindHandle() const { return grind_; }
    HWND shotHandle() const { return shot_; }
    void paintShotTo(HDC hdc);
    void openShotForShot();      // --screenshot only: the first picture, opened
    // --screenshot only: opens a recipe so the slot view can be photographed
    void openBlueprintForShot();
    void showComponentsForShot();
    void openContractForShot(bool unfold = true);   // the contracts that drop a recipe; the first one opened, or not
    // With a contract card open, a real click where another contract's row
    // lies under the card: what the card is left showing, -1 if it closed.
    // The shot run holds the card to that - see paintContractCard.
    int clickUnderCardForShot();
    // A named recipe opened with the card of its first contract whose title
    // starts so and runs in `system`: false when there is none
    bool openCardForShot(const std::string& blueprint, const std::string& titleStart, const std::string& system);
    // How many recipes the Blueprints window's search keeps for `query`
    int craftSearchCountForShot(const std::wstring& query);
    void openGrindForShot();     // ...and the grind planner, with a set unfolded
    void grindSearchForShot(const std::wstring& query);   // the finder filled in, for a picture
    // The planner opened on a name - a recipe's, from the Blueprints window
    void openGrindFor(const std::wstring& query);
    // ...or on the one set a contract pays out of, from its card
    void openGrindForSet(int source);
    // ...or on a set by its place in poolGroups(), named after `source`
    void openGrindForGroup(int group, int source);
    void grindWarningForShot(bool show);   // ...and the notice over it
    void grindNoteForShot(bool on);             // ...and the note behind REPEATS' mark, the pointer on it
    void grindRankMenuForShot(int source); // ...and the ranks under the pill of that mission's ladder, -1 shut
    // --screenshot only: the Missions window's Database, the finder filled in
    // and the first mission whose title starts so unfolded ("" none)
    void missionsDbForShot(const std::wstring& query, const std::string& openTitle);
    void openRecoilBlueprintForShot();
    void openQualityForShot(const std::string& blueprint,
                            const std::vector<std::pair<std::string, int>>& byMaterial);
    void showQualityInfoForShot(bool on);
    void hoverCraftForShot(int kind);   // the pointer on the last part of that kind (0: nowhere)

    // Headless: every window stays outside all monitors, nothing is
    // activated - for --screenshot, which photographs the windows from their
    // own surfaces without ever showing them on the desktop
    void setHeadless(bool on) { headless_ = on; }
    HWND windowHandle() const { return hwnd_; }
    HWND plannerHandle() const { return planner_; }
    HWND refineryHandle() const { return refinery_; }
    void openAboutForShot();     // ...and the ? card, which has no key
    void openBackupForShot();    // ...and the backup card, with a line in it
    void paintRefineryTo(HDC hdc);
    void pickForShot(bool withHold = true);   // ...a hold in it, or (false) nothing ticked
    void pickOreForShot(const char* ore, float scu, const char* method = nullptr);   // ...or one ore alone
    void setRefineryCheapestForShot(bool on);   // ...its stations by price
    void showRefineryOrdersForShot(bool on);   // ...and its work orders' view
    // ...and the calendar code of the order at `index` unfolded, by a click
    // on its button the way the mouse does it; false when there is none
    bool openRefineryCalendarForShot(int index);
    void openLookingForShot();   // --screenshot only: the ore pick, open
    void openUexCardForShot(int step);  // ...and its UEX card: 0 shut, 1 the account, 3 send refinery jobs?
    void setOverlayZoomForShot(float zoom);   // ...and the overlay grown or shrunk by its grip
    void setOverlayTextForShot(float text);   // ...or only its text bigger or smaller
    void setOverlayOpacityForShot(int percent);   // ...or how much of the game shows through it
    // ...and its strip of Bedrock's windows on its left (true) or right; a click on the `k`th item as the mouse makes
    // it, said as the hit test and the window answered (OverlayStripPaint.cpp)
    void overlayStripSideForShot(bool left);
    void overlayInFrontForShot(bool inFront) { frontChanged(inFront); }   // as WM_ACTIVATEAPP says it
    std::string pressOverlayStripForShot(int k);
    // ...and its grip pressed (true) or let go, the way the mouse does it, said as the hit test and the drag answered
    std::string pressStripGripForShot(bool down);
    void showKeysForShot(bool on) { showKeys(on); }   // ...and the keys' card, for its windows key
    // Cockpit: cards - a hint of the keys card around the {0} where its key stands (self-test)
    static std::pair<std::wstring, std::wstring> keyLinePieces(const std::wstring& sentence);
    static std::vector<std::wstring> laserFacts(const std::wstring& stock);   // ...a head's figures, one each
    static std::vector<std::wstring> sentWithChips(const std::wstring& line);   // ...what a message takes along
    // Cockpit: cards - what the backup card says came of a press: the state's word, how many files and Blackbox
    // backups, the file, and a line for each thing more (none of it: a refusal, backupNotice_ alone)
    struct BackupOutcome {
        std::wstring state, files, blackbox, file;
        std::vector<std::wstring> lines;
    };
    static BackupOutcome backedUpOutcome(int files, int backups, const std::wstring& file);
    static BackupOutcome restoredOutcome(int files, const std::wstring& aside, int added, bool alreadyThere,
                                         const std::wstring& error);
    void backupResultForShot(bool refused);
    Gdiplus::RectF placeInfo_{};   // the places list's info mark
    Gdiplus::RectF craftInfo_{}, modulesInfo_{};   // ...Edit ship's two
    // ...and Edit ship's panels, each giving back its foot
    float drawShipPanel(Gdiplus::Graphics& g, float x, float y, float w);
    float drawHeadPanel(Gdiplus::Graphics& g, float x, float y, float w, Gdiplus::RectF& laserField);
    float drawStatsPanel(Gdiplus::Graphics& g, float x, float y, float w);
    float drawModulesPanel(Gdiplus::Graphics& g, float x, float y, float w, Gdiplus::RectF (&fields)[3]);
    // 0 the places list's info mark, 1 the crafted bonus', 2 the modules'; 3 opens the first module's list
    void pointAtInfoForShot(int which);
    void scrollKeysForShot(int by) { scrollKeys(by); }   // ...and its list moved, on a window too short for it
    void openUexWelcomeForShot(int step);   // ...and the first start's offer over the main window, the same steps
    // ...and its UEX tab on an ore - or on a ground family, at one of its
    // gems; nullptr leaves it
    void openUexTabForShot(const char* ore, const char* gem = nullptr);
    void setLookingOpenForShot(bool open);   // ...and shut again
    void setPulseForShot(bool on);           // ...the red blink, held on (and the timer off)
    // ...and an ore ticked in "I'm looking for", or not
    void lookForShot(const char* ore, bool on) {
        if (lookingForOre(ore) != on) toggleLookingFor(ore);
    }
    void importForShot(const std::wstring& file);   // ...an import, refused or not, for real
    void openMethodForShot();                // ...the refining method dropped down
    void openCartPickForShot(int kind);      // ...the station (30) or method (31) picker over the list
    // Shot only: opens one amount for typing and feeds it digits the way
    // a click and a keyboard do - by finding the field the window itself
    // last drew and sending the messages there. The picture then proves
    // the real path rather than a variable somebody set.
    bool typeAmountForShot(int material, const wchar_t* digits);          // ...and a hold with something in it

private:
    HWND hwnd_ = nullptr;
    HINSTANCE hInstance_ = nullptr;
    bool isOpen_ = false;
    bool liveModeActive_ = false;
    bool pulseOn_ = false;      // Blinking state of the LIVE indicator
    bool overlayMode_ = false;  // compact topmost overlay
    bool appActive_ = true;     // one of Bedrock's windows is the one in front (WM_ACTIVATEAPP)
    HeldKeys heldKeys_;         // ...and which keys it saw pressed since
    bool overlayOreRows_ = true;   // a rock's ores one to a row in the overlay
    // ...its size: what the unseen paint wanted, and since when it wants less
    static constexpr int FIT_SHRINK_MS = 2500;
    bool measuring_ = false;
    bool fitPosted_ = false;
    float fitWantW_ = 0.0f;
    float fitWantH_ = 0.0f;
    std::chrono::steady_clock::time_point fitSmallerSince_{};
    bool headless_ = false;     // see setHeadless
    RECT restoreRect_ = {};     // window rect to restore when leaving overlay mode
    // Where the overlay itself was put last, in screen coordinates - kept in
    // window.txt, so it reopens where it was dragged to rather than at the
    // full window's corner.
    POINT overlayPlace_ = {};
    bool overlayPlaceKnown_ = false;
    void keepOverlayPlace();    // overlayPlace_ <- where the overlay is now
    bool overlayPlaceOnScreen(const POINT& at, int width) const;
    // ...the overlay whole on the screen its top edge is on, and its height
    // kept to whether there is a ship to name (see overlayHeight)
    POINT overlayOnMonitor(POINT at, int width, int height) const;
    RECT overlayAtNewDpi(const RECT& suggested) const;   // WM_DPICHANGED's rect for it
    void keepOverlayHeight();

    // GDI+ token, and whether initialize() started GDI+ with it: a window never opened ends none (GDI+ counts its
    // starts, and the one ended so would be another's - the self-test's, whose kept faces then go)
    ULONG_PTR gdiplusToken_ = 0;
    bool gdiplusStarted_ = false;

    // DPI scaling
    UINT dpi_ = 96;
    // A zoom of the app's own, on top of whatever Windows says the DPI is.
    // 100 means "as designed"; on a 4K screen at 100 % system scaling that is
    // half the size it should be, which is why this exists.
    int uiScale_ = 100;
    int scale(int value) const { return MulDiv(value, (int)dpi_ * uiScale_, 9600); }
    static float scaledPixels(float value, UINT dpi, int uiScale) { return value * dpi * uiScale / 9600.0f; }
    float scaleF(float value) const { return scaledPixels(value, dpi_, uiScale_); }
    // ...a size of type, for a font (fontPixels)
    float scaleF(TypeSize size) const { return fontPixels(scaleF(size.px)); }

    // Cached GDI objects (created once, freed in the destructor)
    HBRUSH editBrush_ = nullptr;
    HFONT controlFont_ = nullptr;
    void createFonts();

    // Current data
    // Empty until Game.log names one: there is no way to pick a system by
    // hand, so assuming Stanton would mark half the ores "not in STANTON" on
    // the strength of nothing.
    std::string currentSystem_;
    int currentSignature_ = 0;
    double currentConfidence_ = -1.0;   // < 0 = manual input / unknown
    std::vector<AnalysisResult> currentResults_;

    // --- the rock in front of you -----------------------------------------
    // When the game's scan panel is on screen, the window shows the rock
    // instead of the signature: they answer different questions and are never
    // both the question at once. Reading a signature asks "is this worth
    // stopping for"; having a rock scanned asks "can I break it". The moment
    // the panel goes away the window goes back, so nothing has to be dismissed
    // by hand.
    bool rockInView_ = false;
    RockStats rock_;
    // The quantum route plotted (setRoute) and the bands of the Aaron Halo
    // it crosses. Its card stands on the scan page between the place and the
    // signature until a scan says the player has got where they were going.
    std::string routeFrom_, routeTo_;
    std::vector<HaloPass> routePasses_;
    bool routeCardDone_ = false;
    static constexpr int HALO_CARD_H = 64;
    const HaloPass* routeCardPass() const;   // the band the card names; null while there is no card
    int haloCardShift() const;               // how far the card moves what lies under it
    // Where the page under the place's card starts, below its own top: the
    // notice while it stands, less the action row that is no more, and the
    // route's card while it stands
    int belowContext() const { return extraTop() - scanShift() + haloCardShift(); }
    void drawHaloRouteCard(Gdiplus::Graphics& g, int cw);
    RockContents rockContents_;   // what it holds; no parts until its list was read
    std::vector<Trade> trades_;   // see setTrades
    // What the ship carries. It does not change between rocks, so it is set
    // once rather than read off the screen on every scan.
    //
    // One entry per head: a Prospector has one, a MOLE three, and the MOLE
    // fits each separately - which is the point of the ship. `loadout_` is
    // whichever head is being looked at, kept as its own field because every
    // reckoning below works on one head at a time.
    std::vector<MiningLoadout> heads_;
    int headShown_ = 0;                            // which one the card edits
    // Which heads are firing at this rock. A MOLE's three fire together and
    // their fracture power adds up - that is the point of the ship. The
    // rock view switches them on and off; the loadout card still edits one
    // at a time, which is a different question.
    std::vector<char> firing_;
    void setFiringAll();
    LaserOutput firingOutput() const;
    // One head as it meets the rock in view: atRange is what gets through its
    // resistance, fracture what leaves the head. See resistanceLetsThrough.
    LaserOutput onRock(int head) const;
    // The rock's own resistance with the fitted gadget, per cent - the R the
    // break formula wants, whichever colour the panel printed it in
    float rockResistanceForBreak() const;
    float rockOwnResistanceBare() const;            // ...before any gadget
    float powerThroughOwn(float ownResistancePercent) const;
    float powerThroughSolo(float ownResistancePercent) const;   // ...the one head a miner alone flies
    int leastOverpoweredHead() const;
    int firingCount() const;
    // The one head that could hold this rock on its own, and the SAFEST of
    // them where several could - not the strongest. -1 when none can.
    int safestSingleHead() const;
    // Every head that can hold this rock by itself, safest first. The normal
    // case: a MOLE needs a person per laser, and most of the time only one is
    // aboard. Empty when no single head can; only then is more than one the
    // answer.
    std::vector<int> headsThatHoldAlone() const;
    // The fewest heads that can hold it together, for when none can alone.
    std::vector<int> fewestHeadsNeeded() const;
    // The head of the turret the player sits in (setTurretLaser), -1 where
    // that is not known. Two heads with one laser - a MOLE's two Helix II -
    // cannot be told apart by the HUD's line; the one taken stays taken.
    const MiningLaser* turretLaser_ = nullptr;
    mutable int turretHead_ = -1;
    int turretSeat_ = -1;   // ...by the seat, where Game Telemetry says it (setTurretSeat)
    int ownHead() const;
    LaserOutput ownOutput() const;   // that head's on the rock in view, else what all the firing heads give it
    // The head the advice speaks to: the player's own, or else the safest
    // that holds the rock alone, or else the one closest to it. -1 on a ship
    // with one head, or where none comes into it.
    int soloHead() const;
    // What one head would have to be throttled to for this rock, as a share
    // of full: above 1 it cannot hold it alone at all.
    float shareForHead(int head) const;
    // What to call a head: the laser on it, not its number on the ship.
    // "HEAD 2" says nothing about what it does.
    std::wstring headLabel(int head) const;
    // ...and where it sits, which is how you reach it from the seat: a MOLE's
    // three arms are left, front and right. Empty for a ship with one head,
    // where there is nothing to tell apart.
    std::wstring headPlace(int head) const;
    MiningLoadout loadout_;                        // ...and its contents
    const MiningGadget* fittedGadget_ = nullptr;   // one only - more explodes
    // ...and the one the game's log saw go on a rock. While the rock on the
    // panel is that rock it IS the fitted one, and the panel's figures, which
    // the game prints with the gadget, are taken back to the rock's own.
    GadgetOnRock placed_;
    std::chrono::steady_clock::time_point placedSince_{};   // when it went on
    std::chrono::steady_clock::time_point rockReadAt_{};    // when the panel was last read
    void pickGadget(const MiningGadget* gadget);            // a gadget's button, clicked
    const MiningShip* ship_ = nullptr;             // decides which lasers fit: the chosen fit's kind
    // The player's ships, each as it was last fitted, and which one is
    // chosen. One loadout per ship: every fit keeps its own heads, so
    // choosing the Prospector leaves the MOLE's loadout as it was. heads_ is
    // the live copy of the chosen fit's heads.
    std::vector<ShipFit> fits_;
    int fit_ = -1;
    // The chosen fit is known to be the one flown - picked by hand, or found
    // by its hull - rather than guessed from the kind of ship the log names.
    // Only then is a hull the log names taught to it (see setShip).
    bool fitByHand_ = false;
    std::string hull_;                              // the hull the log names, "" when it has not
    const MiningShip* hullKind_ = nullptr;          // ...and its kind, when it is one Bedrock knows
    void storeFit();                                // heads_ back into the chosen fit
    void pickFit(int index, bool byHand);
    // The fit of that kind flown last, or a new one when there is none
    void pickShipKind(const MiningShip& kind, bool byHand);
    int addFit(const MiningShip& kind);             // its index, or -1 at MAX_FITS
    void removeFit(int index);
    void rememberHull();                            // hull_ is the chosen fit's from now on
    std::wstring fitTitle() const;                  // the chosen fit's name, as it is shown
    // The card's title is its fit's name, typed over in place (see
    // drawLoadoutCard): what is typed, whether it is being typed, and
    // whether it stands marked whole (startNameEditing) - a key typed then
    // replaces it
    bool nameEditing_ = false;
    std::wstring nameEntry_;
    bool nameSelected_ = false;
    void startNameEditing();
    void endNameEditing(bool keep);
    bool removeArmed_ = false;                      // Remove pressed once; the second press removes

    // heads_ <-> loadout_, so the card can edit one without the others
    // drifting out of step
    void useHead(int index);
    void storeHead();

    // The borderless-window notice earns its place only until the app has
    // actually read something. Once a signature has come through, the capture
    // demonstrably works, and a permanent instruction about a setting the
    // player has evidently got right is just a strip of window nobody reads.
    // The space goes to the ship and its loadout instead.
    bool everRead_ = false;
    // The borderless notice, which stands until the app has read its first
    // signature. Its height is a constant rather than a number in the
    // painter because the row below has to clear it: two separate numbers
    // drift apart and put the PLACE and SHIP headings inside the notice.
    static constexpr int NOTICE_H = 36;
    // How much further down everything below the header sits while the
    // notice is still up: the notice itself and the air between it and the
    // context card. The ship row has to be reachable from the first minute -
    // a loadout is what the rock view runs on, and making it appear only
    // after a successful read would mean nobody can set one up before they
    // need it. So both are shown, and the rest of the window moves down
    // until the notice retires.
    int extraTop() const { return everRead_ ? 0 : scale(NOTICE_H + 10); }
    bool shipPickerOpen_ = false;
    Gdiplus::RectF shipField_{};        // the ship dropdown
    Gdiplus::RectF loadoutButton_{};    // ...and the button beside it
    struct ShipHit { Gdiplus::RectF rect; int index; };
    std::vector<ShipHit> rockHeadHits_;   // the head tabs in the rock view
    // The gadget goes on the ROCK, so it is picked where the rock is, not on
    // the loadout card, which is about the ship and seldom opened.
    std::vector<ShipHit> rockGadgetHits_;
    std::vector<ShipHit> shipHits_;

    // The match whose locations are shown. A click on a probable-match row
    // picks it; a fresh result list keeps the pick if it is still listed and
    // otherwise falls back to the best match.
    std::string selectedMineral_;
    struct ResultHit { Gdiplus::RectF rect; std::string name; };
    std::vector<ResultHit> resultHits_;   // the rows as last painted, for hit-testing
    // The matches the place rules out fold into one line under the rest,
    // which opens them; open or not is this session's alone
    bool matchesOpen_ = false;
    Gdiplus::RectF matchesFoldHit_{};     // that line, as last painted

    SystemChangedCallback systemChangedCallback_;
    LiveModeCallback liveModeCallback_;
    ManualAnalyzeCallback manualAnalyzeCallback_;
    ScanRequestedCallback scanRequestedCallback_;
    TrackModeCallback trackModeCallback_;
    RegionChangedCallback regionChangedCallback_;
    RegionAutoCallback regionAutoCallback_;
    bool regionAuto_ = true;
    bool snapshotHotkey_ = false;
    bool keepHotkey_ = false;
    bool keepHotkeyWanted_ = true;   // false while recording is off
    std::chrono::steady_clock::time_point lastHotkeyTry_{};
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
    bool sessionHotkey_ = false;     // Ctrl+Alt+R held
    std::function<void()> sessionRecordingCallback_;
    std::wstring recLabel_;          // "REC 03:12" while a session records
#endif
    std::wstring shipLabel_;      // from Game.log, "" when unknown
    bool shipInSeat_ = false;
    std::wstring placeLine_;      // "Pyro - Monox" from Game.log, "" when unknown
    std::wstring placeOre_;       // the location the results are narrowed to, "" when none
    bool placeInSpace_ = false;   // out between the bodies: no ground deposits here
    bool resultsOutOfPlace_ = false;   // ...and it explains none of the matches
    // "not in NYX" or "not at Pyro II (Monox)": what a dimmed result is outside of
    std::wstring outOfScopeNote(const AnalysisResult& result) const;
    // ...in the words of a line rather than a row's capitals: "not at Pyro
    // II (Monox)", "not in Nyx", "not in open space"
    std::wstring outOfScopeWords(const AnalysisResult& result) const;
    KeepRecordingCallback keepRecordingCallback_;
    SnapshotCallback snapshotCallback_;

    // Auto-tracking state, mirrored from the application for display
    bool trackEnabled_ = true;
    bool trackLocked_ = false;
    int trackX_ = 0;
    int trackY_ = 0;

    // Window procedure
    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    LRESULT handleMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    // Painting
    void onPaint(HDC hdc);
    // The full window as onPaint draws it, into any Graphics: onPaint's, or
    // a picture of it for a phone
    void paintWindowBody(Gdiplus::Graphics& g, int cw, int ch);
    // `stripOnly`: the title's row alone, without the notice under it
    void drawHeader(Gdiplus::Graphics& g, int clientW, bool stripOnly = false);
    // The scan page's first card: the place and the ship with the button to
    // edit it, and the ores looked for
    void drawContextCard(Gdiplus::Graphics& g, int clientW);

    // The rail (RailItem), drawn in the window's own pixels left of the page
    static constexpr int RAIL_W = 72;
    struct RailHit {
        Gdiplus::RectF rect;
        RailItem item;
        std::string id;   // a plugin's
    };
    std::vector<RailHit> railHits_;
    // Dragging an item of the rail to another place (RailDrag.cpp): pressed
    // on it, a click when let go where it was; past a few pixels it follows
    // the pointer, the others making room, and is put down where let go
    std::vector<std::string> railOrder_;
    RailOrderCallback onRailOrder_;
    struct RailDrag {
        bool down = false, moving = false;
        RailItem item = RailItem::Scan;
        std::string id, key;
        float pressY = 0.0f, y = 0.0f;   // where pressed, where the pointer is (the window's pixels)
        float grab = 0.0f;               // ...how far below the item's top it was taken
    };
    RailDrag railDrag_;
    std::vector<std::string> railDropGroup_;   // the dragged item's group, as it would be dropped now
    static std::string railKey(RailItem item, const std::string& id);
    bool railPress(int cx, int cy);   // true where an item was taken
    bool railMove(int cy);
    bool railRelease();
    void railCancel();
    bool pluginPage_ = false;      // the plugins' page, or one plugin's, is up (pluginShown_)
    bool gearPage_ = false;        // the Gear page is up (showGearPage)
    bool communityPage_ = false;   // the Community page is up (showCommunityPage)
    bool feedbackPage_ = false;    // ...on its Feedback tab: the Feedback page (showFeedbackPage)
    bool walletPage_ = false;      // the Wallet page is up (showWalletPage)
    bool phonePainting_ = false;   // the window drawn for a phone: as it was, without the rail
    // The window on screen, not the overlay nor a phone's picture: the rail
    // is up with Bedrock's mark at its head, the header holds the page's
    // title and Live, Keys, Overlay and the ?, and the action row is gone
    bool railShown() const { return !overlayMode_ && !phonePainting_; }
    int railWidth() const { return railShown() ? scale(RAIL_W) : 0; }
    // ...so what was under the action row sits higher by the row - on a
    // phone's picture too, which has no use for the row: what it opens opens
    // on the PC
    int scanShift() const { return railShown() || phonePainting_ ? scale(LY_SIGCARD - LY_CONTROLS) : 0; }
    bool pluginPageUp() const { return (pluginPage_ && railShown()) || phonePageUp_ == 2; }
    // ...and the Gear page: beside the rail only - a phone's picture is the
    // scan page's
    bool gearPageUp() const { return gearPage_ && railShown(); }
    bool shopsPageUp() const { return shopsPage_ && railShown(); }
    // ...and the Community page, and the Feedback page under its tab
    bool communityPageUp() const { return communityPage_ && railShown(); }
    bool feedbackPageUp() const { return feedbackPage_ && railShown(); }
    // ...and the Wallet page
    bool walletPageUp() const { return (walletPage_ && railShown()) || phonePageUp_ == 1; }
    void drawRail(Gdiplus::Graphics& g, int rw, int ch);
    void railPick(RailItem item, const std::string& id);
    // A plugin's page, the Gear page, the Shops page or the Community page left
    // for the scan, typing let go
    void toScanPage();
    void railRepaint();  // a tool's window opened or shut: the rail shows it
    // A card drawn by the parent cannot cover a child window: the buttons
    // go under it (`on`) and come back as layoutControls has them
    void buttonsUnderCard(bool on);
    void drawSignatureCard(Gdiplus::Graphics& g, int clientW);
    // A word or two in a pill at a card's top right, on its label's line
    void cornerPill(Gdiplus::Graphics& g, const Gdiplus::RectF& card, const std::wstring& words,
                    const Gdiplus::Color& ink);
    int  drawResults(Gdiplus::Graphics& g, int clientW, int yPos);
    int  drawDetailCard(Gdiplus::Graphics& g, int clientW, int yPos);

    // The rock view, which takes the signature view's place while the game's
    // scan panel is up. Same three bands as the signature side - the reading,
    // what it means, what to do about it - so the window does not feel like a
    // different program when it switches.
    void drawShipPicker(Gdiplus::Graphics& g, int clientW);
    void setShipPickerOpen(bool open);

    // The place, set by hand: the header line is the control, and the panel
    // it opens lists everything the ore tables have anything to say about.
    void drawPlacePicker(Gdiplus::Graphics& g, int clientW, int clientH);
    void setPlacePickerOpen(bool open);
    void choosePlace(const std::string& placeName);
    PlaceOverrideCallback onPlaceOverride_;
    GameTextsCallback onGameTexts_;
    GameTextsCallback onGameNames_;
    std::string placeOverride_;            // "" while the log has it
    bool placePickerOpen_ = false;
    Gdiplus::RectF placeField_{};          // the header line, as last painted
    struct PlaceHit { Gdiplus::RectF rect; std::string name; };
    std::vector<PlaceHit> placeHits_;
    void saveLoadout();
    void loadLoadout();

    // The loadout window: the head, what a crafted one prints on itself, the
    // modules it has room for, and the gadget on the rock.
    void showLoadout(bool open);
    // One sheet or dropped list at a time: the glass lets one under another
    // show through it, and the one underneath would take the clicks.
    // `opening` is the flag of the one about to open; every other closes.
    void closeOtherSheets(const bool& opening);
    void drawLoadoutCard(Gdiplus::Graphics& g, int clientW, int clientH);
    bool loadoutOpen_ = false;
    std::string craftedEntry_;          // what is being typed into the % field
    bool craftedEditing_ = false;
    bool laserPickerOpen_ = false;      // the laser field's list, over the card
    int modulePicker_ = -1;             // which of the three module fields has its list down
    std::wstring moduleFilter_;         // typed into that field; matched against the name and the figures
    int moduleListScroll_ = 0;          // first of the rows drawn, when more than six match
    int moduleListMax_ = 0;             // last legal moduleListScroll_, from the last paint
    bool moduleListReveal_ = false;     // the next paint scrolls until the fitted module is on screen
    bool moduleScrollDrag_ = false;     // the thumb of that list is held
    int moduleScrollDragScroll_ = 0;    // moduleListScroll_ when the thumb was taken
    float moduleScrollDragY_ = 0;       // where the pointer was then, so the thumb stays under it
    Gdiplus::RectF moduleScrollTrack_{};
    Gdiplus::RectF moduleScrollThumb_{};
    struct LoadoutHit { Gdiplus::RectF rect; int kind; int value; };
    // kind 0 a laser in the dropped list, 2 a gadget, 3 the crafted field,
    // 4 close, 5 a head, 6 the title, 7 remove, 8 the laser field, 9 a module
    // field (value is the slot, 0..2), 11 a row of the module list (value is
    // the module's index, or -1 for none), 12 that list's scroll thumb,
    // 13 its track
    std::vector<LoadoutHit> loadoutHits_;

    void drawRockCard(Gdiplus::Graphics& g, int clientW);
    // The strip the rock card grows by when the rock's parts are known. Not
    // under the first-run notice: the tallest rock view fills the window to
    // the footer there, and the notice goes with the first signature read.
    float rockStripHeight() const;
    int  drawRockOutput(Gdiplus::Graphics& g, int clientW, int yPos);
    int  drawRockAdvice(Gdiplus::Graphics& g, int clientW, int yPos);
    int  drawHeadSuggestion(Gdiplus::Graphics& g, float x, float w, float y);
    void drawCompactRock(Gdiplus::Graphics& g, int clientW, int clientH);
    // "SHIP Prospector Hofstede · Hofstede-S1 · Deluge" on the overlay's last
    // line, where nothing drawn down to `above` runs into it
    void drawCompactShip(Gdiplus::Graphics& g, int clientW, int clientH, float above);
    // Fixed: a width that changes from rock to rock is too restless. As wide
    // as the longest line it has to hold on one - the MOLE's heads, "also
    // LEFT at 54 %, RIGHT at 33 % ..." - and a little room
    static constexpr int OVERLAY_WIDTH = 400;
    // ...grown or shrunk as a whole by the grip in its lower right corner:
    // drawn at its own size and scaled, its buttons with it (onPaint), from
    // 60 to 200 %; kept in window.txt
    float overlayZoom_ = 1.0f;
    static constexpr float OVERLAY_ZOOM_MIN = 0.6f, OVERLAY_ZOOM_MAX = 2.0f;
    // ...and its text, a size of its own: Ctrl+plus and Ctrl+minus while the
    // overlay is up make the letters bigger or smaller, and the lines with
    // them, while its width, margins and buttons stay; from 80 to 200 %,
    // kept in window.txt
    float overlayText_ = 1.0f;
    static constexpr float OVERLAY_TEXT_MIN = 0.8f, OVERLAY_TEXT_MAX = 2.0f;
    // `keep` false: not written to window.txt yet - a slider being dragged
    // writes once, when it is let go
    void setOverlayText(float text, bool keep = true);
    void stepOverlayText(int direction);
    void setOverlayZoom(float zoom, bool keep = true);
    // ...and how much of the game shows through it: 40 to 100 %, 92 (235 of
    // 255) as it always was; kept in window.txt
    int overlayOpacity_ = 92;
    static constexpr int OVERLAY_OPACITY_MIN = 40;
    void setOverlayOpacity(int percent, bool keep = true);
    BYTE overlayAlpha() const { return (BYTE)std::lround(overlayOpacity_ * 255 / 100.0); }
    // ...and whether screen captures show it (Settings > Overlay); kept in window.txt
    bool overlayInCaptures_ = OVERLAY_IN_CAPTURES_DEFAULT;
    float textF(float value) const { return scaleF(value * overlayText_); }   // a size of the overlay's text
    // ...for a font, at the zoom the overlay is drawn at: its grip's (onPaint
    // and the Settings preview scale it so), none in the phone's picture
    float textFont(float px) const { return overlayFontPixels(px, overlayText_, dpi_, uiScale_, overlayDrawZoom()); }
    float overlayDrawZoom() const { return phonePainting_ ? 1.0f : overlayZoom_; }
    static constexpr int OVERLAY_GRIP = 14;   // unscaled: the corner the grip answers in
    int overlayZoomed(int pixels) const;      // pixels at the overlay's own size, as it stands
    bool overGrip(int clientX, int clientY) const;
    void drawOverlayGrip(Gdiplus::Graphics& g, float width, float height) const;
    void dragOverlayGrip();
    bool gripDragging_ = false;
    POINT gripFrom_{};                        // where the drag began, on the screen
    float gripFromZoom_ = 1.0f;
    RECT gripFromRect_{};
    int overlayHeight() const;                      // unscaled: taller where there is a ship to name
    // ---- the strip of Bedrock's windows beside the overlay (OverlayStrip.h, OverlayStripPaint.cpp) ----
    // On the side of the screen's edge the overlay is nearer: decided when it opens and when a drag ends
    OverlayStrip::Side stripSide_ = OverlayStrip::Side::Right;
    // ...or on the side he docked it on by letting it go there, kept in window.txt (strip_side) while the strip fits
    // beside the card on it (OverlayStrip::sideKept); a drag away leaves it for when the strip stands beside again
    std::optional<OverlayStrip::Side> stripKept_;
    // ...in a window of its own (OverlayStripWindow.cpp): topmost, never activated, beside the card or at a place of
    // its own - kept in window.txt (strip_left, strip_top) and back where a screen holds it
    HWND strip_ = nullptr;
    bool stripPlaced_ = false;                 // at a place of its own: the card's moves leave it there
    POINT stripPlace_ = {};                    // ...its top left corner there, on the screen
    POINT stripHover_ = {-1, -1};              // the pointer over it, in its pixels
    bool stripDragging_ = false;               // its grip held down
    POINT stripDragFrom_ = {};                 // ...where the pointer was then, on the screen
    RECT stripDragRect_ = {};                  // ...and the window
    static LRESULT CALLBACK StripProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    LRESULT handleStripMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    void paintStripWindow(HWND hwnd, HDC hdc);
    void showStripWindow(bool shown);          // with the overlay: made the first time, placed, shown; hidden with it
    int stripWindowH() const;                  // its height in the window's pixels, at the overlay's size
    // The strip's column beside the card, as the card is placed with it: its width while the strip stands there,
    // none once it has a place of its own; and of that, the part on the card's left
    int dockedStripPx() const;
    int dockedLeftPx() const;
    POINT overlayOpensAt(POINT restAt, int width, int height);   // the card's corner as the overlay opens
    void restoreStripPlace();                  // ...the strip's own place, where a screen still holds it
    void placeStripWindow();                   // at its own place or beside the card, at the overlay's size
    bool overStripGrip(int x, int y) const;    // a point of its window on the grip
    void drawStripGrip(Gdiplus::Graphics& g, const OverlayStrip::Layout& l) const;
    void startStripDrag();
    void dragStrip();
    void endStripDrag();
    bool dockDroppedStrip();                   // ...let go at the card's side: beside it there again
    // A press on the grip: a drag, or with the press before it (gripPress_) a double click - the way back
    // (putStripBack): beside the card as if it had never been docked or moved by hand
    std::optional<OverlayStrip::PointerPress> gripPress_;
    void pressStripGrip(int x, int y);
    void putStripBack();
    // Settings > Overlay, "Clicks go through to the game" while the game is in front: on, as before; window.txt
    bool overlayClicksThrough_ = true;
    static constexpr int HIT_CLICKS_THROUGH = 30;   // its box (paintSettings)
    static constexpr int HIT_EXPLAINED = 31;        // Settings > General's Open for Bedrock explained
    void setOverlayClicksThrough(bool on);
    int overlayStripPx() const;                // the strip's width in the window's pixels, at the overlay's size
    OverlayStrip::Layout stripLayout(float width) const;   // its window in the overlay's own pixels, `width` wide
    void drawOverlayStrip(Gdiplus::Graphics& g, float width, float height);
    int overlayStripItem(int clientX, int clientY) const;   // the item under a point of its window, -1 for none
    bool pressOverlayStrip(int clientX, int clientY);
    HWND stripWindow(OverlayStrip::Item item) const;
    bool stripWindowOpen(OverlayStrip::Item item) const;
    void toggleStripWindow(OverlayStrip::Item item);
    // What is in front (OverlayStrip::Front; nothing in pictures), and a window of the strip brought up over the game
    // without taking its keys - false where the game is not in front
    OverlayStrip::Front inFront() const;
    bool bringUpOverGame(HWND window);
    std::function<void(const char*)> cursorLogNote_;   // setCursorLogNote
    void noteCursorLog(const std::string& word) const {
        if (cursorLogNote_) cursorLogNote_(word.c_str());
    }
    // At opening: the side for the overlay's rest at `restAt`, and the window's corner with the strip there
    POINT stripSideAt(POINT restAt, int restW, int height);
    void settleOverlayStrip();                 // ...and when a drag ends
#ifdef _WIN32
    // The windows key: Bedrock's open windows in front of the game; pressed again in the main window, the game in
    // front of them. Delete: Star Citizen 5.0 binds it to nothing (defaultProfile.xml of LIVE 13468618), and
    // keyboards without a numpad or Insert (75 %) have it. Ctrl+Alt+B laid the player down - the game's Prone is Left
    // Ctrl, and a Ctrl combination hands the game its Ctrl first
    static constexpr UINT WINDOWS_KEY = VK_DELETE;
    static constexpr int HOTKEY_WINDOWS = 4;
    bool windowsHotkey_ = false;
    std::chrono::steady_clock::time_point windowsHotkeyRefused_{};   // when another program last held it
    HWND gameInFront_ = nullptr;               // the window they were brought in front of
    void ensureWindowsHotkey();
    void windowsInFront();
    const char* takeFront();                   // Bedrock in front from the game; how it went
#endif
    void drawOverlayFrame(Gdiplus::Graphics& g, float width, float height) const;
    // The overlay's extended style as the window in front wants it, `now` as it is: its clicks through to the game or
    // taken (OverlayStrip::clickThrough) - `taken` where the game's pointer shows on the strip's window
    // (OverlayStrip::pointerTakesStrip) or its grip is held -; and the strip's window's style so, never activated
    LONG_PTR overlayExStyle(LONG_PTR now, bool taken) const;
    void updateStripClickThrough();
    bool stripTakesPointer(OverlayStrip::Front front) const;

    // The rock view's answer, worked out once and drawn by the full window
    // and the compact overlay alike - see rockVerdict()
    struct RockVerdict {
        enum Kind { NoLoadout, Unread, HeadsOff, OutOfRange, Solo, SoloOverpowered, Crew, AllHeads, WontHold };
        Kind kind = NoLoadout;
        std::wstring headline;     // "CAPABLE SOLO"
        std::wstring who;          // the head it names - "RIGHT Helix II" - empty on a single head
        std::wstring instruction;  // "61 % laser power will hold charge steady"
        std::wstring note;         // a second line, or empty
        int head = -1;             // the head it is about, on a MOLE
        int crew = 0;              // how many heads together, when it takes more than one
        float hold = 0;            // per cent laser power at which the charge holds
        float sway = 0;            // per cent either side that the rock's instability moves it
        float floor = 0;           // the laser's minimum, per cent
        bool good = false;         // comfortable, rather than at the edge
        // The active modules the figures count as fired - "Surge", "Surge x2",
        // "Surge + Stampede" - and what the laser needs with none of them
        // running: per cent, or -1 when it will not hold then. Empty and 0
        // where no active module counts.
        std::wstring fired;
        float holdAlone = 0;
    };
    RockVerdict rockVerdict() const;
    // The active modules counted on these heads, as words - empty when none
    std::wstring firedWords(const std::vector<const MiningLoadout*>& fits) const;
    // The laser power share these heads need with no active module running, or -1
    float holdWithoutActives(const std::vector<const MiningLoadout*>& fits) const;
    // ...and the two together into a verdict: v.fired for the instruction's
    // "with Surge fired" (holdWords), the note what the laser does alone
    void sayFired(RockVerdict& v, const std::vector<const MiningLoadout*>& fits, std::wstring& note) const;
    // What a head row says about its head on its own
    struct HeadState { std::wstring words; int standing = 0; };   // 0 cannot, 1 borderline, 2 holds
    HeadState headState(int head) const;
    // The gadget's line: on the rock, needed, a help, or optional
    struct GadgetWords {
        // what the card says of it: placed on the rock in the game, picked
        // here to see what it would do, needed, would help, or worth having
        // for another reason
        enum Advice { NoGadget, Applied, IfApplied, Required, Recommended, Optional };
        Advice advice = NoGadget;
        const MiningGadget* gadget = nullptr;
        std::wstring tag, line, note;
        Gdiplus::Color tone;
    };
    GadgetWords gadgetWords() const;
    // The head off the shelf that would break a rock nothing on board holds
    // good: one head holds the rock; together: only several of them do, and
    // the line names them
    struct Suggestion { std::wstring line, note; bool good = false, together = false; };
    Suggestion headSuggestion() const;
    void drawCompactUpdateChip(Gdiplus::Graphics& g, int clientW, float leftOf);
    int  drawLocationCard(Gdiplus::Graphics& g, int clientW, int yPos, int clientH);
    void drawFooter(Gdiplus::Graphics& g, int clientW, int clientH);
    float drawKioskReads(Gdiplus::Graphics& g, int clientW, float bottom);
    void drawCompact(Gdiplus::Graphics& g, int clientW, int clientH);
    void drawOwnerButton(const DRAWITEMSTRUCT* dis);
    // ...into a picture of it; a phone's picture gives its words, where they
    // are not the button's own now, and draws it at its own size (zoom 1)
    void paintOwnerButton(Gdiplus::Graphics& g, const DRAWITEMSTRUCT* dis, const wchar_t* words = nullptr,
                          float zoom = -1.0f);

    // Helpers
    Gdiplus::Color getMineralColor(const std::string& mineral);
    Gdiplus::Color getRarityColor(Rarity rarity);
    // A rock part's quality in the colour of the rarity its band is as rare as
    Gdiplus::Color qualityColor(int quality);
    void createControls();
    void layoutControls();
    // Where the window's buttons go at a client width and height: the full
    // window's, or the overlay's at its own size grown or shrunk by `zoom`.
    // layoutControls puts the buttons there; the phone's pictures draw them
    // there.
    struct ButtonPlace {
        HWND button;
        RECT rect;
    };
    // `rail`: the header beside the rail, without the gear, the jigsaw piece
    // and the action row
    std::vector<ButtonPlace> buttonPlaces(bool overlay, int cw, int ch, float zoom, bool rail = false) const;

    // Control handles
    // The system comes from Game.log, so there are no system buttons; the
    // ores to watch for are in lookingFor_.
    HWND btnLiveMode_ = nullptr;
    HWND btnOverlay_ = nullptr;
    HWND btnOreRows_ = nullptr;   // the overlay's Rows/Line switch, lower right
    HWND btnPlan_ = nullptr;
    HWND btnCraft_ = nullptr;
    HWND btnNotes_ = nullptr;
    HWND btnKeys_ = nullptr;
    HWND btnRefinery_ = nullptr;
    HWND btnAbout_ = nullptr;
    HWND btnSettings_ = nullptr;   // the gear, left of the ?
    // The keys, on a card over the window. Where the window is too short for
    // the whole card (125 % on a 1080 px screen), its list scrolls inside it
    // as What's New's does: how far, and how tall the list and its view came
    // out the last time the card was drawn.
    bool keysOpen_ = false;
    int keysTop_ = 0;
    int keysListH_ = 0;
    int keysViewH_ = 0;
    void scrollKeys(int by);
    // The card that asks whether to back the player's data up or put a
    // backup back. It stays open after either, because it is the one place
    // with room to say how it went.
    bool backupOpen_ = false;
    std::wstring backupNotice_;
    bool backupNoticeBad_ = false;
    BackupOutcome backupOutcome_;   // Cockpit: cards
    Gdiplus::RectF backupHit_ = {0, 0, 0, 0};      // the button in the foot
    Gdiplus::RectF backupDoHit_ = {0, 0, 0, 0};    // BACK UP, on the card
    Gdiplus::RectF restoreDoHit_ = {0, 0, 0, 0};   // RESTORE, on the card
    void drawBackupCard(Gdiplus::Graphics& g, int cw, int ch);
    void showBackup(bool on);   // ...and the buttons it has to take turns with
    void backUpData();
    void restoreData();
    void drawKeysCard(Gdiplus::Graphics& g, int cw, int ch);

    // The ? card: who to tell when it reads wrong, and where to put money
    // if it earned some. Same trick as the keys card - drawn by the parent,
    // so the buttons step aside while it is up.
    bool aboutOpen_ = false;
    void showAbout(bool on);
    void drawAboutCard(Gdiplus::Graphics& g, int cw, int ch);
    Gdiplus::RectF aboutKofiHit_ = {0, 0, 0, 0};
    // ...and the same address along the foot of the window, where it is
    // seen without opening the ? card
    Gdiplus::RectF footerKofiHit_ = {0, 0, 0, 0};
    Gdiplus::RectF aboutDiscordHit_ = {0, 0, 0, 0};
    bool aboutCopied_ = false;   // the handle was put on the clipboard
    // The Blueprints window's box for the game's texts, and its last word
    bool gameTextsOn_ = false;
    std::string gameTextsNote_;
    // ...and the box beside it, for the names
    bool gameNamesOn_ = false;
    std::map<std::string, RefineryWorkload> refineryWorkloads_;
    bool refineryShareOn_ = false;
    bool refineryShareAvailable_ = false;
    RefineryShareCallback onRefineryShare_;
    bool rockShareOn_ = false;
    bool rockShareAvailable_ = false;
    RockShareCallback onRockShare_;
    // the languages offered (setLanguages), the one ticked, and the one
    // Bedrock started in
    std::vector<std::string> languagesOffered_;
    std::vector<std::wstring> languagesBy_;
    std::wstring languageFileLine_;   // "" none
    std::string languageChosen_, languageAtStart_;
    LanguageCallback onLanguage_;
    // The server's languages among those offered (no file here yet), the one being fetched and why
    // the last one was not taken (setServerLanguages)
    std::vector<std::string> languagesOnServer_;
    std::string languageLoading_;
    std::wstring languageFailedLine_;
    void offerLanguage(const std::string& code, const std::wstring& by);

    // The card that goes up by itself once, on the first start after an
    // update: what changed, and a word of thanks. Same shape as the ? card -
    // drawn by the parent, dismissed by a click anywhere, buttons step aside
    // while it is up.
    bool whatsNewOpen_ = false;
    // How far the list of changes is scrolled, in pixels, and how tall that
    // list came out the last time it was drawn. It scrolls because it grows
    // with every release. The height is measured while drawing rather than
    // guessed, so nothing has to be kept in step with the text.
    float whatsNewScroll_ = 0.0f;
    float whatsNewContent_ = 0.0f;
    float whatsNewView_ = 0.0f;
    void scrollWhatsNew(float by);
    // How far Up, Down, Page Up, Page Down, Home and End move the list of a
    // card that scrolls (What's New, the keys): a line, a view less a line,
    // all of it
    float cardScrollStep(WPARAM key, float view, float list) const;
    void showWhatsNew(bool on);
    void drawWhatsNewCard(Gdiplus::Graphics& g, int cw, int ch);

    // The buttons are child windows and are painted after their parent,
    // so they cannot be drawn over - they have to step aside.
    void showKeys(bool on);

    // Ore Finder window ("planner" in the code)
    HWND planner_ = nullptr;
    bool plannerVisible_ = false;
    std::string plannerMineral_ = "Quantainium";   // whose places are listed
    std::string plannerSystem_ = "ALL";           // ALL / STANTON / PYRO / NYX
    // Set from a [[place]] link: the finder then lists what is mined HERE
    std::string plannerPlace_;
    // What the page shows: another ore, place or system starts at its top
    std::string plannerScrollList_;
    // How tall the panels made the page at the last painting: taller than the window, it scrolls
    int plannerPageH_ = 0;
    void showPlaceFinderFor(const std::string& place);
    void showSystemFinderFor(const std::string& system);
    // The left column's two lists, as the Blueprints window has its two: the
    // ores (By ore) or the places (By place, OrePlaces.h). A click on the
    // card does not switch it - the card answers for whatever was clicked,
    // and the list marks it where it has it.
    bool plannerByPlace_ = false;
    // The place picked in the list of places, kept while the card shows an
    // ore, so the list's tab brings it back
    std::string plannerPlacePick_;
    // The list of places over all systems is longer than the column: its
    // first row in view (a heading counts as a row), where it was drawn for
    // the wheel, and whether the pick is to be brought into view on the
    // next painting (after a tab or a link)
    int plannerPlaceScroll_ = 0;
    Gdiplus::RectF plannerPlaceList_;
    bool plannerRevealPlace_ = false;
    // The list opens on the player's own system with the place they are
    // at picked, once for each place they come to: a tab clicked after
    // that stays. The system and place it was last done for:
    std::string plannerPresetFor_;
    std::string plannerPresetKey() const;
    bool presetPlannerPlaces();   // false where it had been done for this place
    // The card on a place of the list on the tabs: the one shown if the
    // list has it, else the one picked before, else where the player is,
    // else the list's first
    void settlePlannerPlace();
    // kind 0 ore, 1 system, 2 family, 3 tick box, 4 a link, 5 Report to UEX,
    // 6 the UEX tab, 7 a listing (its page), 8 a gem in the UEX tab, 9 the
    // listings' order ("price", "newest"), 10 a place in the list (what else
    // is mined there), 11 a ROC gem of a place and 12 a hand-mined one (the
    // places of that gem), 13 a family's arrow (its gems' list), 14 a gem in
    // that list ("" for all of them), 15 a field of the Aaron Halo's way in
    // ("from", "to": its list of places), 16 a place in that list, 17 a place
    // in the list of places on the left, 18 the left column's tabs ("ore",
    // "place")
    struct PlanHit { Gdiplus::RectF rect; int kind; std::string value; };
    std::vector<PlanHit> planHits_;
    static LRESULT CALLBACK PlannerProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    LRESULT handlePlannerMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    bool createPlanner();
    void placePlanner();
    void paintPlanner(HDC hdc);
    // The Ore Finder in the Cockpit look, panel by panel (OreFinderPaint.cpp): the left one's tabs over
    // the ores or the places (true where the places scroll)
    bool paintLeftPanel(Gdiplus::Graphics& g, int ch, bool byPlace);
    void paintOreList(Gdiplus::Graphics& g, float x, float y, float w, bool byPlace);
    bool paintPlaceList(Gdiplus::Graphics& g, float x, float top, float w, float bottom);
    void drawPlannerPage(HDC hdc);
    // The right column, each panel from y down; gives back where the next one begins (y: nothing drawn)
    float paintFindPanel(Gdiplus::Graphics& g, float x, float y, float w, bool byPlace, const std::string& gem);
    float paintRockPanel(Gdiplus::Graphics& g, float x, float y, float w);
    float paintSellPanel(Gdiplus::Graphics& g, float x, float y, float w, const std::string& gem);
    float paintTradesPanel(Gdiplus::Graphics& g, float x, float y, float w);
    // the ground's gem picked on the left, "" for all of them or where the system on the tabs lacks it
    std::string plannerPickedGem() const;
    static constexpr int PLANNER_WIDTH = 620;
    static constexpr int PLANNER_HEIGHT = 880;   // 840 cut the last ground row off
    // UEX's prices (setUexPrices): the WHERE TO SELL card
    bool uexEnabled_ = false;
    std::shared_ptr<const UexPrices> uexPrices_;
    long long uexFetchedAt_ = 0;
    std::string uexNote_;
    // The Ore Finder's UEX tab: what players on the UEX marketplace buy and
    // sell the picked ore for, and at what quality
    bool plannerUex_ = false;
    // For the ground's two families, the gem picked in the list of their gems
    // and in the UEX tab. Over the places "" is all of them, each place by
    // its likeliest; the UEX tab shows the first gem then.
    std::string plannerGem_;
    // The family whose arrow opened the list of its gems, "" while shut: over
    // the ore list, the family's row its anchor; a click in it picks, any
    // other click shuts it
    std::string gemMenu_;
    Gdiplus::RectF gemMenuAnchor_;
    Gdiplus::RectF gemMenuList_;
    size_t gemMenuHitsFrom_ = 0;
    void paintGemMenu(Gdiplus::Graphics& g, int ch);
    // The Aaron Halo's way in, on its card in the Ore Finder: where from and
    // where to, picked by hand until the next route is plotted ("" follows
    // where the player is and the route plotted), and the list of places
    // open over the card (1 from, 2 to; 0 shut)
    std::string haloFrom_, haloTo_;
    int haloMenu_ = 0;
    Gdiplus::RectF haloMenuAnchor_;
    Gdiplus::RectF haloMenuList_;
    size_t haloMenuHitsFrom_ = 0;
    // ...as it stands: the two places (the start falls back on ARC-L1 where
    // nothing names one in Stanton; the end is only ever a place a route
    // from there runs through the belt to, and falls back on the nearest
    // through band 5), whether the end is the route plotted, and the bands
    // the way reaches
    struct HaloPlan {
        std::string from, to;
        bool plotted = false;
        std::vector<HaloPass> passes;
    };
    HaloPlan haloPlan() const;
    // ...drawn at x, y in `width` under the Aaron Halo's ores (`draw`
    // false: only measured); how tall it is
    float drawHaloCard(Gdiplus::Graphics& g, float x, float y, float width, const HaloPlan& plan, bool draw);
    void paintHaloMenu(Gdiplus::Graphics& g, int ch);
    // the listings by price (the default), or the most lately renewed first:
    // the one sign of life the API gives (UEX has no feedback to sort by)
    bool marketByRecent_ = false;
    struct MarketEntry {
        std::shared_ptr<const std::vector<UexListing>> listings;
        long long fetchedAt = 0;
        std::string note;
    };
    std::map<std::string, MarketEntry> uexMarket_;   // by ore
    std::shared_ptr<const UexThreads> uexThreads_;
    // The gear's shops (setGearShops) and where the player is, to list them
    // nearest first (setWhereAt)
    std::shared_ptr<const UexShops> gearShops_;
    std::shared_ptr<const ShopCatalogue> shopCatalogue_;
    std::string shopCatalogueNote_;
    // The Shops page (shopsPage_): what is typed, which list (ShopSegment),
    // how far down it is scrolled, the entry whose shops are unfolded ("" none),
    // and where its lists' names and its rows were drawn
    bool shopsPage_ = false;          // the Shops page is up (showShopsPage)
    bool shopsPageOpened_ = false;    // ...and has been, in this run
    std::wstring shopsTyped_;
    int shopsSegment_ = 0;
    float shopsScroll_ = 0.0f;
    std::string shopsOpen_;
    float shopsOpenY_ = 0.0f, shopsOpenExtra_ = 0.0f;   // that row's top, and what its panel adds
    std::vector<Gdiplus::RectF> shopsSegmentHits_;
    struct ShopsHit {
        Gdiplus::RectF rect;
        int blueprint;      // the recipe its pill opens; -1 a row (or Less), which unfolds or folds
        std::string item;
    };
    std::vector<ShopsHit> shopsHits_;
    void showShopsPage();
    void leaveShopsPage();
    void shopsFromTheTop();
    bool shopsTyping() const;   // the search has the caret
    void shopsChar(HWND hwnd, wchar_t c);
    void shopsKey(HWND hwnd, WPARAM key);
    void scrollShops(int wheelDelta);
    std::wstring shopsStatus() const;
    void drawShopsPage(Gdiplus::Graphics& g, int cw, int ch);
    void pressShops(HWND hwnd, float px, float py);
    // What a shop list's row shows on the Gear and the Shops page alike
    // (ShopRows.cpp): the nearest shop's price ending at `right` on
    // `baseline`, and where it begins; the line of the nearest places from
    // `x`, `room` wide, brighter where `lit` says the pointer is on its words
    // (gives back where they are; no shop known: says so); every shop in a
    // table, `shopPanelHeight` tall, and where its Less takes a click; and
    // the fades where a list goes on above `view` or below `bottom`
    static constexpr float SHOP_PRICE_COLUMN = 62.0f;   // px at 100 %: what a list keeps at its right for the price
    // ...and where such a row's lines stand, px at 100 % (gear_shops_cockpit)
    struct ShopRow {
        static constexpr float TWO_LINES = 48.0f;   // a name's line and the shop line
        static constexpr float ONE_LINE = 30.0f;    // a name's line alone
        static constexpr float NAME_BASE = 20.0f, LINE_BASE = 39.0f;
        static constexpr float TABLE_TOP = 32.0f, TABLE_UNDER = 6.0f, TABLE_SIDE = 8.0f;   // an unfolded row's shops
    };
    float drawShopPrice(Gdiplus::Graphics& g, double price, float right, float baseline);
    Gdiplus::RectF drawShopLine(Gdiplus::Graphics& g, const std::vector<ShopInOrder>& shops, const std::string& item,
                                float x, float base, float room, const std::function<bool(const Gdiplus::RectF&)>& lit);
    float shopPanelHeight(size_t shops) const;
    Gdiplus::RectF drawShopPanel(Gdiplus::Graphics& g, const std::vector<ShopInOrder>& shops,
                                 const Gdiplus::RectF& panel, const std::function<bool(const Gdiplus::RectF&)>& lit);
    void drawListFades(Gdiplus::Graphics& g, const Gdiplus::RectF& view, float bottom, bool above, bool below);
    std::string gearShopsNote_;
    std::string wherePlace_, whereSystem_;
    // The Gear page (gearPage_): which list, how far down it is scrolled,
    // the item whose shops are unfolded (by its name at UEX), and where its
    // pieces were drawn
    int gearTab_ = 0;   // 0 laser heads, 1 modules, 2 gadgets
    float gearScroll_ = 0.0f;
    std::string gearOpen_;
    struct GearHit {
        Gdiplus::RectF rect;
        // 0 a list's tab (value: the list), 5 an item's shop line, which
        // unfolds its shops, 6 Less under them, 9 the unfolded item's row,
        // both of which fold them again (5, 6, 9: the item's index in its
        // table), 10 a gadget's i, which shows what it does under the
        // pointer and takes no click (MINING_GADGETS)
        int kind;
        int value;
        std::string item;   // 5, 6 and 9: the item's name at UEX
    };
    std::vector<GearHit> gearHits_;
    void showGearPage();
    // The Wallet page (walletPage_): what the app last sent, and its sessions
    // by day; the tab - the day, its summary, or History with the days before
    // it -, the one picked there (-1: their list), how far down it is
    // scrolled, and what takes a click
    WalletView wallet_;
    std::vector<WalletDay> walletDays_;
    int walletTab_ = 0;
    int walletPick_ = -1;
    float walletScroll_ = 0.0f;
    struct WalletHit { Gdiplus::RectF rect; int kind; int value; };   // kind 0 a day, 1 back to the list, 2 Settings, 3 a tab
    std::vector<WalletHit> walletHits_;
    void showWalletPage();
    void leaveWalletPage();
    void walletFreshLook();   // a fresh look: the day going on, at the top, the goal's picker down
    void scrollWallet(int wheelDelta);   // what is under the balance, a notch of the wheel (WM_MOUSEWHEEL's delta)
    void drawWalletPage(Gdiplus::Graphics& g, int cw, int ch);
    // Cockpit: Wallet - its panels, each gives back its bottom where something stands under it
    float drawWalletBalance(Gdiplus::Graphics& g, float cardX, float cardW, float y, bool live);
    float drawWalletNoUpdates(Gdiplus::Graphics& g, float cardX, float cardW, float y);
    float drawWalletNoBalance(Gdiplus::Graphics& g, float cardX, float cardW, float y);
    void drawWalletSettingsButton(Gdiplus::Graphics& g, float x, float mid, const wchar_t* words);
    float drawWalletChart(Gdiplus::Graphics& g, float cardX, float cardW, float y, const WalletDay& s,
                          const std::wstring& name, bool going, bool picked, const Gdiplus::RectF& view);
    float walletChangesHeight(Gdiplus::Graphics& g, const WalletDay& s, float left, float right);
    void drawWalletChanges(Gdiplus::Graphics& g, float cardX, float cardW, float y, const WalletDay& s,
                           const Gdiplus::RectF& view);
    void drawWalletFacts(Gdiplus::Graphics& g, const std::vector<WalletFact>& facts, float x, float base, float room);
    float drawWalletSummaryHead(Gdiplus::Graphics& g, float cardX, float cardW, float y, const std::wstring& name,
                                const WalletDay& s, const WalletPeriodSums* period, long long total, bool going,
                                const Gdiplus::RectF& view);
    float walletSharesHeight(size_t rows) const;
    float drawWalletShares(Gdiplus::Graphics& g, float cardX, float cardW, float y, bool earned,
                           const std::vector<std::pair<std::string, long long>>& rows, const Gdiplus::RectF& view);
    void drawWalletHistory(Gdiplus::Graphics& g, float cardX, float cardW, float y, const std::vector<int>& earlier,
                           bool afterToday, const Gdiplus::RectF& view);
    void pressWallet(HWND hwnd, float px, float py);
    // The Day tab's changes up close (WalletChange.cpp): the change whose panel is open (0 none) - KIND or SPLIT, by
    // what it is (changePanel) -, the rows' moments by the hit's value, where a kind set there goes, the pieces drawn
    long long walletOpen_ = 0;
    std::vector<long long> walletRowsAt_;
    WalletKindCallback onWalletKind_;
    bool walletHit(const Gdiplus::RectF& r, const Gdiplus::RectF& view, int kind, int value);
    void drawWalletExport(Gdiplus::Graphics& g, float right, float y, float h, const Gdiplus::Font& font);
    void drawWalletRow(Gdiplus::Graphics& g, const Wallet::Change& c, const Gdiplus::RectF& row,
                       const Gdiplus::RectF& view);
    std::vector<Gdiplus::RectF> walletKindChips(Gdiplus::Graphics& g, float left, float right, float top);
    float walletPanelRoom(Gdiplus::Graphics& g, const WalletDay& day, float left, float right);
    float drawWalletPanel(Gdiplus::Graphics& g, const Wallet::Change& c, float left, float right, float top,
                          const Gdiplus::RectF& view);
    float drawWalletKind(Gdiplus::Graphics& g, const Wallet::Change& c, float left, float right, float top,
                         const Gdiplus::RectF& view);
    float drawSalePill(Gdiplus::Graphics& g, const Wallet::Change& c, float right, float baseline);
    void pressWalletChange(int kind, int value);
    void setWalletKindHere(long long at, const std::string& kind);
    void exportWalletCsv();
    // The SPLIT panel (WalletSplitPanel.cpp): among how many - kept while Bedrock runs -, the refinery bill taken off
    // first (ticked again for each change opened), "Copied" said on its button for a moment (TIMER_WALLET_COPIED)
    int walletSplitPlayers_ = SPLIT_PLAYERS_MIN;
    bool walletSplitBill_ = true;
    bool walletCopied_ = false;
    float walletSplitRoom(bool withBill) const;
    long long walletShareOf(const Wallet::Change& income) const;
    float drawWalletSplit(Gdiplus::Graphics& g, const Wallet::Change& c, float left, float right, float top,
                          const Gdiplus::RectF& view);
    void pressWalletSplit(int kind);
    void walletCopiedEnd();
    // The day the balance is from: the one going on, else the last (also
    // while the game loads, and with Game Telemetry off); -1 none (WalletPage.cpp)
    int walletCurrent() const;
    // ...the day whose course and changes the page shows (the Day tab's, History's pick; -1 none), and Esc on the
    // page: the open thing shown closed (walletEscCloses) - false where there was none
    int walletShownDay() const;
    bool closeWalletShown();
    bool closeWalletOpen();   // ...the open thing shown closed, wherever the Wallet shows (false: none)
    // The Summary's period (WalletPeriod: Today, the last 7 or 30 days, all),
    // kept while the app runs; the row that picks it under the tabs (hit kind
    // 10, the period) - the y under it -, and the chart of its days, a card
    // at `card` (WalletPage.cpp)
    int walletPeriod_ = 0;
    float drawWalletPeriodRow(Gdiplus::Graphics& g, float x, float y, float h);
    void drawWalletBars(Gdiplus::Graphics& g, const Gdiplus::RectF& card, const WalletPeriodSums& sums);
    // Summary's card BY ACTIVITY, under the head card on Today and under the
    // days' on the others (WalletActivityCard.cpp): the period's money by
    // activity and the time recorded, a row opened at a time (hit kind 30, the
    // activity; walletActivityOpen_ a WalletActivity, -1 none). The period's
    // sums, the room the card takes (the gap under it too; 0 without a row),
    // and the card drawn at `at` (its x, width and top) - the y under it
    int walletActivityOpen_ = -1;
    ActivitySums walletActivitySums(const WalletPeriodSums& sums) const;
    float walletActivityHeight(const ActivitySums& sums) const;
    float drawWalletActivity(Gdiplus::Graphics& g, const Gdiplus::RectF& at, const ActivitySums& sums,
                             const Gdiplus::RectF& view);
    // The page's clip for a line from `top` to `bottom`: the view, pulled
    // before the line where its edge would cut it (drawn whole or not at all) - and that clip, for its hits
    static Gdiplus::RectF wholeLineClip(Gdiplus::Graphics& g, const Gdiplus::RectF& view, float top, float bottom);
    // The savings goal (WalletGoalCard.cpp, WalletGoal.h): the goal kept in
    // WALLET_GOAL_FILE; its row in the balance card (hit kind 45) and the
    // picker in the page's place under the card - up, its tab, what is typed,
    // the rows drawn (hit kinds 46-48); UEX's ships, and the gear shops the
    // goal's price was last taken from
    WalletGoal walletGoal_;
    bool walletGoalOpen_ = false;
    int walletGoalTab_ = 0;
    std::wstring walletGoalTyped_;
    std::vector<GoalItem> walletGoalRows_;
    std::shared_ptr<const std::vector<GoalItem>> walletGoalShips_;
    std::string walletGoalShipsNote_;
    std::shared_ptr<const UexShops> walletGoalGearFrom_;
    void loadWalletGoal();
    void keepWalletGoal(const WalletGoal& goal);
    void refreshWalletGoalGear();
    bool walletGoalPickerUp() const;
    bool walletGoalTyping() const;   // the picker has the keys
    float walletGoalRowHeight();     // what the row adds to the balance card
    void drawWalletGoalRow(Gdiplus::Graphics& g, float cardX, float cardW, float top, long long balance);
    void drawWalletGoalPicker(Gdiplus::Graphics& g, float cardX, float cardW, float top, int ch, long long balance);
    void openWalletGoalPicker(bool open);
    void pressWalletGoal(int kind, int value);
    void pickWalletGoal(const GoalItem& item);
    void walletGoalChar(HWND hwnd, wchar_t c);
    bool walletGoalKey(HWND hwnd, WPARAM key);
    // ...and what the rail says under the Wallet's icon: the balance in
    // short, green where the day has brought aUEC in, red where it has
    // cost; "Wallet" while there is none. `figure` where it is the balance.
    std::wstring railWalletWord(Gdiplus::Color& ink, bool& figure) const;
    void drawGearPage(Gdiplus::Graphics& g, int cw, int ch);
    void pressGear(HWND hwnd, float px, float py);

    // The Feedback page (feedbackPage_): a message and a name typed into two
    // fields the window paints itself (TextField.h), the debug folder's
    // tick, Send, and what came of it. What is typed and the tick stay for
    // the session, in memory only.
    bool fbAvailable_ = false;     // the build carries the service's address: the Community page has the tab
    std::string crewHandle_;       // the player's in-game handle off the game's log; "" none known
    CrewCalls crewCalls_;
    std::string crewDiscord_;      // the Discord name typed last
    Crews::Crew crewAlong_;        // what goes along with a post now (setCrewAlong)
    // The crews as last listed, the service's clock when it listed them and
    // the app's then, for their ages to count on from; the crews reported
    // this session, kept off the list (Crews::others)
    std::vector<Crews::Crew> crews_;
    bool crewsRead_ = false;       // a list has come
    Crews::Outcome crewsOutcome_ = Crews::Outcome::Done;   // ...what came of the last ask
    long long crewsClock_ = 0;
    std::chrono::steady_clock::time_point crewsAt_{};
    // The crews kept off the list this session: the ones reported, and the
    // player's own once it went (Crews::went)
    std::set<std::string> crewsOff_;
    // The player's own crew while it is listed (an empty id: none), drawn
    // on top as LISTED with Remove: as it was posted
    // (Crews::listedAs), then as the list has it
    Crews::Crew ownCrew_;
    bool ownCrewEnded_ = false;    // it went on the service's side (gone, its time up): a line says so
    // A request about it that did not go - "remove" - and what
    // came of it; "" none
    std::string ownCrewFailed_;
    Crews::Outcome ownCrewOutcome_ = Crews::Outcome::Done;
    // A crew's Discord name (1) or handle (2) just copied, for a moment
    // (TIMER_CREW_COPIED); 0 nothing
    std::string crewCopiedId_;
    int crewCopied_ = 0;
    // The Discord link (DiscordLink.h): whether the build has a community
    // address (the rail's entry), what asks the service, and the player's
    // own handle's link as last asked (for crewHandle_; not read: none known)
    bool communityAvailable_ = false;
    LinkCalls linkCalls_;
    DiscordLink::State ownLink_;
    // The player's handle is linked: the Discord card says LINKED, the post
    // form goes with the linked name
    bool ownLinked() const;
    // The Discord name a post goes with: the linked one, else the one typed
    std::string crewDiscordSent() const;
    // The player's own crew is listed with a name and has no voice channel
    // because its handle is not linked: a line says so, Link account by it
    bool ownWantsLink() const;
    // Join voice: the crew's voice channel (its invite) in the browser
    void joinVoice(const std::string& id);
    void askOwnLink();
    // A crew's rep unfolded under it (its id; "" none), and the links asked
    // for crews' handles - by handle in lower case -, the ones that came
    // back without an answer apart
    std::string repOpen_;
    std::map<std::string, DiscordLink::State> repStates_;
    std::set<std::string> repFailed_;
    void toggleRep(const Crews::Crew& crew);
    // The link form (LinkForm.cpp), in the crews' place on the Crews tab:
    // the handle off the game, the code typed into a field of one line,
    // Link and Cancel, and what came of a code sent. The code stays for the
    // session, in memory only.
    bool linkForm_ = false;
    TextField linkCode_{false, DiscordLink::CODE_TYPED_MOST};
    enum class LinkSendState { Idle, Linking, Refused };
    LinkSendState linkState_ = LinkSendState::Idle;
    DiscordLink::Sent linkRefusal_;   // Refused: what came of the code
    // Where Link account and the form's pieces were drawn, in the page's pixels
    Gdiplus::RectF linkAccountRect_, linkCodeRect_, linkSendRect_, linkCancelRect_;
    void openLinkForm();
    void closeLinkForm();
    // Cockpit: Community. The Discord panel at the page's head; beside its
    // Join, Link account or the link's state, its name within `room`
    void drawDiscordPanel(Gdiplus::Graphics& g, int cw);
    void drawLinkPlace(Gdiplus::Graphics& g, const Gdiplus::RectF& room);
    void drawLinkForm(Gdiplus::Graphics& g, int cw, int ch);
    bool pressLinkForm(HWND hwnd, float px, float py);
    bool linkKey(HWND hwnd, WPARAM key);
    void linkChar(HWND hwnd, WPARAM c);
    void sendLinkForm();
    // The Community page (communityPage_): Bedrock's Discord over two tabs,
    // the crews and the feedback
    int communityTab_ = 0;         // 0 the crews, 1 the feedback: the one shown last
    float crewScroll_ = 0.0f;      // how far down the crews are scrolled
    std::chrono::steady_clock::time_point crewsAskedAt_{};   // the list last asked for
    // Where Join, Post your crew and the tabs were drawn, in the page's pixels
    Gdiplus::RectF joinRect_, postCrewRect_;
    std::vector<Gdiplus::RectF> communityTabRects_;
    // ...and the crews' own: a Discord name (1), Copy handle (2), Report (3),
    // the player's Remove (5), a linked handle's rep (6), Join
    // voice (7), and Link account in the player's own crew (8)
    struct CrewHit {
        int kind = 0;
        std::string id;
        Gdiplus::RectF rect;
    };
    std::vector<CrewHit> crewHits_;
    void showCommunityPage();
    void leaveCommunityPage();
    void pickCommunityTab(int tab);
    void askCrews();
    void crewsTick();   // TIMER_CREWS: the list again while the Crews tab shows
    // The service's clock now: its clock at the last list, counted on since
    // (the PC's where no list came yet)
    long long crewsNow() const;
    void drawCommunityPage(Gdiplus::Graphics& g, int cw, int ch);
    void drawCrews(Gdiplus::Graphics& g, int cw, int ch);
    // A click on the page's own - Join, a tab, Post your crew, the form, a
    // crew's buttons -, false elsewhere (the Feedback tab's fields take it);
    // the wheel on the crews
    bool pressCommunity(HWND hwnd, float px, float py, bool shift);
    void wheelCommunity(HWND hwnd, int notches);
    // A crew's Discord name (1) or handle (2) onto the clipboard, "Copied" a moment
    void copyCrew(const std::string& id, int what);

    // The post form on the Crews tab (CrewForm.cpp), in place of the list:
    // the handle off the game, the Discord name, the crew's name and the text
    // typed into three fields the window paints itself (TextField.h), what
    // goes along, Post and Cancel, and what came of a post. What is typed
    // stays for the session, in memory only; the Discord name of a post that
    // went is kept (crew_discord=).
    bool crewForm_ = false;        // the form is up, on the Crews tab
    TextField crewName_{false, 40};
    TextField crewText_{false, Crews::TEXT_MOST};
    // The crew's name (Crews::crewName): its title in the list, and its voice
    // channel's name
    TextField crewTitle_{false, Crews::NAME_MOST};
    float crewTitleScroll_ = 0.0f;   // how far it is moved to the left under its field
    int crewTyping_ = 1;           // the field with the caret: 1 the Discord name, 2 the text, 3 the crew's name
    enum class CrewPostState { Idle, Posting, Refused };
    CrewPostState crewPostState_ = CrewPostState::Idle;
    Crews::Answer crewRefusal_;    // Refused: what came of the post
    bool crewCaretOn_ = true;      // the caret's blink
    bool crewCaretAtEnd_ = false;  // the caret at the end of a line broken inside a word
    float crewGoalX_ = -1.0f;      // the arrows up and down keep to this place across the text's lines
    float crewNameScroll_ = 0.0f;  // how far the Discord name is moved to the left under its field
    bool crewToCaret_ = false;     // the next painting brings the caret into view
    bool crewDragging_ = false;    // the button held down in a field: the pointer marks
    DWORD crewClickAt_ = 0;        // the last click in a field: when, where and the how-manieth in a row
    POINT crewClickPlace_ = {0, 0};
    int crewClicks_ = 0;
    char32_t crewHalf_ = 0;        // the first half of a character Windows sends in two
    // Where the form's pieces were drawn, in the page's pixels
    Gdiplus::RectF crewNameRect_, crewTextRect_, crewPostRect_, crewCancelRect_;
    Gdiplus::RectF crewTitleRect_;
    // The text's lines as last laid out, and what for
    std::vector<TextLine> crewLines_;
    unsigned long long crewLinesOf_ = ~0ull;
    float crewLinesRoom_ = -1.0f, crewLinesSize_ = -1.0f;
    bool crewFormUp() const { return communityPageUp() && communityTab_ == 0 && (crewForm_ || linkForm_); }
    // The form is up and nothing lies over the page: every key is its own
    bool crewTyping() const {
        return crewFormUp() && !(keysOpen_ || aboutOpen_ || backupOpen_ || whatsNewOpen_ || uexWelcome_.step);
    }
    void openCrewForm();
    void closeCrewForm();
    void drawCrewForm(Gdiplus::Graphics& g, int cw, int ch);
    // A click in the form: true where it was the form's (a field, Post, Cancel)
    bool pressCrewForm(HWND hwnd, float px, float py, bool shift);
    void dragCrewForm(HWND hwnd, float px, float py);
    // A key and a character for the field with the caret: Tab to the other
    // field, Enter posts, Esc closes the form
    bool crewKey(HWND hwnd, WPARAM key);
    void crewChar(HWND hwnd, WPARAM c);
    void postCrewForm();
    TextField& crewField() { return crewTyping_ == 2 ? crewText_ : crewTyping_ == 3 ? crewTitle_ : crewName_; }
    // The field Tab goes to from `from` (Shift+Tab: `back`): the Discord
    // name, the crew's name, the text and round again - the Discord name
    // left out where the player's handle is linked (no field then)
    int nextCrewField(int from, bool back) const;
    const std::vector<TextLine>& crewLines(Gdiplus::Graphics& g, const Gdiplus::Font& font, float room);
    Gdiplus::RectF crewInside(int field) const;
    float crewPitch() const;
    size_t crewPlaceAt(Gdiplus::Graphics& g, int field, float px, float py, bool& atEnd);
    void crewTouched(HWND hwnd, bool edited);
    int fbGame_ = 0;               // the game's version as a message carries it; 0 not known
    bool fbInstallSent_ = false;   // the installation number goes along
    FeedbackCallback onFeedback_;
    TextField fbText_{true, Feedback::TEXT_MOST};
    TextField fbName_{false, Feedback::NAME_MOST};
    int fbTyping_ = 0;             // the field with the caret: 1 the message, 2 the name; 0 neither
    bool fbAttach_ = true;         // Attach debug folder: on at every start
    enum class FeedbackState { Idle, Sending, Answered };
    FeedbackState fbState_ = FeedbackState::Idle;
    int fbStatus_ = 0;             // Answered: the status the service answered with
    Feedback::DebugOutcome fbDebug_ = Feedback::DebugOutcome::None;   // ...what came of the debug folder
    int fbDebugStatus_ = 0;        // ...and the status its upload was answered with
    std::int64_t fbUpSent_ = 0;    // Sending: the debug folder's bytes out, and its size (0: not going up yet)
    std::int64_t fbUpTotal_ = 0;
    bool fbCaretOn_ = true;        // the caret's blink
    bool fbCaretAtEnd_ = false;    // the caret at the end of a line broken inside a word, not at the next one's start
    float fbGoalX_ = -1.0f;        // the arrows up and down keep to this place across lines
    float fbScroll_ = 0.0f;        // how far down the message is scrolled
    float fbNameScroll_ = 0.0f;    // ...and the name to the right
    bool fbToCaret_ = false;       // the next painting brings the caret into view
    bool fbDragging_ = false;      // the button held down in a field: the pointer marks
    DWORD fbClickAt_ = 0;          // the last click in a field: when, where and the how-manieth in a row
    POINT fbClickPlace_ = {0, 0};
    int fbClicks_ = 0;
    char32_t fbHalf_ = 0;          // the first half of a character Windows sends in two
    // Where the page's pieces were drawn, in the page's pixels
    Gdiplus::RectF fbTextRect_, fbNameRect_, fbTickRect_, fbSendRect_;
    // The message's lines as last laid out, and what they were laid out for
    std::vector<TextLine> fbLines_;
    unsigned long long fbLinesOf_ = ~0ull;
    float fbLinesRoom_ = -1.0f, fbLinesSize_ = -1.0f;
    // A field has the caret and nothing lies over the page: every key is its own
    bool feedbackTyping() const {
        return feedbackPageUp() && fbTyping_ != 0 &&
               !(keysOpen_ || aboutOpen_ || backupOpen_ || whatsNewOpen_ || uexWelcome_.step);
    }
    void showFeedbackPage();
    void leaveFeedbackPage();
    void drawFeedbackPage(Gdiplus::Graphics& g, int cw, int ch);
    // A click, the pointer dragged with the button down, the wheel
    void pressFeedback(HWND hwnd, float px, float py, bool shift);
    void dragFeedback(HWND hwnd, float px, float py);
    void wheelFeedback(HWND hwnd, int notches);
    // A key and a character for the field with the caret; true where the
    // field took it
    bool feedbackKey(HWND hwnd, WPARAM key);
    void feedbackChar(HWND hwnd, WPARAM c);
    void sendFeedback();
    // The field with the caret, the message's lines and where a field's text
    // stands (1 the message, 2 the name)
    TextField& feedbackField() { return fbTyping_ == 2 ? fbName_ : fbText_; }
    const std::vector<TextLine>& feedbackLines(Gdiplus::Graphics& g, const Gdiplus::Font& font, float room);
    Gdiplus::RectF feedbackInside(int field) const;
    float feedbackPitch() const;
    // The place in the message, or in the name, nearest to a point of the page
    size_t feedbackPlaceAt(Gdiplus::Graphics& g, int field, float px, float py, bool& atEnd);
    // The caret moved or the text changed: shown, and brought into view
    void feedbackTouched(HWND hwnd, bool edited);
    // A laser put on the head shown, picked in Edit ship's list: the
    // crafted figure goes aside with the one that leaves, the modules are
    // packed and trimmed to the new one's slots. The caller stores the head
    // and saves.
    void putHeadLaser(const MiningLaser* laser);
    // The module fields are three slots. `module` null empties that slot.
    void setSlotModule(int slot, const MiningModule* module);
    // A click while the ship's list is down: a fit picked, a new one added
    // and its card opened, or the list shut - over the scan page or the Gear
    // page alike
    void pressShipPicker(float px, float py);
    std::string marketOre() const;                    // the ore or gem the UEX tab is on
    void paintMarketColumn(Gdiplus::Graphics& g, int cw, int ch, float cardX, float top);
    // The rock view's line: what a player on UEX pays for the best part of
    // quality 900 or more; "" where there is none to say
    std::wstring rockMarketLine() const;
    // A UEX card: over the Ore Finder (its foot's link), or offered once over
    // the main window at the first start. Its steps:
    // 1 the account - what it gives, the key; once a key is in, 3 asks
    // whether to report prices: No keeps the account without reports, Yes
    // leads to 2, the screenshots of the first 90 days - Agree, and reporting
    // is on; Decline, and it is off, the account kept. 0 is shut.
    UexAccount uexAccount_;
    UexAccountCallback onUexAccount_;
    struct CardHit { Gdiplus::RectF rect; int action; };
    struct UexCardView {
        int step = 0;
        bool welcome = false;        // the first start's offer, over the main window
        int keyChangesAtPaste = -1;  // Paste key pressed: on to the question once a key is kept
        std::vector<CardHit> hits;
        Gdiplus::RectF rect;
    };
    UexCardView uexCard_;            // over the Ore Finder
    UexCardView uexWelcome_;         // over the main window
    bool uexOfferPending_ = false;
    bool explainedPending_ = false;  // Bedrock explained offered at the start, not open yet (offerExplained)
    ExplainedShownCallback onExplainedShown_;
    // The window busy for the start's things (tickStartCards): hidden, the overlay, headless, a card or the news
    // window up
    bool startCardWaits() const;
    // The UEX Datarunner's card over the main window: the picture shown, its
    // rows scrolled, the value being typed or the list dropped, what can be
    // pressed; the pieces of the pictures at the size they are drawn
    DatarunnerState datarunner_;
    DatarunnerCallback onDatarunner_;
    FabricatorFoot fabricatorFoot_;          // the fabrication kiosk on the foot; no words for none
    Gdiplus::RectF kioskReads_;              // ...its list over the page's end, which takes the clicks there
    bool datarunnerOpen_ = false;
    int drIndex_ = 0;                        // a picture of the visit on the card
    float drScroll_ = 0;
    int drEditRow_ = -1, drEditField_ = 0;   // 6 stock, 7 price
    int drEditShot_ = 0;                     // ...of the picture with that id
    std::wstring drEntry_;
    int drListKind_ = 0, drListRow_ = -1;    // 5 levels, 8 commodities, 9 terminals
    int drListShot_ = 0;                     // ...of the picture with that id
    std::wstring drFilter_;
    // what can be pressed: of the picture with the id `shot`, 0 the card's
    struct DrHit { Gdiplus::RectF rect; int kind; int row; int value; int shot = 0; };
    std::vector<DrHit> drHits_;
    Gdiplus::RectF drRect_, drRows_, drList_, drListAnchor_;
    Gdiplus::RectF datarunnerHit_;            // the foot's way in
    int datarunnerHitShot_ = 0;               // ...to the picture its line is about; 0 the card's own
    std::map<std::string, std::unique_ptr<Gdiplus::Bitmap>> drSnippets_;
    int datarunnerWaiting() const;            // visits with pictures still to be sent or let go
    bool datarunnerReady(size_t i) const;     // ...picture i, nothing in the way of its Send
    std::vector<std::vector<size_t>> datarunnerVisits() const;   // Datarunner::visitsOf
    size_t datarunnerVisitAt(const std::vector<std::vector<size_t>>& visits) const;   // ...the card's
    // `evenEmpty`: the rail's page, which opens with no picture waiting too
    void showDatarunner(bool on, bool evenEmpty = false);
    void drawDatarunnerCard(Gdiplus::Graphics& g, int cw, int ch);
    // Cockpit: Datarunner - its page's head and TERMINAL panel
    void drawDatarunnerHead(Gdiplus::Graphics& g, int cw, bool howItWorks);
    void drawDatarunnerTerminal(Gdiplus::Graphics& g, int cw, const std::wstring& name, bool known,
                                const std::wstring& place, bool editable);
    void pressDatarunner(const DrHit& hit, HWND owner);
    bool datarunnerChar(wchar_t c);           // a key typed while the card is up
    void datarunnerDo(int action, int shot, int row, int value);   // `shot` 0: the card's picture
    void endDatarunnerEdit();
    void commitDatarunnerEdit();
    std::vector<std::pair<std::wstring, int>> datarunnerListEntries() const;
    Gdiplus::Bitmap* datarunnerSnippet(const Datarunner::Shot& shot, size_t row, int w, int h);
    void drawUexCard(Gdiplus::Graphics& g, int cw, int ch, UexCardView& view, POINT hover);
    void pressUexCard(int action, UexCardView& view, HWND owner);
    void showUexWelcome(int step);   // ...and the main window's buttons, which take turns with it
    void closeUexWelcome();          // ...and tells the application the offer was made
    // The UEX account card over the main window, asked for (the Datarunner's
    // introduction): no first-start offer, and Close goes back to what is under it
    void showUexAccountCard();
    // The Datarunner's introduction: how it works, over its page - when the
    // rail opens the page, until "Don't show next time" was ticked once
    // (UexAccount::introOff), and from "How it works" at any time. It moves
    // on by itself, step after step (introAt), until a wheel, a key or a
    // click takes over.
    bool drIntro_ = false;
    bool drIntroTicked_ = false;    // the box, as it stands
    bool drIntroAuto_ = false;      // still moving on by itself
    std::chrono::steady_clock::time_point drIntroStart_;
    long long drIntroAtMs_ = -1;    // --screenshot only: where it stands, instead of the clock
    float drIntroScroll_ = 0.0f;    // the steps' offset in their view
    int drIntroLit_ = 0;            // the step lit once nothing moves by itself
    std::vector<float> drIntroTops_;   // each step's top in the steps, from the last paint
    float drIntroView_ = 0.0f, drIntroContent_ = 0.0f;
    std::unique_ptr<Gdiplus::Bitmap> drIntroShots_[2];   // the terminal in the game, a row checked
    void showDatarunnerIntro(bool on);
    void stopDatarunnerIntro();     // a wheel, key or click: the player reads on by themselves
    void drIntroTick();
    void drawDatarunnerIntro(Gdiplus::Graphics& g, int cw, int ch);

    // Refinery window: the station table
    HWND refinery_ = nullptr;
    bool refineryVisible_ = false;
    std::string refinerySystem_ = "ALL";   // ALL / STANTON / PYRO / NYX
    // What is in the hold: indices into REFINERY_MATERIALS. Empty means
    // nothing ticked, and then the list shows every station's specialities
    // rather than pretending to rank them.
    std::vector<int> refineryPicked_;
    bool refineryPicked(int material) const;
    // How much of each, in SCU, indexed like REFINERY_MATERIALS. A hold is
    // not a list of ores, it is a list of amounts - and the yield, the bill
    // and the wait all scale with them.
    std::vector<float> refineryAmount_;
    float refineryAmountOf(int material) const;
    void refineryStep(int material, float by);
    void refinerySet(int material, float v);
    // A hold is almost never a round number of SCU - 1.47 is the normal
    // case and 2 is the rare one - and no ladder of steps reaches 1.47
    // without a lot of clicking. So the figure can be typed: click it,
    // type what the cargo screen says, Enter. -1 when nothing is being
    // typed; the buffer holds the digits until they are committed, so a
    // half-typed "1." never reaches the calculation.
    int refineryTyping_ = -1;
    std::wstring refineryTypeBuf_;
    void refineryTypeStart(int material);
    void refineryTypeCommit();
    void refineryTypeCancel();
    // Pyrometric Chromalysis, not the first row of the table. It keeps the
    // whole yield and takes twice the base time; Dinyx keeps just as much
    // but takes twelve times as long, and nobody waits that out. The usual
    // pick is the costliest method, with high yield and high speed.
    int refineryMethod_ = 2;    // index into REFINING_METHODS
    // The method is picked from a dropped list (a row of nine chips reads
    // as a caption, not as something to click).
    // True while the list is down: every click then closes it, one on an
    // entry picks first; the arrows walk it, Enter and Esc close it.
    bool refineryMethodOpen_ = false;
    // The stations by price instead of by yield ("Cheapest"): the lowest
    // surcharge first, then the fewest aUEC per SCU refined
    bool refineryCheapest_ = false;
    // The shopping list needs ONE station, not a ranking: it is answering
    // "how much do I have to mine", and that depends on where it is refined.
    int cartStation_ = 0;       // index into REFINERIES
    // A crafting material against the refinery's list, or -1. The two name
    // things differently - "Titanium" against "Titanium (Ore)" - so the
    // match is on the part before the bracket.
    static int refineryIndexOfCraftMaterial(int craftMaterial);
    // kind 0 material, 1 system, 2 clear the picks, 3 the method field,
    // 4 less of a material, 5 more of it, 6 its amount (typed in),
    // 7 an entry of the dropped method list, 8 the work orders' tab,
    // 9 an order's "Collected" (value: its place in refineryOrders_),
    // 10 the box that shares the workloads, 11 the order of the stations
    // (value 0 best yield, 1 cheapest), 12 a running order's calendar code,
    // unfolded or folded (the same)
    struct RefHit { Gdiplus::RectF rect; int kind; int value; };
    std::vector<RefHit> refHits_;
    static LRESULT CALLBACK RefineryProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    LRESULT handleRefineryMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    bool createRefinery();
    void placeRefinery();
    void paintRefinery(HDC hdc);
    // The work orders' view, under the tabs where the calculator otherwise is
    std::vector<RefineryOrder> refineryOrders_;
    bool refineryOrdersView_ = false;
    // The first station and the first work order in view, for when there
    // are more than the window has room for; the wheel walks them
    int refineryScroll_ = 0;
    int refineryOrdersScroll_ = 0;
    // The running order whose calendar code is unfolded under its card, by
    // its station and number ("" none; one at a time), and the code, made
    // again only when the entry it carries changes. Reveal: the next paint
    // scrolls the unfolded card into view.
    std::string refineryQrOrder_;
    std::string refineryQrOf_;
    std::vector<bool> refineryQr_;
    int refineryQrSize_ = 0;
    bool refineryQrReveal_ = false;
    std::function<void(const RefineryOrder&)> onRefineryOrderDone_;
    void paintRefineryOrders(Gdiplus::Graphics& g, int cw, int ch, float top);
    // ---- Refinery Cockpit: the window's parts (RefineryWindow.cpp) ----
    // a card shown while the pointer is on `over` (no lines: none there)
    struct RefNote { Gdiplus::RectF over; std::vector<std::wstring> lines; };
    std::vector<RefNote> refNotes_;
    Gdiplus::RectF refineryMethodField_;   // the method's dropdown, its list hangs under it
    float refineryOrderHeight(const RefineryOrder& o, long long now) const;
    void paintRefineryOrder(Gdiplus::Graphics& g, int index, const Gdiplus::RectF& card, float qualityX, float qrSide,
                            int qrModule, int qrQuiet);
    void paintRefineryMethod(Gdiplus::Graphics& g, int cw);
    void paintRefineryCargo(Gdiplus::Graphics& g, int ch);
    void paintRefineryAmount(Gdiplus::Graphics& g, int material, float xr, float y, float rowH);
    void paintRefineryStations(Gdiplus::Graphics& g, int cw, int ch);
    void paintRefineryMethodList(Gdiplus::Graphics& lg, Gdiplus::Bitmap& page, int cw, int ch);
    void paintRefineryNote(Gdiplus::Graphics& g, int cw, int ch);
    void drawRefineryBestOres(Gdiplus::Graphics& g, int station, float x, float base, float right);
    void drawWorkloadRun(Gdiplus::Graphics& g, float x, float base, float right, const RefineryWorkload& w, int step);
    void drawQualityBadge(Gdiplus::Graphics& g, int quality, float x, float base);
    void drawOreDot(Gdiplus::Graphics& g, const std::string& material, float cx, float cy, float r);
    Gdiplus::RectF drawRefineryInfo(Gdiplus::Graphics& g, float cx, float cy);
    void drawRefineryShowing(Gdiplus::Graphics& g, int first, int shown, float xr, float base);
    // The finished ones, shown as a badge on the main window's Refinery
    // button; counted again every quarter minute while one is still running
    int refineryDoneCount() const;
    void keepRefineryBadge();
    int refineryDoneShown_ = -1;
    static constexpr UINT_PTR REFINERY_TICK = 1;   // the window's timer: a minute counts down
    // Wider since the right column carries a yield, a bill and a wait
    static constexpr int REFINERY_WIDTH = 760;
    static constexpr int REFINERY_HEIGHT = 800;

    // Grind planner window
    HWND grind_ = nullptr;
    bool grindVisible_ = false;
    int grindSystem_ = 0;      // 0 where the log says I am, 1 Stanton, 2 Pyro, 3 Nyx, 4 everywhere
    int grindScroll_ = 0;      // first set shown
    int grindOpen_ = -1;       // the set unfolded, -1 none
    bool grindBringOpen_ = false;   // a set just opened: up to the top if it does not fit below
    POINT hoverGrind_ = {-1, -1};
    // 1 system chip, 2 a set, 3 the notice, 4 the finder, 5 a set the same
    // runs pay into, 6 a rank picked, 7 "Open to me", 8 back to the logs,
    // 9 a pill in the rank line, (outfit << 8) | ladder, 10 FROM's "Any"
    // (-1) or an outfit's chip (its place in grindFactionHits_), 11 FROM's
    // second segment: the chips opened (1) or shut (0); from 20 on the
    // Missions window's own (missionsDbClick): 20 a tab, 21 a system chip,
    // 22 "Open to me", 23 the finder, 24 FROM's "Any" (-1) or an outfit's
    // chip, 25 FROM's list opened (1) or shut (0), 26 and 27 the same for
    // TYPE, 28 LEGAL, 29 a mission, 30 its blueprints in the planner; 12 the
    // info mark beside REPEATS (a click does nothing)
    struct GrindHit { Gdiplus::RectF rect; int kind; int value; };
    std::vector<GrindHit> grindHits_;
    // The ranks of one ladder, open under its pill: (outfit << 8) | ladder,
    // -1 shut. Where the pill and the list were last drawn, and where the
    // list's entries begin in grindHits_.
    int grindRankMenu_ = -1;
    Gdiplus::RectF grindRankAnchor_;
    Gdiplus::RectF grindRankList_;
    size_t grindRankHitsFrom_ = 0;
    // The player's ranks, see setRanks
    std::vector<Standing> ranks_;
    bool ranksKnown_ = false;
    int ranksFrom_ = 0;
    RankSetCallback rankSetCallback_;
    // "Open to me": only the sets with a mission the player is offered at
    // their rank with its outfit
    bool grindOpenOnly_ = false;
    // FROM, as in the Blueprints window: the outfits the list is held to,
    // any when empty, more than one at a time. A set one of them feeds
    // stays, with their missions alone: two pools are fed by several
    // outfits, the R97's by six. The chips under the row once asked for,
    // the outfit with the most sets in the list first.
    std::vector<std::string> grindFactions_;
    std::vector<std::string> grindFactionHits_;   // what the outfit chips stand for
    bool grindFactionPick_ = false;
    // Whether a contract (a CRAFT_SOURCES row) counts under FROM: always
    // with nothing picked, or with the list held to a card's set
    bool grindFromHas(int source) const;
    // The player's standing on an outfit's ladder - what the logs say, or
    // the bottom of it with nothing behind it
    Standing standingOn(int faction, int ladder) const;
    // Whether the game offers the player a contract (a CRAFT_SOURCES row) at
    // their rank: 1 it does, -1 not yet (it asks for more), -2 no more (it
    // stops below their rank), 0 not known
    int rungOpen(int source) const;
    // The finder: words of a mission's name, a blueprint's name or an
    // outfit's, typed into the box beside the system chips. The list keeps the
    // sets that hold them all, and a mission they name leads its row.
    TextField grindQuery_{false, 40};
    char32_t missionsHalf_ = 0;   // the first half of a character typed into the window's finders
    // Where the open contract card's own hits begin in craftHits_ - see
    // paintContractCard and the crafting window's click handler
    size_t craftCardHitsFrom_ = 0;
    bool grindTyping_ = false;   // the box has the keys
    // ...and held to one set: the planner opened from a contract card on the
    // pool that contract pays out of. The finder shows the contract's name;
    // a new word typed into it lets go of the set.
    int grindGroup_ = -1;
    // One reward pool, and what it would take to empty it. See grindSets()
    // for where the numbers come from.
    struct GrindSet {
        int group;         // which pool, in poolGroups()
        int best;          // the CRAFT_SOURCES row worth running
        int poolFirst, poolCount;
        int poolSize;      // the true size, entries the files do not name included
        int missing;       // named entries not in the library
        int chance;        // % the contract pays out a blueprint at all
        int respawn;       // minutes after a run until it is offered again
        int missions;      // how many contracts feed the set
        int inSystem;      // ...of them, how many run where the planner is looking
        unsigned systems;  // where it can be ground: 1 Stanton, 2 Pyro, 4 Nyx
        double runs;       // runs to clear what is still missing
        // The missions that feed the set, one row per distinct name, the
        // lowest standing first: an outfit's ladder. `lead` is the one the
        // row is headed by - the one the finder named, else the highest the
        // player is offered, else the lowest.
        std::vector<int> rungs;
        int lead;
        int open = -1;     // rungs the player is offered at their rank, -1 not known
        // The other sets the same missions pay out of - a contract with the
        // game's "Pool 2" feeds two sets with every run. Indices into
        // poolGroups(), each with the missions of this set that feed it.
        struct Also {
            int group;
            std::vector<std::wstring> by;   // the missions, by name
        };
        std::vector<Also> also;
    };
    // The one thing that can make every number in this window wrong: the
    // library is learnt from the game's own log, and a log only goes back so
    // far. Said once, and it has to be clicked away rather than clicked
    // past, because somebody who never reads it grinds for things they own.
    bool grindWarned_ = false;
    Gdiplus::RectF grindWarnHit_ = {0, 0, 0, 0};
    void loadGrindWarned();
    void drawGrindWarning(Gdiplus::Graphics& g, int cw, int ch);

    // `filtered` false: every set still holding something, whatever the
    // finder says - for the count the header measures the finder against.
    // `byOutfit` false: every filter but FROM, for the outfits it offers.
    std::vector<GrindSet> grindSets(bool filtered = true, bool byOutfit = true) const;
public:
    // What a set's row says of its ladder ("Applicant -> Veteran Contractor") and of what is open of it, `open` of
    // its `rungs` missions (-1 not known), `later` where one asks for more rank than the player has
    struct GrindWords {
        std::wstring ranks, available;
        bool locked = false;   // none of them can be taken
    };
    static GrindWords grindWords(int rungs, const std::wstring& low, const std::wstring& high, int open, bool later);
    static std::wstring alsoPaysWords(int sets);
    // Where a list of rows `step` high scrolls to when its row `open` was just opened: that row first where it does
    // not fit, `openHeight` high, under those above it in `room`
    static int scrollShowing(int scroll, int open, float step, float openHeight, float room);
private:
    // The Cockpit look of the planner's list (GrindList.cpp): a row's two lines, the open row's content, the note
    // behind REPEATS' info mark
    void drawGrindRow(Gdiplus::Graphics& g, const GrindSet& set, float left, float right, float top, bool open);
    float drawGrindDetails(Gdiplus::Graphics& g, const GrindSet& set, float left, float right, float top, bool draw);
    void drawRepeatsNote(Gdiplus::Graphics& g, const Gdiplus::RectF& mark, float right);
    unsigned grindMask() const;
    int systemIAmIn() const;   // 1 Stanton, 2 Pyro, 3 Nyx, 0 nothing known
    bool createGrind();
    void placeGrind();
    void paintGrind(HDC hdc);
    void paintGrindList(Gdiplus::Graphics& g, int cw, int ch);
    // The Missions window's head, both tabs: the title, the tabs at the right
    // of its row and the place the log puts the player left of them; `sub`
    // is the tab's own line under the title
    void paintMissionsHead(Gdiplus::Graphics& g, int cw, const std::wstring& sub);
    // ...the Database tab (src/gui/MissionsDatabase.cpp)
    void paintMissionsDb(Gdiplus::Graphics& g, int cw, int ch);
    // The Cockpit look of both lists: after the rows, the panel's cut corner and outline over them
    static void closeListPanel(Gdiplus::Graphics& g, float s, const Gdiplus::RectF& frame);
    bool missionsDbClick(const GrindHit& hit);
    bool missionsDbKey(WPARAM key);
    int missionsTab_ = 0;          // 0 Database, 1 Grind Planner
    // The Database's own filters, apart from the planner's: SYSTEM as
    // grindSystem_ (default everywhere), "Open to me", FROM, TYPE, LEGAL
    // (0 any, 1 Verified, 2 Unverified), the finder, the list's first row
    // and the mission unfolded (an index into MissionBook::all())
    int dbSystem_ = 4;
    bool dbOpenOnly_ = false;
    std::vector<std::string> dbFactions_;
    std::vector<std::string> dbFactionHits_;
    bool dbFactionPick_ = false;
    std::string dbType_;
    std::vector<std::string> dbTypeHits_;
    bool dbTypePick_ = false;
    int dbLegal_ = 0;
    TextField dbQuery_{false, 40};
    bool dbTyping_ = false;
    int dbScroll_ = 0;
    int dbOpen_ = -1;
    bool dbBringOpen_ = false;     // a row just opened: up to the top if its card does not fit below
    void paintGrindRankMenu(Gdiplus::Graphics& g, int cw);
    static LRESULT CALLBACK GrindProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    LRESULT handleGrindMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    // ---- the Plugins window ----
    HWND plugins_ = nullptr;
    HWND btnPlugins_ = nullptr;      // the header's jigsaw piece
    bool pluginsVisible_ = false;
    std::vector<PluginEntry> pluginList_;
    std::string pluginServerNote_;
    PluginViewCallback pluginView_;
    PluginActionCallback pluginAction_;
    std::string pluginShown_;                            // the plugin open; "" the list
    std::map<std::string, Plugins::UiState> pluginUi_;   // each plugin's window, kept while Bedrock runs
    PluginView pluginCurrent_;                           // what it drew last
    // kind: 1 a tab or chip (value: which, 1 up), 2 a card's head, 3 a
    // button, 4 a counter's - or + (value -1, 1), 5 a counter's figure,
    // 6 a search field, 7 back to the list
    struct PluginHit {
        Gdiplus::RectF rect;
        int kind;
        std::string id;
        int value;
    };
    std::vector<PluginHit> pluginHits_;
    float pluginScroll_ = 0;
    POINT hoverPlugins_ = {-1, -1};
    std::string pluginTyping_;           // the search field or counter that has the keys; "" none
    bool pluginTypingNumber_ = false;    // ...a counter
    std::wstring pluginNumber_;          // its figures, as typed
    size_t pluginNumberDigits_ = 6;      // ...at most: a counter 6, a number field 12
    std::string pluginRemoveArmed_;      // Remove asks once more: the plugin it was clicked for
    std::chrono::steady_clock::time_point pluginRemoveAt_{};
    std::string pluginNote_, pluginNoteId_;
    std::chrono::steady_clock::time_point pluginNoteAt_{};
    Gdiplus::RectF pluginNoteHit_{0, 0, 0, 0};
    bool pluginsAsked_ = false;          // the server's list asked for since the start
    static constexpr int PLUGINS_WIDTH = 760;
    static constexpr int PLUGINS_HEIGHT = 860;
    bool createPlugins();
    void placePlugins();
    void paintPlugins(HDC hdc);
    // The list or a plugin, `cw` by `ch`: the window of their own, or the
    // main window's page (`page`), under its header
    void paintPluginView(Gdiplus::Graphics& g, int cw, int ch, bool page);
    // The pieces from `top` down: measured, or drawn with the card ends the
    // measuring found; the height they take
    float paintPluginPieces(Gdiplus::Graphics& g, const std::vector<Plugins::UiItem>& items, int cw, float top,
                            bool draw, std::vector<float>& cardEnds, float stopBelow = 1e9f);
    std::vector<Plugins::UiItem> pluginListPieces();
    // How many plugins put in have an update on the server for this
    // Bedrock (Plugins::updateOffered): the count on the rail's Plugins
    int pluginUpdates() const;
    void refreshPluginView(bool twice);
    // A click, a letter, a key on the list or a plugin, in `host` - the
    // window of their own or the main window. A letter or a key: true
    // where it was theirs.
    void pluginPress(HWND host, float x, float y);
    bool pluginChar(HWND host, wchar_t c);
    bool pluginKey(HWND host, WPARAM key);
    void pluginClicked(const PluginHit& hit, HWND host);
    void endPluginTyping(bool keep);
    bool pluginNoteShowing() const;
    static LRESULT CALLBACK PluginsProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    LRESULT handlePluginsMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    static constexpr int GRIND_WIDTH = 900;
    static constexpr int GRIND_HEIGHT = 780;

    // The Wallet window (WalletWindow.cpp): the Wallet page in a tool window of its own, which the overlay's strip
    // opens. It shows the page's state - tab, day, scroll, the panel open, the goal's picker; what takes a click in it,
    // its rows' moments and its pointer are its own, swapped in while it is drawn or clicked (walletWindowSwap).
    HWND walletWindow_ = nullptr;
    bool walletWindowVisible_ = false;
    POINT hoverWallet_ = {-1, -1};
    std::vector<WalletHit> walletWindowHits_;
    std::vector<long long> walletWindowRowsAt_;
    // The least height the page is laid out at, unscaled - the balance card with the refinery's worth and the goal,
    // the tabs, a day's chart (57 + 167 + 52 + 176 + 12): a shorter window scrolls the page, a taller one its list
    static constexpr int WALLET_PAGE_LEAST = 464;
    static bool registerWalletClass(HINSTANCE instance, const WNDCLASSEXW& like);
    bool createWalletWindow();
    void placeWalletWindow();
    void toggleWalletWindow();
    bool walletWindowUp() const { return walletWindow_ && walletWindowVisible_; }
    void walletWindowRepaint();   // drawn again where it is open: a change of what it shows
    void walletShownAgain();      // ...and the page too where it is up: a change made in the window
    void walletWindowSwap();      // its hits, rows and pointer in the page's place, and back
    void paintWalletWindow(HDC hdc);
    void drawWalletWindowHead(Gdiplus::Graphics& g);
    void walletWindowEsc(HWND hwnd);
    static LRESULT CALLBACK WalletProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    LRESULT handleWalletMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    // Blueprints window
    HWND crafting_ = nullptr;
    bool craftingVisible_ = false;
    int craftMaterial_ = -1;         // index into CRAFT_MATERIALS, -1 = every blueprint
    int craftType_ = -1;             // index into CRAFT_TYPES, -1 = every component
    char craftGrade_ = 0;            // 'A'..'D', 0 = any grade
    int craftSize_ = -1;             // component size, -1 = any
    int craftClass_ = -1;            // index into CRAFT_CLASSES, -1 = any
    // Where a recipe can be earned, and from whom. Both read the contracts
    // that hand it out: 0 any system, else 1 Stanton, 2 Pyro, 3 Nyx; "" any
    // outfit. One contract has to answer BOTH - "in Pyro, from Shubin" is
    // one question, not two - and a recipe no contract drops answers
    // neither, which is what makes these the sharpest filters in the bar.
    int craftSystem_ = 0;
    // More than one outfit at a time: "Shubin or Rayari" is a question
    // somebody actually has, and the alternative - one at a time - makes
    // them run the search twice and hold the two lists in their head.
    // Empty means any of them.
    std::vector<std::string> craftFactions_;
    std::vector<std::string> factionHits_;   // what the faction chips stand for
    // Twenty-one factions will not fit beside a heading, so the FROM row
    // holds two chips and the list of them drops below it when asked for.
    bool craftFactionPick_ = false;
    bool craftByComponent_ = false;  // which list the left column shows
    int craftFilterScroll_ = 0;      // ...its first entry shown under "All"
    Gdiplus::RectF craftFilterList_;  // ...and where it is: the wheel walks it there
    int craftScroll_ = 0;            // first blueprint row shown
    TextField craftSearch_{false, 40};   // typed filter: item, type, material, outfit or contract
    char32_t craftHalf_ = 0;             // ...the first half of a character typed in two
    // kind 0 material filter, 1 blueprint row, 2 quality slider, 3 material
    // in the open blueprint (jumps to the ore finder), 4 back, 5 preset
    struct CraftHit { Gdiplus::RectF rect; int kind; int value; };
    std::vector<CraftHit> craftHits_;
    bool craftMaterialPicked_ = false;  // the user chose; stop following the scan
    int craftOpen_ = -1;             // blueprint shown with its slots, -1 = the list
    static constexpr int CRAFT_MAX_SLOTS = 8;
    int craftQuality_[CRAFT_MAX_SLOTS] = {500, 500, 500, 500, 500, 500, 500, 500};
    int craftDrag_ = -1;             // slider being dragged, -1 = none
    // Where a drag began, and whether it began ON a mark - the 500 stock
    // mark or a tooth of the comb. A click there sets the value outright,
    // and the pointer has to travel before the drag may move it again:
    // otherwise the mouse-move that arrives with every click drags the
    // value straight off the mark that was just clicked.
    float craftDragX_ = 0.0f;
    bool craftDragOnMark_ = false;
    int craftSlider_ = 0;            // slot the arrow keys move
    int craftSourceOpen_ = -1;       // contract row whose briefing is unfolded
    bool craftQualityInfo_ = false;  // the quality's calculation, unfolded under its pill
    bool craftCardApart_ = false;    // the recipe is being drawn under that card, without it
    int craftSourceScroll_ = 0;      // first contract row shown
    std::string craftSourceSystem_;  // "", "Stanton", "Pyro", "Nyx"
    std::vector<std::string> systemHits_;   // what the filter chips stand for
    void paintContractCard(Gdiplus::Graphics& g, int cw, int ch, const struct CraftSource& src);
    void paintQualityInfo(Gdiplus::Graphics& g, int cw, const Gdiplus::RectF& anchor);
    bool craftSnap_ = true;          // sliders step instead of running free
    bool caretOn_ = true;            // the search caret, blinking on a timer
    std::vector<std::string> owned_; // per blueprint: when it was received, "" = not owned
    std::string ownedNote_;          // where the library knowledge comes from
    int craftOwned_ = 0;             // 0 every blueprint, 1 owned only, 2 missing only
    // 0 every blueprint, 1 only the ones a contract hands out. A recipe the
    // player does not own is worth knowing about only when there is a way
    // to earn it; one switch, since "any" is it being off.
    int craftContract_ = 0;
    OwnedToggleCallback ownedToggleCallback_;
    DataRestoredCallback dataRestoredCallback_;
    UiScaleCallback uiScaleCallback_;
    void stepUiScale(int direction);   // one notch bigger or smaller
    // The zoom a screen is given before anyone sets one: more on a tall
    // screen Windows has not been told to scale (Ctrl+0, and the Settings).
    // The screen is the one Bedrock is on, not the main screen: a 1080 px
    // screen beside a 1440 px main one gets 100 %.
    int defaultUiScale() const;
    HMONITOR startScreen() const;   // ...before the window is up: where it was last closed
    void resizeForScale();             // the windows follow the zoom
    bool isOwned(int blueprint) const {
        return blueprint >= 0 && blueprint < (int)owned_.size() && !owned_[blueprint].empty();
    }
    int ownedCount() const {
        int n = 0;
        for (const auto& s : owned_) if (!s.empty()) n++;
        return n;
    }

    // ---- the shopping list ----
    // Several different things you mean to build, and what they come to in
    // material altogether. Kept in craft_list.txt beside the exe and written
    // by NAME, so regenerating the tables cannot turn it into nonsense.
    struct CartLine {
        int blueprint = -1;
        int count = 0;
    };
    static constexpr const char* CART_FILE = "craft_list.txt";
    std::vector<CartLine> cart_;
    // Does anything on the shopping list want this ore? If so, its match
    // blinks red. The scan names an ore the way MiningData spells it, the
    // recipes the way CraftingData does - "Aluminium" against "Aluminum" -
    // so both spellings of a material are tried. Walked rather than cached:
    // the list holds a handful of recipes with eight slots at most, and a
    // repaint asks five times.
    bool wantedByCart(const std::string& mineral) const;
    // The least quality a recipe on the list asks of that material - the
    // bench refuses anything under it; 0 where none of them asks for one
    int cartQuality(const std::string& mineral) const;
public:
    // A part of a rock: how likely each quality band is, and the values the Ore Finder shows of it. Public
    // for the self-test.
    static std::array<double, 8> qualityOdds(const RockPart& part);
    // from `low` to `high` (the same where it comes at one value), mostly at `mostly` - or at that and
    // `mostlyOr`; 0 where none is said. `known` false: the ore has no values, any or only lower ones
    struct PartQuality {
        bool known = false, anyQuality = false;
        int low = 0, high = 0, mostly = 0, mostlyOr = 0;
    };
    // (no system: the old rocks' row - an ore of one row comes at it anywhere)
    static PartQuality rockPartQuality(const RockPart& part, const std::string& system = std::string());
    // The system whose rocks the Ore Finder's rock card gives the quality of: the one it is filtered to, under All
    // systems the one the player is in (Game.log), "" while that is not known
    static std::string oreFinderRockSystem(const std::string& filter, const std::string& playerSystem);
    // What the Ore Finder lists for a place: the ship's ores mined there,
    // then the gems of ROC deposits, then the hand-mined ones, each family
    // best chance first. Public for the self-test.
    static std::vector<OreLocation> minedAt(const std::string& place);
    // The suit a place's surface asks for, where the game's files make it
    // plain: in the place's row "Hot - Pembroke suit", on its card the state
    // in capitals and the rest after it ("HOT SURFACE", " - Pembroke suit").
    // All empty for every other place. Public for the self-test.
    struct SuitWords { std::wstring row, state, rest; };
    static SuitWords suitWordsAt(const std::string& place);
private:
    bool anyWantedResult() const;   // ...for any match on screen, so the blink repaints
    // Whether a part of the rock on view is one the player is after: its
    // ore ticked in "I'm looking for" or asked for by an order taken in the
    // game, at whatever quality; or taken by a recipe on the shopping list,
    // where the part has the quality the recipe asks for
    bool rockPartWanted(const RockPartRead& part) const;
    // The red beat of a thing looked for, behind a figure: a frame that is
    // always there and a wash while the pulse is on, as a wanted match's row
    // has them
    void drawWantedBeat(Gdiplus::Graphics& g, const Gdiplus::RectF& behind, float radius);
    bool blinkFor(const AnalysisResult& result, bool* fromCart = nullptr, bool* fromOrder = nullptr) const;
    // ...or a gathering order taken in the game wants it (see ContractNow).
    // A gem of hand or ground mining is wanted as the deposit that can hold
    // it: the scan names the kind of deposit, the place decides the gem.
    bool wantedByOrder(const std::string& mineral) const;
    std::wstring orderWords() const;   // "16 SCU Torite, 11 SCU Bexalite", of the orders taken; "" with none
    std::vector<ContractNow> contractsNow_;
    std::chrono::steady_clock::time_point contractsDrawn_{};
    // What the log says of a mission of the planner right now: "accepted",
    // "back in ~43 min" while its outfit blocks the one just finished, or ""
    std::wstring contractMoment(const struct CraftSource& src) const;

    // "I'M LOOKING FOR": ores picked by hand, which blink exactly like the
    // ones a recipe on the shopping list wants. The list it drops is
    // searchable because typing a name beats hunting for it in twenty-nine.
    // Kept in looking_for.txt beside the player data, so it survives a
    // restart the way the shopping list does.
    static constexpr const char* LOOKING_FILE = "looking_for.txt";
    static constexpr const char* LOADOUT_FILE = "loadout.txt";
    // Where the window was when it was closed - see saveWindowPlace
    static constexpr const char* WINDOW_FILE = "window.txt";
    void saveWindowPlace() const;
    // Puts it back there if that is still on a screen; returns how to show it
    int restoreWindowPlace();
    // The full window's rectangle kept there (workspace coordinates): false
    // without the file or one of its four sides
    bool keptWindowRect(RECT& normal) const;
    static HMONITOR keptScreen(const RECT& normal);   // ...the screen it is on, if still there
    bool placeRestored_ = false;
    std::vector<std::string> lookingFor_;   // ore names as MiningData spells them
    bool lookingOpen_ = false;              // the panel is down over the window
    std::wstring lookingSearch_;            // what has been typed into it
    Gdiplus::RectF lookingField_;           // the field it hangs from, as last painted
    struct LookHit { Gdiplus::RectF rect; int kind; std::string name; };   // 0 an ore, 1 clear
    std::vector<LookHit> lookHits_;
    void loadLookingFor();
    void saveLookingFor();
    bool lookingForOre(const std::string& mineral) const;
    void toggleLookingFor(const std::string& mineral);
    void setLookingOpen(bool open);
    // Every name a scan can ever hand back - the ores and the three ground
    // families - in alphabetical order. Picking anything else would be
    // picking something that can never light up.
    static std::vector<std::string> detectableOres();
    // ...as the I'M LOOKING FOR panel shows them: in groups, by rarity
    struct LookingGroup {
        std::wstring heading;
        Gdiplus::Color colour;
        std::vector<std::string> names;
    };
    std::vector<LookingGroup> lookingGroups();
    // The ore finder spells the two ground families its own way ("ROC
    // deposits", "Hand minables"); a scan says "ROC Deposit" and "FPS
    // Minable". Watching for one has to use the name the scan will say.
    static std::string watchName(const std::string& shown);
    // The ores looked for as chips in a row at (x, y), `w` wide, and a +;
    // the whole row opens the list
    void drawLookingField(Gdiplus::Graphics& g, float x, float y, float w);
    void drawLookingPanel(Gdiplus::Graphics& g, int cw, int ch);
    bool cartOpen_ = false;          // the list, instead of the recipes
    // The two pickers over the shopping list - the station it is refined
    // at, the method - are dropped lists. 30 while the station list is
    // down, 31 the method list, 0 neither; the field the open list hangs
    // from is remembered for the painter. Hit kinds: 30/31 the fields,
    // 33 a station entry, 34 a method entry.
    int cartPickOpen_ = 0;
    Gdiplus::RectF cartPickAnchor_;
    void paintCartPickList(Gdiplus::Graphics& g, int cw, int ch);
    int cartCountOf(int blueprint) const {
        for (const auto& line : cart_) {
            if (line.blueprint == blueprint) return line.count;
        }
        return 0;
    }
    int cartTotal() const {
        int n = 0;
        for (const auto& line : cart_) n += line.count;
        return n;
    }
    void cartAdd(int blueprint, int delta);
    // A small trolley, drawn rather than typed: the glyph for one is not
    // in the UI font and an emoji font would come out a different size
    // and colour than everything around it.
    void drawTrolley(Gdiplus::Graphics& g, Gdiplus::RectF box, const Gdiplus::Color& ink);
    void loadCart();
    void saveCart();

    int craftGroup_ = -1;            // index into typeGroups(), -1 = every group
    void openBlueprint(int index);   // switches the window to one recipe
    // ...the Blueprints window up, over the game, on that recipe: a note's
    // link and the Shops page's pill
    void showBlueprint(int index);
    void showOreFinderFor(const std::string& material);
    // kind 6 = the material/component switch, 7 = a component filter
    void paintCraftingList(Gdiplus::Graphics& g, int cw, int ch);
    // The list in the Cockpit look (BlueprintsList.cpp): its panels
    void drawCraftMaterialList(Gdiplus::Graphics& g, float top, float bottom);
    void drawCraftCutCorner(Gdiplus::Graphics& g, float x, float y);
    float drawCraftFilters(Gdiplus::Graphics& g, float x, float top, float w, int count);
    Gdiplus::RectF drawCartButton(Gdiplus::Graphics& g, float xr, float mid, float wide, int inCart);
    void drawCraftRecipes(Gdiplus::Graphics& g, float x, float top, float w, int ch, const std::vector<int>& rows);
    void drawCraftRecipeRow(Gdiplus::Graphics& g, int index, float x, float y, float w);
    float drawCartList(Gdiplus::Graphics& g, float x, float top, float w, int ch);
    void drawCartMaterials(Gdiplus::Graphics& g, float x, float top, float w, int ch);
    void drawCartRefinery(Gdiplus::Graphics& g, float x, float mid, float w, int stIndex);
    // ...and one recipe's page (BlueprintsRecipe.cpp)
    Gdiplus::RectF drawCraftName(Gdiplus::Graphics& g, float headRight);
    void drawCraftPresets(Gdiplus::Graphics& g, float x, float mid);
    void drawCraftSlot(Gdiplus::Graphics& g, int s, float x, float y, float w);
    void drawCraftPlaces(Gdiplus::Graphics& g, const struct CraftMaterial& mat, float x, float base, float end, int s);
    void drawCraftDropped(Gdiplus::Graphics& g, float x, float top, float w, int ch);
    void askCraftHint(const Gdiplus::RectF& at, const std::wstring& text);
    void drawCraftHintCard(Gdiplus::Graphics& g, const Gdiplus::RectF& anchor, const std::wstring& text, int cw,
                           int ch);
    std::wstring craftHint_;       // what the part under the pointer says ("" = nothing)
    Gdiplus::RectF craftHintAt_;   // ...and that part
    void paintCraftingDetail(Gdiplus::Graphics& g, int cw, int ch);
    static LRESULT CALLBACK CraftingProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    LRESULT handleCraftingMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    bool createCrafting();
    void placeCrafting();
    void paintCrafting(HDC hdc);
    std::vector<int> craftRows() const;   // the blueprints the filters leave
    void keepOfferedFilters();            // after a new pick on the left: craftFiltersKept
    // ---- the notebook ----
    // Notes are plain .txt files under notes\ - the model is in NoteBook,
    // what lives here is the window around it.
    HWND notes_ = nullptr;
    // ---- pictures kept with a note ------------------------------------
    // A rail down the right of the open note, which folds away. Bedrock takes
    // no picture itself: by the time the player opens the notebook the game is
    // behind them, and the Snipping Tool has already done it.
    bool notesMediaOpen_ = true;
    struct MediaItem {
        std::filesystem::path path;
        std::wstring when;
        std::shared_ptr<Gdiplus::Bitmap> thumb;   // made once, not per paint
    };
    std::vector<MediaItem> media_;
    int mediaFolder_ = -2;           // the note media_ was built for; -2 = none yet
    int mediaNote_ = -2;
    std::wstring mediaNotice_;       // what the last one did, said on the rail
    // Throwing a picture away asks first, the way DELETE on a note does: the
    // cross is small and sits under the pointer while reading, so one stray
    // click must not be enough. -1 = nothing asked, otherwise the index waiting
    // for a second click.
    int mediaConfirm_ = -1;
    void refreshMedia(bool force = false);
    float mediaRailWidth() const;    // 0 when no note is open
    void drawMediaRail(Gdiplus::Graphics& g, float x, float top, float bottom);
    std::filesystem::path nextMediaPath(const char* extension);
    void mediaSays(const std::wstring& text, bool reread);
    bool pasteIntoOpenNote();
    bool addFilesToOpenNote(const std::vector<std::filesystem::path>& files);
    bool pickFilesForOpenNote();
    // A picture, in a window of Bedrock's own rather than handed to whatever
    // Windows opens pictures with.
    HWND shot_ = nullptr;
    bool shotVisible_ = false;
    // The news window: 2.5 first, 2.0 a page on, a tab for each - or 2.6.7's
    // thank-you, on its own - or 3.0's tour, page after page, or Bedrock explained
    HWND news_ = nullptr;
    bool newsVisible_ = false;
    bool newsThanks_ = false;
    bool newsTour_ = false;
    bool newsExplained_ = false;                  // the tour shown is Bedrock explained
    Gdiplus::RectF newsButton_;
    int newsPage_ = 0;                            // 0: 2.5, 1: 2.0
    Gdiplus::RectF newsTabs_[2];
    std::unique_ptr<Gdiplus::Bitmap> newsShot_;   // the 2.5 page's picture, once decoded
    Gdiplus::Bitmap* newsPicture();
    // A picture the exe carries (embeddedResource), decoded once into `kept`;
    // null where the build has none by that name
    static Gdiplus::Bitmap* carriedPicture(const char* name, std::unique_ptr<Gdiplus::Bitmap>& kept);
    // The tour: the page shown, what can be pressed (1 Back, 2 Next or Done,
    // 3 a page's dot, 4 the way to the "what's new" card, 5 Game Telemetry
    // on, 6 Bedrock started with the RSI Launcher), where the pointer is over
    // it; its pictures, once decoded
    int tourPage_ = 0;
    struct TourHit { Gdiplus::RectF rect; int kind; int page; };
    std::vector<TourHit> tourHits_;
    POINT hoverNews_ = {-1, -1};
    int tourHitAt(POINT at) const;               // index into tourHits_, -1 none
    std::unique_ptr<Gdiplus::Bitmap> tourShots_[TOUR_PAGES];
    std::unique_ptr<Gdiplus::Bitmap> explainedShots_[EXPLAINED_PAGES];
    int tourPages() const;                       // of the tour shown
    void paintTour(HDC hdc);
    void drawTour(Gdiplus::Graphics& g, int cw, int ch);
    void turnTour(int page);                     // to that page, within the tour's
    void pressTour(const TourHit& hit);
    // UEX's badge for the Ore Finder, made at the height it is drawn at
    std::unique_ptr<Gdiplus::Bitmap> uexBadge_;
    int uexBadgeHeight_ = 0;
    Gdiplus::Bitmap* uexBadge(int height);
    bool createNews();
    void openNews(bool thanks, bool tour = false, bool explained = false);
    void closeNews();
    void paintNews(HDC hdc);
    // The rock view with an example in it: 0 is 2.0's MOLE twelve metres
    // from the rock, 1 is 3.0's Prospector at the end of its laser's range
    // (ROCK_DEMO_DISTANCE); drawn down to `bottom` where one is given
    void drawRockDemo(Gdiplus::Graphics& g, float x, float y, int width, int example = 0, float bottom = 0.0f);
    static constexpr float ROCK_DEMO_DISTANCE = 26.0f;
    static LRESULT CALLBACK NewsProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    LRESULT handleNewsMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    static constexpr int NEWS_WIDTH = 1080;   // wide enough for the 2.5 page's picture
    static constexpr int NEWS_HEIGHT = 720;

    // The settings window (toggleSettings)
    HWND settings_ = nullptr;
    bool settingsVisible_ = false;
    POINT hoverSettings_ = {-1, -1};
    std::vector<SettingsHit> settingsHits_;   // (SettingsHit: the kinds)
    enum SettingsSlider { SLIDE_HUE, SLIDE_SATURATION, SLIDE_LIGHTNESS, SLIDE_OPACITY, SLIDE_TEXT, SLIDE_SIZE, SLIDE_WINDOW };
    int settingsRole_ = Colours::Legendary;   // the colour on the sliders
    // ...as the sliders have it: a grey has no hue of its own, and the one
    // it had is kept for when it is given colour again
    Colours::Hsl settingsHsl_;
    int settingsDrag_ = -1;                   // the slider being dragged
    Gdiplus::RectF settingsDragTrack_;
    // WINDOW SIZE's slider while it is dragged: the size it is at, taken when
    // it is let go (the Settings are one of the windows it sizes); 0 between drags
    int windowSizeDragged_ = 0;
    bool settingsTyping_ = false;             // the hex field has the keys
    std::string settingsHex_;                 // ...and what has been typed into it
    int settingsVision_ = 0;                  // the preview, as seen with (Colours::Vision)
    int settingsPage_ = PAGE_GENERAL;         // the page in view, down the window's left
    // The General page's box for the RSI Launcher (setLauncherStart)
    bool launcherStartOn_ = false;
    bool launcherStartAvailable_ = false;
    std::string launcherStartNote_;
    LauncherStartCallback onLauncherStart_;
    // ...and its box for a sound on a target ore (setTargetPing)
    bool targetPingOn_ = false;
    TargetPingCallback onTargetPing_;
    // ...and on the Overlay page the box for the marker label (setMarkerLabelTick)
    bool markerLabelTickOn_ = true;
#ifndef _WIN32
    bool markerLabelPortal_ = false;   // the game read through the portal as a window: no label there
#endif
    MarkerLabelCallback onMarkerLabel_;
    // ...with the own sound under it: its name, a refusal, and the file
    // dialog on its way (TargetSound.cpp)
    struct TargetSoundPick;
    std::wstring targetSoundName_;
    int targetSoundFault_ = 0;
    std::shared_ptr<TargetSoundPick> targetSoundPick_;
    TargetSoundCallback onTargetSoundDefault_;
    void pickTargetSound();
    void drawTargetSoundRow(Gdiplus::Graphics& g, const Gdiplus::RectF& row, float chooseRight);
    // Settings > General's HELP card: Bedrock explained, and Open (HIT_EXPLAINED)
    void explainedRow(Gdiplus::Graphics& g, const Gdiplus::RectF& card);
    // ---- w-settings: the Settings in the Cockpit look (SettingsWindow.cpp) ----
    static constexpr int HIT_INFO = 32;       // an info mark: its words show under the pointer, a click does nothing
    std::wstring settingsHint_;               // ...those of the mark under the pointer this paint
    Gdiplus::RectF settingsHintMark_;
    int settingsPageNeeds_ = 0;               // how tall the page's panels make it (leastPageHeight)
    void settingsInfo(const Gdiplus::RectF& mark, const std::wstring& words);
    void drawSettingsHint(Gdiplus::Graphics& g, float pageW, float pageH);
    void settingsSliderHit(const Gdiplus::RectF& track, float mid, int which);
    float drawGeneralPage(Gdiplus::Graphics& g, float x, float top);   // how far down it reaches
    // A channel's line on the Star Citizen page: its state and ink, who can reach it, what is wrong in red
    struct ChannelLine {
        std::wstring state, reach, fault;
        Gdiplus::Color ink;
    };
    ChannelLine channelLine(const GameTelemetry::Channel& c) const;
    void drawGamePage(Gdiplus::Graphics& g, float x, float top);
    void drawPhonePage(Gdiplus::Graphics& g, float x, float y);
    void drawTelemetryPanel(Gdiplus::Graphics& g, float x, float y);
    void drawGameTextsPanel(Gdiplus::Graphics& g, float x, float y);
    float drawColoursPanel(Gdiplus::Graphics& g, float x, float y);    // its bottom
    void drawPickedColour(Gdiplus::Graphics& g, float x, float mid);
    float drawOverlayPanel(Gdiplus::Graphics& g, float x, float y);    // its bottom
    void drawLookAlikeNote(Gdiplus::Graphics& g, float x, float bottom);
    void drawPreviewPanel(Gdiplus::Graphics& g, float pageH);
    // ...its panels, each from x, y down; their bottom
    float drawStartPanel(Gdiplus::Graphics& g, float x, float y);
    float drawSharingPanel(Gdiplus::Graphics& g, float x, float y);
    float drawLanguagePanel(Gdiplus::Graphics& g, float x, float y);
    float drawWindowSizePanel(Gdiplus::Graphics& g, float x, float y);
    // The Star Citizen page's Game Telemetry (setGameTelemetry)
    std::vector<GameTelemetry::Channel> telemetryChannels_;
    int telemetryWanted_ = -1;
    bool telemetryGameRunning_ = false;
    bool telemetryKnown_ = false;             // a look has come in
    std::string telemetryNote_;
    std::string telemetryRefusedChannel_;     // (setGameTelemetryRefused)
    int telemetryRefusedPort_ = 0;
    std::string telemetryTurnedDownChannel_;  // (setGameTelemetryTurnedDown)
    GameTelemetryCallback onGameTelemetry_;
    // ...and its field for a passphrase of the player's own
    // (TelemetryPassphrase.cpp): what is kept, the field while it has the
    // keys - its text moved left as far as keeps the caret in view -, and
    // where it was last drawn
    std::string telemetryPassphrase_;
    TelemetryPassphraseCallback onTelemetryPassphrase_;
    TextField passphraseField_{false, GameTelemetry::PASSPHRASE_MOST};
    bool passphraseTyping_ = false;
    bool passphraseCaretOn_ = true;
    char32_t passphraseHalf_ = 0;             // the first half of a character typed in two (fieldChar)
    float passphraseShift_ = 0.0f;
    Gdiplus::RectF passphraseRect_;
    static constexpr int HIT_PASSPHRASE = 24;
    void drawPassphraseField(Gdiplus::Graphics& g, float x, float y, float w);
    void passphraseClick(HWND hwnd, float px);
    bool passphraseKey(HWND hwnd, WPARAM key);
    void passphraseChar(HWND hwnd, WPARAM typed);
    void passphraseTouched(HWND hwnd);
    void endPassphraseTyping(bool keep);
    bool settingsPulse_ = false;              // the preview's own beat
    // What colours.txt says, and the colours in use from it
    Colours::Settings colours_ = Colours::defaults();
    static constexpr const char* COLOURS_FILE = "colours.txt";
    void loadColours();
    void saveColours() const;
    void applyColours();                      // painted with, and every window drawn again
    void setColour(int role, Colours::Rgb colour);
    void chooseColourSet(int set);
    void settingsRoleChosen(int role);        // ...and the sliders set to it
    void slideSettings(int slider, float x, const Gdiplus::RectF& track);
    void stepSettingsSlider(int slider, int notches);
    void endSettingsTyping(bool apply);
    bool createSettings();
    void placeSettings();
    void paintSettings(HDC hdc);
    void drawSettingsPreview(Gdiplus::Graphics& g, const Gdiplus::RectF& box);
    // The preview as last made, and what it was made from: the pointer
    // moving over the window repaints it, and that need not make it again
    // (released in ~MinerGUI, before GDI+ goes)
    std::unique_ptr<Gdiplus::Bitmap> settingsPreview_;
    std::string settingsPreviewKey_;
    float drawOverlaySample(Gdiplus::Graphics& g, float width);   // its height
    void drawMainSample(Gdiplus::Graphics& g, float x, float y, float width);
    static LRESULT CALLBACK SettingsProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    LRESULT handleSettingsMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    static constexpr int SETTINGS_WIDTH = 1220;
    static constexpr int SETTINGS_HEIGHT = 700;

    // ---- the phone or tablet: Bedrock in its browser (PhoneServer) ----
    // Switched on in the settings - to look at, or to use as well - and
    // kept in phone.txt with the token - the part of the address only a
    // device shown the code knows - and the port it had, so an address
    // saved on the phone keeps working.
    std::unique_ptr<PhoneServer> phone_;
    bool phoneOn_ = false;
    bool phoneControl_ = false;     // ...and taps on it are clicks here
    std::string phoneToken_;
    int phonePort_ = PhoneServer::FIRST_PORT;
    std::string phoneLan_;          // this PC's address in the home network
    std::string phoneLanForShot_;   // ...as a picture of the settings says it
    std::string phoneError_;        // why it is on and not listening
    std::vector<bool> phoneQr_;     // the code for the address, size * size
    int phoneQrSize_ = 0;
    std::string phoneQrOf_;         // ...and the address it is the code for
    int phoneWatching_ = 0;         // devices that asked in the last seconds
    bool phoneCopied_ = false;      // the address went to the clipboard
    // The window was drawn since the phone's pictures were: something in it
    // may have changed. Not when phoneTick drew it itself.
    bool phoneDirty_ = true;
    bool phoneRepainting_ = false;
    std::chrono::steady_clock::time_point phoneDrawnAt_{};
    // ...and per view, overlay and window: whether a device was looking at
    // it, and how wide it was drawn for it
    bool phoneWanted_[PhoneServer::VIEW_COUNT] = {};
    int phonePixels_[PhoneServer::VIEW_COUNT] = {};
    // The full window's size when it was last on screen, unscaled: the
    // phone's picture of it has its shape whether it is up or the overlay is
    SIZE phoneWindowSize_ = {0, 0};
    // A picture as it was drawn for the phone: how much bigger than
    // unscaled (the DPI it was drawn at, over 96), its size unscaled, and
    // the overlay's update chip in its pixels. The last few that went out,
    // by their number, so a tap is taken where it landed on the picture the
    // phone was showing - a phone turned on its side was sent another.
    struct PhoneFrame {
        int frame = 0;
        float k = 0.0f;
        float width = 0.0f, height = 0.0f;
    };
    PhoneFrame phoneDrawn_[PhoneServer::VIEW_COUNT];               // the last drawn of each view
    std::vector<PhoneFrame> phoneSent_[PhoneServer::VIEW_COUNT];   // ...and the last sent
    // The phone's Wallet and plugin views (PhonePages.cpp): those pages as
    // on the PC, each with a tab, a session looked at and a scroll of its
    // own - swapped in for the while one is drawn or tapped (phonePageUp_
    // 1 the Wallet's, 2 a plugin's)
    struct PhonePage {
        int walletTab = 0, walletPick = -1;
        float walletScroll = 0.0f;
        int walletPeriod = 0;
        int walletActivity = -1;
        std::vector<WalletHit> walletHits;
        std::string plugin;          // the plugin it shows; "" none
        float pluginScroll = 0.0f;
        PluginView pluginCurrent;
        std::vector<PluginHit> pluginHits;
        std::string pluginTyping;    // (never: typing is the PC's)
    };
    PhonePage phonePage_;
    int phonePageUp_ = 0;
    void phonePageSwap(int which);   // in, and out again
    bool phonePageView(PhoneServer::View view) const {
        return view == PhoneServer::View::Wallet || view == PhoneServer::View::Plugin;
    }
    void phonePageTap(PhoneServer::View view, float ux, float uy, float scroll);
    std::string phonePlugins() const;   // the status's list of them, for the page's buttons
    // A tap from the phone being taken: WM_LBUTTONDOWN leaves out what
    // only works at the PC. A phone's picture shows none of it; where a card
    // the PC has up holds some, a tap there does nothing.
    bool phoneTapping_ = false;
    bool phoneTaps();                          // true where there were any
    void phoneTap(const PhoneServer::Tap& tap);
    bool phoneShowsButton(HWND button, bool overlay) const;
    void phoneLayOutWindow(int& cw, int& ch);
    static constexpr const char* PHONE_FILE = "phone.txt";
    void loadPhone();
    void savePhone() const;
    // 0 off, 1 to look at, 2 to use as well
    void setPhoneMode(int mode);
    void newPhoneToken();
    bool startPhone(bool loopbackOnly = false);
    std::string phoneAddress() const;   // http://...:port/token/, "" without one
    void phoneTick();
    PhoneServer::Picture phonePicture(PhoneServer::View view, int devicePixels);
    void drawPhoneButtons(Gdiplus::Graphics& g, bool overlay, int cw, int ch);
    // the most a picture of the window is drawn at: 2.5 million pixels
    static constexpr float PHONE_MOST_PIXELS = 2.5e6f;
    int shotIndex_ = -1;                          // into media_
    std::shared_ptr<Gdiplus::Bitmap> shotImage_;  // the one being looked at, full size
    bool createShot();
    void loadShot();
    void showShot(int index);
    void stepShot(int by);
    void paintShot(HDC hdc);
    static LRESULT CALLBACK ShotProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    LRESULT handleShotMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    static constexpr int SHOT_WIDTH = 1100;
    static constexpr int SHOT_HEIGHT = 760;

    static constexpr int NOTES_MEDIA_WIDTH = 206;   // open
    static constexpr int NOTES_MEDIA_SHUT = 26;     // ...and folded away

    HWND notesEdit_ = nullptr;       // the note being written
    HWND notesName_ = nullptr;       // the box that names and renames
    HFONT notesFont_ = nullptr;      // fixed pitch: notes are full of numbers
    bool notesVisible_ = false;
    NoteBook book_;
    int noteFolder_ = -1;            // folder shown, -1 = none picked
    int noteIndex_ = -1;             // note open in it, -1 = none
    bool noteDirty_ = false;         // typed since the last write
    // A rich edit control reports the text being LOADED as a change, and
    // a note that counts as edited the moment it is opened gets rewritten
    // and jumps to the top of the list for having been read.
    bool loadingNote_ = false;
    // Likewise while the links are being styled: the control reports a
    // format change as a change, which would mark every saved note unsaved
    // again and keep it saving and restyling every second and a half
    bool styling_ = false;
    int nameMode_ = 0;               // 0 none, 1 new folder, 2 new note, 3/4 rename
    // Where the mouse last was, per window, in that window's own client
    // coordinates. -1 means it is not over the window at all.
    POINT hoverMain_ = {-1, -1};
    FrostCache frostMain_, frostCraft_, frostGrind_, frostRef_;
    // While a list drops over a window: the page under it, blurred, as paint
    // for the list's pane of glass (see onPaint). Null otherwise.
    const Gdiplus::Brush* frost_ = nullptr;
    POINT hoverPlan_ = {-1, -1};
    POINT hoverRef_ = {-1, -1};
    POINT hoverCraft_ = {-1, -1};
    // True when the point falls in the row, and worth a lift
    static bool isHot(const POINT& at, const Gdiplus::RectF& row) {
        return at.x >= 0 && row.Contains((float)at.x, (float)at.y);
    }
    // Follows the mouse and asks for a repaint only when it has moved
    // far enough to be a different row - a repaint per pixel would be
    // a lot of painting for a highlight.
    bool trackHover(HWND hwnd, POINT& slot, LPARAM lParam);
    void clearHover(HWND hwnd, POINT& slot);

    std::vector<CraftHit> noteHits_;
    // DELETE asks once: the first click arms it, the second within a few
    // seconds does it, anything else disarms it. 1 = a note, 2 = a folder.
    int confirmDelete_ = 0;
    // Dragging a note from one folder into another. The press remembers
    // what was under it; only a few pixels of travel turn that into a
    // drag, so an ordinary click still just opens the note.
    int dragFolder_ = -1, dragNote_ = -1;
    bool dragging_ = false;
    POINT dragFrom_ = {0, 0};
    POINT dragAt_ = {0, 0};          // where the pointer is, so the name can follow it
    int dropFolder_ = -1;            // the folder under the cursor, -1 = none
    bool trashOpen_ = false;             // the list of thrown-away things is unfolded
    std::vector<NoteBook::Trashed> trashList_;   // what it showed, for the RESTORE clicks
    // The autocorrect-style list under the caret
    HWND notesSuggest_ = nullptr;
    std::vector<NoteLink> suggestions_;
    // The update strip along the foot: drawn only when it has something
    // to say, and it is the only thing in the app that a click can make
    // reach the network.
    int updateState_ = 0;
    int updatePercent_ = 0;
    std::string updateVersion_, updateNote_;
    Gdiplus::RectF updateHit_ = {0, 0, 0, 0};
    UpdateActionCallback updateAction_;
    bool updateAsked_ = false;       // somebody clicked; failures may be said out loud
    // Is there anything to show? 3 waiting, 4 fetching, 5 ready to go in,
    // and 6 only when the player asked for it themselves. Idle, looking
    // and up-to-date are not news, and a button that cannot do anything
    // is furniture.
    bool updateWorthShowing() const {
        return updateState_ == 3 || updateState_ == 4 || updateState_ == 5 ||
               (updateState_ == 6 && updateAsked_);
    }
    int suggestChoice_ = 0;
    int suggestTop_ = 0;                     // first row drawn, when not all fit
    static constexpr int SUGGEST_ROW = 22;
    static constexpr int SUGGEST_ROWS = 8;   // shown at once; 24 may be found
    void updateSuggestions(bool forShot = false);
    void hideSuggestions();
    // Moves the choice and drags the drawn window along with it
    void moveSuggestion(int delta, bool wrap);
    // One colour per kind, so a link in the text and its chip below can
    // never drift apart: an ore in its own mineral colour, a recipe in
    // the accent, a place plain
    Gdiplus::Color linkColour(const NoteLink& link);
    // Hides the brackets and marks the name inside them as a link
    void styleNoteLinks();
    // False once we find that hidden text does not come back out of the
    // control - then the brackets stay visible rather than being lost
    bool hideBrackets_ = true;
    void openLinkRange(long from, long to);
    void acceptSuggestion();
    bool suggesting() const { return !suggestions_.empty(); }
    static LRESULT CALLBACK SuggestProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    LRESULT handleSuggestMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    void openLink(const NoteLink& link);
    void openLinkAt(int character);     // ...the one around this character
    std::wstring noteText() const;      // what is in the editor, in its own character space
    static const std::map<std::wstring, NoteLink>& linkTable();

    static constexpr int NOTES_WIDTH = 980;
    static constexpr int NOTES_HEIGHT = 720;
    static constexpr int NOTES_TREE_WIDTH = 300;
    bool createNotes();
    void placeNotes();
    void layoutNotes();
    void paintNotes(HDC hdc);
    void drawNotes(Gdiplus::Graphics& g, int cw, int ch);
    void openNote(int folder, int note);
    void saveNote();
    // Notes out to a file of your choosing and back in again, so nobody has
    // to go digging in %LOCALAPPDATA% to send a route to a friend. -1, -1
    // is the whole book; a folder and a note is that one note.
    void exportNotes(int folder, int note);
    void importNotes();
    // The import itself, once the file is known: what the button does after
    // the dialog, and what the screenshot run does without one. True when
    // something landed.
    bool importNotesFrom(const std::filesystem::path& file);
    std::wstring noteNotice_;        // the line at the foot of the notes window
    bool noteNoticeBad_ = false;     // ...red rather than green
    // Typing on an open notebook with nothing open starts a note rather
    // than going nowhere. Returns false when there was nowhere to put it.
    bool startTypedNote();
    void startNaming(int mode, const std::wstring& initial);
    void commitNaming();
    // ---- Cockpit: the notes window ----
public:
    // A translated line's words without the separators at its ends ("  ·  unsaved" -> "unsaved")
    static std::wstring noteBare(const std::wstring& words);
    static std::vector<std::wstring> noteParts(const std::wstring& line);   // ...what stands between its dots
    // --screenshot only: the info card under its mark; the first folder picked, its delete armed; the left column
    // moved by `by`
    void noteInfoForShot(bool on);
    void pickNoteFolderForShot();
    void scrollNotesForShot(float by);
    // How the last import left the foot: result, note and reason, apart (self-test)
    std::wstring noteSaidForCheck() const { return noteNoticeHead_ + L"|" + noteNoticeName_ + L"|" + noteNotice_; }
    struct NotePanel { float top = 0, height = 0; };
    // The left column's panels, one a folder, by the rows each shows (0: shut or empty)
    static std::vector<NotePanel> noteTreeLayout(const std::vector<int>& rows, float s);
    static float noteScrolled(float scroll, float content, float view);   // kept inside what there is
    // ...moved as little as it takes for `height` from `top` to be seen
    static float noteRevealed(float scroll, float top, float height, float view);

private:
    void drawNoteFoot(Gdiplus::Graphics& g, int cw, int ch);
    void drawNoteResult(Gdiplus::Graphics& g, int cw, int ch);
    void clearNoteNotice() {
        noteNotice_.clear();
        noteNoticeHead_.clear();
        noteNoticeName_.clear();
    }
    std::wstring noteNoticeHead_;   // the result in a fixed word ("Nothing was imported"), "" none
    std::wstring noteNoticeName_;   // ...the note it was about; noteNotice_ then says why
    void drawNoteMediaInfo(Gdiplus::Graphics& g, const Gdiplus::RectF& mark, float left, float width);
    void drawNoteTree(Gdiplus::Graphics& g, float top, float bottom);
    void drawNoteFolder(Gdiplus::Graphics& g, int folder, float y, float h);
    void drawNoteTrash(Gdiplus::Graphics& g, float y, float h, const Gdiplus::RectF& view);
    Gdiplus::RectF drawNoteDanger(Gdiplus::Graphics& g, float xr, float mid, const std::wstring& word);
    void noteHit(const Gdiplus::RectF& r, int kind, int value);
    int noteHitAt(const POINT& at) const;
    void trackNoteHover(HWND hwnd, LPARAM lParam);
    bool scrollNotesTree(const MSG& msg);
    float noteScroll_ = 0;
    bool noteReveal_ = false;      // the picked folder or note is to be brought into view
    Gdiplus::RectF noteColumn_;    // what of the left column scrolls
    POINT hoverNotes_ = {-1, -1};
    Gdiplus::RectF noteInfo_;      // the info mark of an empty media rail, where it was last drawn
    static LRESULT CALLBACK NotesProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    LRESULT handleNotesMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    static std::string fromW(const std::wstring& s);

    static constexpr int CRAFTING_WIDTH = 880;
    static constexpr int CRAFTING_HEIGHT = 1000;

    // ---- Tool windows on any screen (src/gui/ToolWindows.cpp) ----
    // Blueprints, Ore Finder, Refinery, Missions, Settings and the news open
    // no taller than the work area of their screen and take a new height by
    // an edge, never a new width. A window shorter than the page it draws
    // scrolls the page under a bar on its right edge (PageScroll.h).
    struct ToolPage {
        HWND hwnd = nullptr;
        int designW = 0, designH = 0;   // the client the page is drawn for, unscaled
        int chosenH = 0;                // outer height the player dragged it to; 0 = the whole page
        int sizingFrom = 0;             // outer height when a drag of an edge began
        int top = 0;                    // the page row at the window's top edge
        bool barHot = false;            // the pointer on the bar
        int grabbedAt = -1;             // the thumb held: where in it, from its top; -1 = not held
    };
    std::vector<ToolPage> toolPages_;
    struct PageView {
        HWND hwnd = nullptr;
        int width = 0;   // the client's width
        int viewH = 0;   // the client's height
        int pageH = 0;   // the height the page is laid out at, never less than viewH
        int top = 0;     // the page row at the window's top edge
    };
    struct PageBar {
        int trackTop = 0, trackH = 0;   // window pixels
        int thumbY = 0, thumbH = 0;     // from the track's top
    };
    using MessageHandler = LRESULT (MinerGUI::*)(HWND, UINT, WPARAM, LPARAM);
    static constexpr DWORD TOOL_STYLE = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME;
    void addToolPage(HWND hwnd, int designW, int designH);
    ToolPage* toolPageOf(HWND hwnd);
    RECT workAreaOf(HWND hwnd) const;
    SIZE outerSize(DWORD style, int clientW, int clientH) const;
    // The outer size a window of this style opens at: the page of designW x
    // designH (unscaled), or the height the player chose, within `work`
    SIZE toolWindowSize(DWORD style, int designW, int designH, int chosenH, const RECT& work) const;
    int unseenFrameBelow() const;   // the frame's transparent rows under a window
    SIZE fittedToolSize(HWND hwnd, const RECT& work);
    void refitToolPages();   // after a zoom step
    // The least height a window's page is laid out at: below it, the page scrolls
    int leastPageHeight(HWND hwnd);
    PageView pageView(HWND hwnd);
    PageBar pageBar(const PageView& view) const;
    // The painted page onto the window: the part in view, the bar over it
    void showPage(HDC hdc, HDC memDC, const PageView& view);
    // The wheel for the page: false when the page did not move - it fits the
    // window, or is at its end that way - and a list of the window may have it
    bool scrollPage(HWND hwnd, int wheelDelta);
    void pointAgain(HWND hwnd);
    void invalidatePageRect(HWND hwnd, RECT rect);
    bool onPageBar(HWND hwnd, POINT at);
    void pressPageBar(HWND hwnd, ToolPage& page, int y);
    void dragPageBar(HWND hwnd, ToolPage& page, int y);
    // Every tool window's procedure starts here: the size limits, the bar,
    // and the pointer's window coordinates made page coordinates for `handler`
    LRESULT toolMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, MessageHandler handler);

    // Capture region controls
    // The aim box is always the automatic one, so it is shown, not typed
    int regionX_ = 0, regionY_ = 0, regionW_ = 0, regionH_ = 0;

    // Logical layout constants (in DIPs, scaled by the current DPI at runtime)
    static constexpr int WINDOW_WIDTH = 480;    // initial client width
    static constexpr int WINDOW_HEIGHT = 888;   // initial client height
    static constexpr int MARGIN = 16;
    // The rows down the window, top to bottom, with the air between them
    // spelled out. Nothing here may end where the next thing begins: the
    // notice stands where the context card does and pushes it down by
    // extraTop().
    static constexpr int LY_CONTEXT = 57;       // the context card: place, ship, ores
    static constexpr int LY_COMMUNITY = 169;    // the Community page under its Discord card and tabs
    static constexpr int CONTEXT_H = 120;       // ...-> 177
    static constexpr int LY_CONTROLS = 187;     // where the action row was, 28 tall -> 215 (scanShift)
    // The aim box has no card: it is worked out from the game window, and a
    // box nobody can move needs no display.
    static constexpr int LY_SIGCARD = 225;      // big signature readout card, 76 tall -> 301
    static constexpr int LY_RESULTS = 311;      // matches list
};

} // namespace SCMiner
