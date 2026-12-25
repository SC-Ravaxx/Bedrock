// The one Application: the scan loop, the window's callbacks and every service beside them - UEX, the community,
// the refinery, the wallet, the plugins and more. Its members are grouped by service; each service's code is a file of
// its own in src/app/.
#pragma once

#include <set>
#include <string>
#include <atomic>
#include <thread>
#include <chrono>
#include <functional>
#include "ScreenCapture.h"
#include "OCREngine.h"
#include "MiningAdvice.h"
#include "ScanPanel.h"
#include "PanelFive.h"
#include "FiveAsMined.h"
#include "PanelKeep.h"
#include "PanelLabels.h"
#include <deque>
#include <map>
#include "SignatureAnalyzer.h"
#include "MinerGUI.h"
#include "BlueprintLibrary.h"
#include "GameTexts.h"
#include "GameTelemetry.h"
#include "TelemetryFeed.h"
#include "Wallet.h"
#include "WalletLog.h"
#include <future>
#include "AppJob.h"
#include "GameState.h"
#include "Updater.h"
#include "GlyphReader.h"
#include "HudEvidence.h"
#include "TextLineReader.h"
#include "LoadoutReader.h"
#include "RockContents.h"
#include "RockScans.h"
#include "ScanPace.h"
#include "Feedback.h"
#include "Crews.h"
#include "TargetPing.h"
#include "LabelSetting.h"
#include "MarkerLabel.h"
#include "GameHandle.h"
#include "RefineryOrders.h"
#include "FabricatorWatch.h"
#include "FrameRecorder.h"
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
#include "CursorLog.h"
#include "SessionRecorder.h"
#endif
#include "UexPrices.h"
#include "UexVehicles.h"
#include "TelemetrySeat.h"
#include "UexReports.h"
#include "WhereToBuy.h"
#include "Datarunner.h"
#include "RefineryShare.h"
#include "UexMarket.h"
#include "PluginHost.h"
#include "LangFeed.h"
#include <memory>

namespace SCMiner {

class MarkerLabelWindow;   // MarkerLabelWindow.h (Windows), MarkerLabelX11.h (Linux)

class Application {
public:
    Application();
    ~Application();

    bool initialize();
    // The aim box for a game drawn in this viewport, in the proportions of
    // the setup it was measured on (see the definition). margin gets the
    // search margin that goes with it.
    static CaptureRegion defaultAimBox(const cv::Rect& viewport, int* margin = nullptr);
    // Re-derives the box when it is automatic and the viewport changed;
    // true when it did change
    bool refreshAutoAim(bool announce);

    // "Bedrock.exe --snapshot": the files Ctrl+Alt+S writes, from the
    // console and without the window - debug/snapshot_*.png|txt and
    // debug/session.txt with the capture path filled in
    void snapshotFromConsole();

    // Runs the console main loop
    void run();

    void runWithGUI(HINSTANCE hInstance);

    void stop();

    // Manual scan (for hotkey triggers)
    void triggerScan();

    void toggleLiveMode();

    // Auto-tracking of the signature label (for head tracking / Tobii)
    void setAutoTrack(bool enabled);

    // The live scan's own rules, which the label replay (src/dev/LabelReplay.cpp) measures rather than copies: the
    // order the locator's labels are read in...
    static void orderByPlausibility(std::vector<cv::Rect>& labels, cv::Point aim, std::optional<cv::Point> last);
    // ...and whether a value read can be a signature at all
    static bool inSignatureRange(int value);

private:
    // The close's time limit for what is on its way to the network: Bedrock's service, UEX and the plugin list get as
    // long as the crew's removal (Crews::CLOSE_MS), and a request with no answer by then is left behind rather than
    // waited for by a Bedrock whose window is gone. Waited for to their end, as before: the update's download
    // (updater_) - and a feedback message the player sent, so that one sent just before the close still arrives.
    void leaveRequestsAtClose();
    static constexpr int CLOSE_REQUESTS_MS = Crews::CLOSE_MS;
public:
    // ...its two lists, for any `jobs` with the Application's job members by name (leaveRequestsAtClose hands it the
    // Application, the self-test its stand-ins): the feedback message is waited for to its end, which its own request
    // timeouts bound (Https.h) as they bound the update's download; every other request until `deadline`, and left
    // behind after it. How many were left behind.
    template <class Jobs>
    static int closeRequests(Jobs& jobs, std::chrono::steady_clock::time_point deadline) {
        jobs.feedbackJob_.finish();
        return leaveJobsBehindAfter(deadline, jobs.pluginJob_, jobs.langFeedJob_, jobs.crewListJob_,
                                    jobs.crewJob_, jobs.linkJob_, jobs.linkAskJob_, jobs.rockShareJob_, jobs.shareJob_, jobs.stationsJob_,
                                    jobs.uexJob_, jobs.uexShopsJob_, jobs.goalShipsJob_, jobs.shopListsJob_, jobs.uexSendJob_,
                                    jobs.uexDirectoryJob_, jobs.uexMarketJob_, jobs.uexThreadsJob_,
                                    jobs.uexVersionsJob_);
    }
private:
    ScreenCapture screenCapture_;
    OCREngine ocrEngine_;
    bool ocrAvailable_ = false;   // tessdata found at start
    GlyphReader glyphReader_;
    // The second reader: a neural recogniser run on the row the glyph reader
    // cut - a second opinion on its value, and a reader of its own where the
    // glyph reader gives up. See TextLineReader.
    TextLineReader textLines_;
    // ...and the one the 5.0 panel and its composition list are read with:
    // the same net, its weights fine-tuned on 5.0's HUD lettering
    // (TextLineReader::Model::Five). The signatures, the loadout, every
    // terminal and the ore's name a 5.0 look left unread keep textLines_. Its
    // lines run one at a time under its own lock: the panel's on the window's
    // thread, the list's in contentsJob_.
    TextLineReader fiveLines_;
    // The 5.0 reader, or the shipped one where it did not load, or none
    TextLineReader* fiveReader();
    // The value both readers last agreed on, and where: the scans after that
    // one do not ask again while the same value stands in the same place -
    // holding a rock in the sights would otherwise pay for the second reader
    // on every scan to hear the same answer
    int agreedValue_ = 0;
    cv::Rect agreedRect_;
    // Rows the second reader has already looked at and found no
    // signature in: where each sat on the screen and when it was
    // tried. While it is resting these are left alone - the same
    // pixels give the same answer - and a row that is NOT among them
    // is read at once, resting or not. See the idle pace in the scan.
    struct LineLooked {
        cv::Rect where;
        std::chrono::steady_clock::time_point when;
    };
    std::vector<LineLooked> lineLooked_;
    bool lineLookedAt(const cv::Rect& where);
    void rememberLineLook(const cv::Rect& where);
    // Rolling record of what the scan looked at, so a missed reading can be
    // replayed later instead of reconstructed from a screenshot taken too late
    FrameRecorder recorder_;
    // Recording is OFF unless region_config.txt says record=1: a hand-out
    // must neither film anyone's screen nor need ffmpeg. With it off there is
    // no ring, no Ctrl+Alt+K, and no debug pictures either.
    bool recordScans_ = false;
    // How many Ctrl+Alt+K copies of the recording ring may pile up, and how
    // many GB they may take together - region_config.txt: keeps=, keepgb=.
    // The hand-out defaults are small; a machine that collects footage on
    // purpose sets them higher.
    int maxKeeps_ = 3;
    int maxKeepGb_ = 2;
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
    // Ctrl+Alt+R (dev builds): a session recording of every picture the scan
    // takes, with what was read on each (SessionRecorder). region_config.txt:
    // recorddir= the folder the sessions go in (debug/recording/sessions when
    // not set), recordfps= full pictures a second at least between the looks
    // (2; 0 the looks alone)
    SessionRecorder session_;
    std::string recordDir_;
    int recordFps_ = 2;
    bool sessionToggle_ = false;     // the key came; acted on between two scans
    std::chrono::steady_clock::time_point lastFullPicture_{};   // the last look or fill recorded
    int recLabelSeconds_ = -1;       // the time beside REC in the window
    SessionRecorder::Reading lookRead_;      // what the look being made read
    SessionRecorder::Picture aimPicture_;    // the scan's search crop, until the scan has read it
    std::string sessionRoot() const;
    void toggleSessionRecording();
    void stopSessionRecording(const std::string& why, bool beep);
    // Between two scans: the key, the drive, REC's time, the steady minimum
    void tendSessionRecording();
    void noteLookPanel(const ScanPanel& panel);
    void recordLook(SessionRecorder::Picture&& picture, double captureMs);
    void recordAim();
    // What every picture carries: the signature on view, the game, ship, place
    void fillSessionReading(SessionRecorder::Reading& reading) const;
    // The pointer's log while the game runs (CursorLog.h), what the overlay strip's clicks are decided on:
    // started with the window, told each round what the overlay is and where the player sits
    CursorLog::Logger cursorLog_;
    void tendCursorLog();
#endif
    // region_config.txt: live=0 starts idle. A fresh install scans right
    // away - the one thing the app is for, and one button less to miss
    bool startLive_ = true;
    bool inScan_ = false;          // a scan is running; messages pumped inside it must not start another
    SignatureAnalyzer analyzer_;
    std::unique_ptr<MinerGUI> gui_;
    // What the player owns, off the game's log - see BlueprintLibrary
    BlueprintLibrary library_;

    // ---- language files from the server (LangFeed.h; LangFeedService.cpp) ----
    std::string langFeedUrl_;                       // where the index is; "" nowhere
    AppJob<LangFeed::Outcome> langFeedJob_;         // a look at it, off the window's thread
    LangFeed::Schedule langSchedule_;               // the list kept, when to ask, the language picked
    std::string langAtStart_, langDateAtStart_;     // the language Bedrock started in and its file's date
    void setUpLangFeed();
    void serviceLangFeed();
    void rememberLanguage(const std::string& code);   // the next start's choice, written down
public:
    // Settings' language list (static: the self-test runs them without an Application). A click: a
    // language there is a file of is `choose`n at once, one only the server has is picked first...
    using LanguageChoice = std::function<void(const std::string& code)>;
    static void languagePicked(MinerGUI& gui, LangFeed::Schedule& schedule, const std::string& code,
                               const LanguageChoice& choose);
    // ...and an answer of the server told to Settings, a picked language `choose`n once its file is taken
    static void languageAnswered(MinerGUI& gui, LangFeed::Schedule& schedule, const LangFeed::Outcome& out,
                                 const LanguageChoice& choose);
private:

    // ---- plugins (PluginHost.h) ----
    std::unique_ptr<Plugins::Host> plugins_;
    std::vector<Plugins::Offer> pluginOffers_;     // what the server's list has
    std::string pluginListNote_;                    // what the window says of that list; "" all well
    std::string pluginNote_;                        // ...of the last install or removal; "" all well
    std::string pluginIndexUrl_;                    // where the list is; "" nowhere
    struct PluginFetch {
        std::string id;      // the plugin fetched; "" the list
        bool ok = false;
        std::string body, why;
    };
    AppJob<PluginFetch> pluginJob_;                 // the list or a plugin, off the window's thread
    std::string pluginBusy_;                        // the plugin being fetched; "" none
    std::string pluginInstallNext_;                 // an Install clicked while a fetch was on its way; "" none
    // The list asked for behind the window, with the update check, while a
    // plugin is put in: when next (never after one failed - the player's to
    // retry), and whether the one on its way was asked for so
    std::chrono::steady_clock::time_point pluginListDue_{};
    bool pluginListQuiet_ = false;
    unsigned long long pluginPushedLook_ = ~0ull;   // what the list showed last, in one figure
    std::chrono::steady_clock::time_point pluginPushedAt_{}, pluginDrawnAt_{};
    void setUpPlugins();
    void servicePlugins();
    void pushPlugins();
    void pluginAction(const std::string& id, const std::string& action);
    void fetchForPlugins(const std::string& id, const std::string& url);
    MinerGUI::PluginView pluginView(const std::string& id, Plugins::UiState& state);
    // Where the player is and what they fly, off the same Game.log - see
    // GameState. The log sets the system; a click by hand holds until the
    // log names another one.
    GameState gameState_;
    std::string logSystem_;      // the system the log last set
    std::string logShipLabel_;   // what was last announced, so changes are announced once
    std::string placeLine_;      // "Pyro - Monox", as shown; "" when unknown
    std::string placeOre_;       // the ore tables' location behind it, "" when none
    // A place the player set by hand; "" while the game log has it. It
    // outlives the session, because a player who had to set it once will be
    // in the same place when they come back, and because forgetting it
    // silently would put them back on a stale place without saying so. The
    // log takes it back the moment it proves the ship elsewhere - see
    // applyGameState - which is why the time it was set is kept with it, in
    // the log's own UTC spelling ("2026-09-27T09:27:53"): only a line the
    // game wrote AFTER the setting can overrule it.
    std::string placeOverride_;
    std::string placeOverrideStamp_;

    // Looking for the game's SCAN RESULTS panel, which is what puts the
    // window into its rock view. It is anchored to the rock in 3D, so the
    // whole viewport has to be searched rather than the small area the
    // signature reader watches - and that is dear enough at 5120x1440 to be
    // on a clock of its own rather than on every scan.
    void lookForRock();
    bool shipCanMine() const;   // panelsWanted: anywhere but in the seat of a ship that cannot mine
    // One line per look at a scan panel into debug\rock_readings.csv - what
    // was read, and what the median made of it. steady is null for a look that
    // did not name enough figures to count. rangeMetres is what the LASER
    // RANGE gauge read on the same look, 0 for nothing.
    void logRockReading(const ScanPanel& panel, const RockStats* steady, int rangeMetres,
                        const std::string& notTaken = std::string());
    void noteRockScan(const RockStats& look, int rows, float labelScale);
    // The rocks done (Recorder::done) to rock_scans.csv and the share queue:
    // those whose wait is over, or with `all` every rock off view
    void keepRockScans(bool all = false);
    // Once a second: the rocks whose wait is over; the game put away, the
    // rock on view waits too; the game closed, every rock is done and goes
    // to the service at once
    void tendRockScans();
    std::chrono::steady_clock::time_point rockScansTended_{};
    bool rockGameUp_ = false;   // the game's window seen since the game last closed (tendRockScans)
    void setRockShare(bool on);
    void serviceRockShare();
    // A message from the Feedback page (Feedback.h): when Send is clicked the
    // message, and with the page's tick the debug folder zipped after it
    // (DebugZip.h), all on one job off the UI thread - no second try,
    // nothing kept. The page is told how far the zip's upload is, what came
    // of it all, and what goes along with a message whenever that changes:
    // the game's version as the rock scans send it, and whether the
    // installation number.
    void sendFeedback(const std::string& text, const std::string& name, bool debugFolder);
    void serviceFeedback();
    int feedbackGame();
    bool liveChannel() const;   // the log known, and LIVE's
    // ...how far the zip's upload is: its bytes out and its size, 0 until it
    // starts - the job's to write; serviceFeedback reads them for the page
    struct FeedbackUpload {
        std::atomic<std::int64_t> sent{0}, total{0};
    };
    std::shared_ptr<FeedbackUpload> feedbackUpload_;
    AppJob<Feedback::Result> feedbackJob_;        // one going: what came of it
    int feedbackGameTold_ = -1;                   // what the page was last told
    bool feedbackInstallTold_ = false;
    // The player's in-game handle off the same Game.log (GameHandle), for a
    // crew of their own on the Community page: the log's last login, read
    // from its start a step every two seconds, handed to the window
    void followHandle(std::chrono::steady_clock::time_point now);
    GameHandle gameHandle_;
    std::chrono::steady_clock::time_point handlePolled_{};
    // The Community page's crews (Crews.h) and Bedrock's service, in
    // CommunityService.cpp: the list when the page asks, the player's own
    // crew posted, kept alive every five minutes while it is listed,
    // extended and removed - at the close too, three seconds at most - and
    // someone else's reported. Each request off the UI thread, one about a
    // crew at a time, the rest queued; serviceCommunity hands what came of
    // them to the window.
    struct CrewReply {
        int status = 0;     // 0 where no answer came
        std::string body;
    };
    struct CrewRequest {
        std::string what;   // "post", "alive", "remove", "report"
        std::string id;     // the crew's, but for a post
        std::string body;   // a post's
        Crews::Crew crew;   // ...and what it lists, but for the id and the end the answer gives
    };
    void askCrews();
    Crews::Crew crewAlong() const;
    void postCrew(const std::string& discord, const std::string& title, const std::string& text);
    void ownCrew(const std::string& what);
    void reportCrew(const std::string& id);
    void serviceCommunity();
    void startCrewRequest(const CrewRequest& request);
    void removeCrewAtClose();
    AppJob<CrewReply> crewListJob_;
    AppJob<CrewReply> crewJob_;
    CrewRequest crewJobNow_;                     // what crewJob_ is
    std::deque<CrewRequest> crewQueue_;
    std::string crewId_, crewToken_;             // the player's own crew while listed: its key in memory only
    std::chrono::steady_clock::time_point crewAliveAt_{};
    std::string crewDiscord_;                    // the Discord name typed last (crew_discord=)
    std::string crewPlace_;                      // where the player is, as the header writes it
    // A crews or link request's headers: the installation number's and, in
    // a build with the developer tools, the test header (Crews::headers)
    std::vector<std::string> communityHeaders() const;
    // The Discord link (DiscordLink.h), in CommunityService.cpp: a code sent
    // for the player's handle (POST /v1/link), and a handle's link and rep
    // asked (GET /v1/link/<handle>) - the player's own when the page opens
    // and right after a link, a crew's when its rep is clicked. One of each
    // at a time off the UI thread, the asks queued; serviceLink hands what
    // came of them to the window.
    void sendLinkCode(const std::string& typedCode);
    void askLink(const std::string& handle);
    void serviceLink();
    AppJob<CrewReply> linkJob_;                  // a code on its way
    AppJob<CrewReply> linkAskJob_;               // a handle's link asked
    std::string linkAsking_;                     // ...whose
    std::deque<std::string> linkAsks_;           // handles waiting to be asked
    // The laser's range to the rock: the middle of the gauge's last five
    // readings, none older than RANGE_KEPT; 0 when there is none, which the
    // rock view reads as full power. A look that reads no gauge leaves the
    // readings as they are - the laser off for a moment, a flash over the
    // figure - and a rock that leaves the view takes them with it.
    std::deque<std::pair<std::chrono::steady_clock::time_point, int>> rangeReadings_;
    static constexpr int RANGE_KEPT_SECONDS = 15;
    float laserRange(std::chrono::steady_clock::time_point now) const;
    // ...and the rock as last given to the view, to give again with a new
    // range on looks that read the gauge and no figures; empty (mass 0) when
    // none is on view
    RockStats shownRock_;
    // The rock to the view with the gauge's range on it. A rock of another
    // mass than the one on view drops the readings taken before this look.
    void rockToView(RockStats& rock, std::chrono::steady_clock::time_point look);
    std::chrono::steady_clock::time_point lastRockLook_{};
    RockViewHold rockHold_;       // when the view goes back to the signatures
    OCREngine rockOcr_;
    bool rockOcrTried_ = false;
    bool rockOcrReady_ = false;
    bool rockSeen_ = false;       // the last look had one, for the log line
    // The last few readings of the same rock. Every look reads the panel
    // again, and OCR does not read the same pixels the same way twice. What
    // is shown is the middle of the recent ones, which one bad reading cannot
    // move.
    std::deque<RockStats> rockReadings_;
    PanelKeep panelKeep_;        // pictures of the panel, one per rock, for a bug report
    // ...written beside the readings: the cut of `frame` where panelKeep_
    // says so (PanelKeep.h)
    void keepPanelPicture(const cv::Mat& frame, const ScanPanel& panel, bool toneMapped,
                          std::chrono::steady_clock::time_point now);
    static RockStats steadyRock(const std::deque<RockStats>& readings);
    // Whether the rock is made of the 5.0 numbers (RockStats::v5)
    void rockModelFor(RockStats& rock) const;
    // The 5.0 panel's looks read as one, for a rock no single look is
    // sure of (FiveSteadier)
    FiveSteadier fiveSteadier_;
    // ...and the plain tally that gives the rock in its place (FiveTally.h, fiveTallyDecides). It
    // lets a rock go by its own rules: the view going back (rockGone) leaves it its counts
    FiveTally fiveTally_;
    // ...and what turns its gives into the rock's figures as mined - with the laser's modifier (FiveAsMined.h)
    FiveAsMined fiveAsMined_;
    // ...and that tally's list (FiveListRule.h): the rule of the tally's stretch in today's list logic's place. A
    // look's rows are read in a job of their own - the figures never wait for them - and reach the rule the moment
    // they are read, in the order FiveListFeed keeps; a rock's looks are summed in a second job, so the rows never
    // wait for a sum
    void fiveListLook(int frameRows, float givenMass);
    void takeFiveListLook();
    void takeFiveListRows(const FiveListReads& look);
    void showFiveList();
    FiveListFeed fiveListFeed_;
    FiveListView fiveListView_;
    // A look's rows as cut, with their words and scale: to read its rows and, after them, to sum it
    struct FiveListCuts {
        std::vector<FiveFigure> list;
        std::vector<FiveListWords> words;
        double scale = 1.0;
    };
    void readFiveListRows(FiveListReads look, FiveListCuts cuts);
    void sumFiveListRock(const FiveListReads& look);
    std::future<FiveListReads> fiveListJob_;  // a look's rows being read...
    FiveListReads fiveListAsked_;             // ...that look as the tally left it...
    FiveListCuts fiveListCuts_;               // ...and as cut, for the sum's job
    FiveListCuts fiveListNext_;               // the look kept to be read next (FiveListFeed::nextRows), as cut
    struct FiveListSumJob {
        int stretch = -1;
        int mass = 0;
        FiveListSummed summed;
        FiveListStretchSum sum;
    };
    std::future<FiveListSumJob> fiveListSumJob_;   // a rock's looks being summed...
    FiveListStretchSum fiveListSum_;          // ...and as summed so far
    float fiveListMass_ = 0;                  // the mass of the rock the tally gave last
    std::string fiveListShown_;               // the rule's list on view, as one line; empty: none
    int rockUnsettled_ = 0;       // looks in a row that found a panel and settled nothing
    RockScans::LookCheck rockCheck_;  // figures no rock can have wait, as unsettled ones do
    RockScans::MassCheck massCheck_;  // a line or face look's mass a numeral off the view's waits for a second
    RockScans::Recorder rockScans_;   // the rocks the view took, for rock_scans.csv
    // ...and sent to the service (RockScans) unless the player takes the tick
    // off in Settings (sharerocks=0), where the build carries the service's
    // address
    bool rockShare_ = true;
    std::string rockSession_;                       // drawn at each start
    std::deque<RockScans::Scan> rockShareQueue_;    // rocks waiting to go
    std::vector<RockScans::Scan> rockShareSending_;
    AppJob<int> rockShareJob_;                      // a report going: the status it was answered with
    std::chrono::steady_clock::time_point rockShareNext_{}, rockShareRetry_{};
    bool rockLabelsOnly_ = false; // the last look found the labels and no figures
    int rockQuickLooks_ = 0;      // ...and how many looks in a row came straight after
    bool rockLookAgain_ = false;  // ...and the scan round ends with the look: the next one looks at once
    FiveSpot fiveSpot_;           // where the last 5.0 panel's labels stood sure, for the glance
    bool rockSettling_ = false;   // the last look found a panel whose figures have not settled
    int rockSettlingLooks_ = 0;   // ...and how many looks in a row came straight after
    int glanceQuiet_ = 0;         // scans left without a glance, after one that led to nothing
    // The loadout a one-seat ship's mining HUD shows (LoadoutReader), read
    // now and then on the looks for a rock, in the Prospector or Golem the
    // log has the player sitting in, and handed to the window once two
    // readings agree: the fit with that laser and those modules is chosen.
    // No fit has them: on a third reading that says the same, the ship flown
    // takes them for its own.
    static constexpr int OWN_READINGS = 3;
    void readLoadoutOnHud(const cv::Mat& frame);
    void takeSeenLoadout(const SeenLoadout& seen, const MiningShip& kind);
    // ...and on a MOLE, the turret the player sits in: the laser its HUD
    // names (readTurretLaser), read every four seconds until two readings
    // agree and every ten after, as a turret is changed without the log
    // saying so - and handed to the window, whose rock view then speaks to
    // that head. The pilot's seat, which the log does say, and a minute
    // with no turret's HUD in view, take it back.
    void readTurretOnHud(const cv::Mat& frame);
    void takeTurretLaser(const MiningLaser* laser);
    std::future<const MiningLaser*> turretJob_;
    std::chrono::steady_clock::time_point lastTurretRead_{};
    std::string turretSeen_;            // the last reading's laser, by id
    int turretAgreeing_ = 0;            // readings in a row that said it
    std::string turretSaid_;            // ...and the one the window was told
    int turretMissing_ = 0;             // readings in a row with no turret's HUD
    static constexpr int TURRET_GONE_READINGS = 6;
    std::future<SeenLoadout> loadoutJob_;   // a reading under way, off the window's thread
    std::string loadoutJobSeat_;            // ...and the seat it was asked for in
    const MiningShip* loadoutJobKind_ = nullptr;   // ...and whose HUD it was
    std::chrono::steady_clock::time_point lastLoadoutRead_{};
    std::string loadoutSeat_;           // the ship and hull the readings below were made in
    std::string loadoutSeen_;           // the last reading, as laser and modules by id
    std::string loadoutSaid_;           // ...and the one the window was last told, so it is told once
    int loadoutAgreeing_ = 0;           // readings in a row that said the same
    int loadoutUnsure_ = 0;             // readings in a row that came back unsure
    int loadoutDisagreeing_ = 0;        // whole readings in a row that said something else than the last
    bool loadoutNoHud_ = false;         // the last reading found no mining HUD in the picture
    bool loadoutSettled_ = false;       // handed to the window for this seat
    std::string loadoutLogSeat_;        // the ship, hull, seat and boarding the log last said
    // The next look reads the loadout at once: live mode switched on, a scan
    // asked for, the log saying the player sat down or got up
    void loadoutLookAgain();
    // ...and a new rock on view, when the last reading is older than this:
    // the verdict about to be drawn rests on the loadout
    void loadoutCheckForRock(float mass);
    static constexpr int LOADOUT_ROCK_CHECK_S = 30;
    bool loadoutRockCheck_ = false;     // a new rock asked for a reading...
    std::chrono::steady_clock::time_point loadoutRockCheckSince_{};   // ...at this moment
    // What the rock on view holds (RockContents): the composition list under
    // the panel's figures, read off the window's thread while the view has
    // none for this rock, and handed to it once two readings say the same.
    void readContentsOnHud(const cv::Mat& frame, const ScanPanel& panel, const RockStats& rock);
    // A reading come back, before the look: to the rock it was read for, and
    // to that rock's line of rock_scans.csv whichever rock is on view by now.
    // True: it was the first of two for the rock on view, and the second is
    // read off a look taken at once rather than 0.7 s later.
    bool collectRockContents();
    void takeRockContents(const RockContents& read, const RockStats& rock);
    // ...and a list the view shows: from two readings alike or from the sum
    void showRockContents(const RockContents& read, const RockStats& rock, const std::string& key, const char* how);
    void clearRockView();                    // the rock off the view, and its list with it
    void rockGone(const char* why);          // ...and what was read of it: the view is the signatures'
    AppJob<RockContents> contentsJob_;       // a reading under way
    float contentsJobMass_ = 0;              // ...and the rock it was asked for
    float contentsJobView_ = 0;              // ...and the rock on view then (another where the look's own mass weighs it)
    float contentsSeenFor_ = 0;              // the rock on view when contentsSeen_ was read
    RockScans::ListReadings listReadings_;   // the lists read whole, a few rocks back (rock_scans.csv)
    float contentsFor_ = 0;                  // the mass of the rock the view's list is of; 0: it has none
    int contentsForRestarts_ = -1;           // ...and the 5.0 steadier's restarts() when it came (listStaysOnRock)
    std::string contentsShown_;              // ...and the list itself, as one line
    float contentsWanted_ = 0;               // the rock a list is being read for
    std::string contentsWantedOre_;
    std::string contentsSeen_;               // the last reading that held together, of whichever rock
    bool contentsSecond_ = false;            // ...read once so far: the next look reads it again at once
    FiveListMemory contentsKept_;            // 5.0: what the rock on view's looks read of each line (fiveListVoices)
    FiveListVotes contentsVotes_;            // 5.0: the whole lists read, a few rocks back (FiveListVotes::inDoubt)
    // 5.0: the looks that left no rock on view, own mass read twice, their
    // lists as cut (the last eight), and those handed to the rock on view at
    // its first reading - each line of a whole reading said alike on another
    // look of the rock is its second of two (fiveListLinesAlike)
    void noteFiveLookForList(int frameRows);
    bool linesAlikeFor(float mass);
    void forgetFiveLooksBefore();
    bool keepLinesAlike(RockContents& read);
    bool linesAlikeNow();
    bool collectLinesAlike();
    // ...its own line reader (a reader runs one line at a time), shared
    // with the job reading with it: one such job at a time
    std::shared_ptr<TextLineReader> alikeLines_;
    struct LinesAlike {
        std::shared_ptr<std::future<bool>> job;   // a reading's lines said alike, in a job of its own
        RockContents read;                         // ...that reading
        std::string key;
        float mass = 0;                            // ...the rock it was read for
        bool stale = false;                        // ...the view cleared since
    } contentsAlike_;
    // ...and a reading not whole, its list put together line by line over the
    // rock's looks in a job of its own with a reader of its own
    // (fiveListPutTogether): the lines-alike job's rows never wait for its
    bool keepPutTogether(RockContents& read);
    bool collectPutTogether();
    struct ListPut {
        std::shared_ptr<FiveListPut> job;
        float mass = 0;                            // ...the rock it was read for
        bool stale = false;                        // ...the view cleared since
    } contentsPut_;
    std::shared_ptr<TextLineReader> putLines_;
    FiveLookBefore contentsLookNow_;         // ...this look's, kept at the next look if it left no rock on view
    bool contentsLookNew_ = false;
    std::vector<FiveLookBefore> contentsBefore_;
    std::vector<FiveLookBefore> contentsBeforeRock_;
    float contentsBeforeFor_ = 0;            // ...the rock they were handed to
    int contentsBeforeRestarts_ = -1;
    bool contentsJobFeeds_ = false;          // ...and whether the reading under way goes into it
    FiveListSum contentsSum_;                // 5.0: the rock on view's looks summed, for its list (readFiveListSum)
    bool contentsJobSums_ = false;           // ...and whether the reading under way goes into it
    int contentsTries_ = 0;                  // readings asked for it so far
    std::chrono::steady_clock::time_point lastContentsRead_{};
    int tradesSeen_ = -1;                    // the trade book's changes the window has been told of
    // The refinery's terminal (RefineryTerminal, RefineryOrders). Placing a
    // work order writes nothing to the game's log, so the REFINEMENT CENTER
    // is read off the screen - and only there: at a station the tables know
    // a refinery at, the picture is looked at once a second for a work
    // order's panel (some 10 ms), and only while one is up is it read, off
    // the window's thread. What two readings in a row agree on goes into
    // the book, which the Refinery window shows.
    void lookForRefinery();
    // Each work order read whole goes to the UEX report once
    void handRefineryOrdersToUex();
    // What the order book made of each quote and order, and what came of
    // each job at UEX, a line each with its time: debug\refinery_jobs.txt,
    // to see why a job did not go
    void keepRefineryNotes(const std::vector<std::string>& lines);
    std::chrono::steady_clock::time_point refineryHandCheck_{};
    void takeRefineryScreen(const RefineryScreen& read, const std::string& station, long long taken);
    void pushRefineryOrders();
    RefineryOrderBook refineryOrders_;
    // The orders of the channel whose log Bedrock follows - the one followed
    // when an order is read off a terminal (RefineryOrderBook::fileFor): its
    // file loaded where the log is another channel's. Saved as they change,
    // so nothing waits to be written when the channel does
    void followRefineryChannel();
    std::filesystem::path refineryOrdersLog_;   // the log the orders' file was chosen for...
    std::string refineryOrdersFile_;            // ...and that file, in the data folder ("" none read yet)
    AppJob<RefineryScreen> refineryJob_;        // a reading under way
    std::string refineryJobStation_;            // ...where
    long long refineryJobTaken_ = 0;            // ...and when its picture was taken (UTC)
    std::chrono::steady_clock::time_point lastRefineryLook_{};
    bool refineryUp_ = false;                   // the last look found a work order's panel
    std::string refineryLastStation_;           // the station of the last reading with panels on it...
    std::chrono::steady_clock::time_point refineryLastPanels_{};   // ...and when
    // Refinery workloads (RefineryShare): what the terminals show of them,
    // read by the player - shown in the Refinery window, and sent unless the
    // player takes the tick off in it (sharerefinery=0) where the build
    // carries the service's address (BEDROCK_REFINERY_URL), LIVE's refineries
    // only - and what other players read, fetched while the Refinery window
    // is open
    bool refineryShare_ = true;
    struct WorkloadReading {
        int capacity = -1, workload = -1;
        long long at = 0;    // UTC seconds
    };
    std::map<std::string, WorkloadReading> workloadLast_;   // the last read per station, for the next to agree with
    std::map<std::string, WorkloadReading> workloadMine_;   // ...what two in a row agreed on
    std::map<std::string, WorkloadReading> workloadSent_;
    std::string quoteLast_;                                 // a quote read, for the next reading to agree with
    std::set<std::string> quotesSent_;
    std::deque<std::string> shareQueue_;                    // reports waiting to go
    std::string shareSending_;
    AppJob<int> shareJob_;                                  // one going: the status it was answered with
    std::chrono::steady_clock::time_point shareRetryAt_{};
    AppJob<std::pair<std::string, std::map<std::string, RefineryShare::StationState>>> stationsJob_;
    std::chrono::steady_clock::time_point stationsAsked_{};
    std::map<std::string, RefineryShare::StationState> stationsShared_;
    void shareRefineryScreen(const RefineryScreen& read, const std::string& station, long long taken);
    bool queueRefineryShare(const RefineryShare::Reading& reading);   // false where it does not go
    void serviceRefineryShare();
    void pushRefineryWorkloads();
    void setRefineryShare(bool on);
    // The FABRICATION KIOSK (FabricatorKiosk, FabricatorWatch). Its blueprint
    // list writes nothing to the game's log, so it is read off the screen:
    // while the game is on screen and the player on foot, a look once a
    // second for the list, read off the window's thread; while the list is up
    // with the Owned filter on, one look after the other, each reading the
    // tooltip at the pointer. A sure name marks that blueprint owned
    // (BlueprintLibrary::seenAtKiosk), and the foot of the window says what
    // the visit marked.
    void lookForFabricator();
    FabricatorWatch fabricator_;
    // its own reader, used by one job at a time - made before the job, so
    // the job, which waits for its look on the way out, goes first
    std::unique_ptr<TextLineReader> fabricatorLines_;
    AppJob<KioskReading> fabricatorJob_;                // a look under way
public:
    // The service's address in this build ("" for none) - a workshop build
    // can be pointed elsewhere with SCMINER_REFINERY_URL
    static std::string refineryServiceUrl();
    // ...and the Community page's, where its crews and the Discord link go
    // (Crews::communityAddress): SCMINER_COMMUNITY_URL in a workshop build,
    // else the build's BEDROCK_COMMUNITY_URL, else the refinery service's
    static std::string communityServiceUrl();
private:
    // When a rock's scan panel was last on screen: the player is mining, and
    // no terminal is in reach - in a MOLE's turret the log has nobody in a
    // seat, and its cockpit's orange light can take a terminal's shape
    std::chrono::steady_clock::time_point lastRockPanel_{};
    static constexpr const char* PLACE_OVERRIDE_FILE = "place.txt";
    void loadPlaceOverride();
    void setPlaceOverride(const std::string& placeName);
    void setGameTextsWanted(bool wanted);   // the box in the Blueprints window
    void setGameNamesWanted(bool wanted);   // ...and the one beside it, for the components' names
    void applyGameState();
    // The signature on view analysed again and shown, after a filter it is
    // read against changed
    void reshowSignature();
    void applyShip();   // ...its ship part, also on Game Telemetry's seat (TelemetrySeatService.cpp)
    std::string gameLogOverride_;    // region_config.txt: gamelog=<path to Game.log>
    std::string gameLogFound_;       // ...gamelog_found=<the Game.log found last>, UTF-8
    // region_config.txt: update=0 stops the app ever looking for a newer
    // version, updateurl= points it somewhere else. Looking sends nothing
    // but the request itself, and installs nothing without being asked.
    bool updateCheck_ = true;
    // stats=0: the update check and the refinery workloads go without the
    // install's own number (Updater::installId), and only the version and
    // platform are sent
    bool statsWanted_ = true;
    // ...the number itself, "" with stats=0: sent with the update check and
    // with the refinery workloads (X-Bedrock-Install)
    std::string installId_;
    std::vector<std::string> installHeader() const;
    std::string updateUrl_;
    Updater updater_;
    // Asked at start and once an hour after that: a companion window can stay
    // up for days, and the next start may be that far away.
    std::chrono::steady_clock::time_point lastUpdateCheck_{};
    static constexpr int UPDATE_RECHECK_MINUTES = 60;
    std::chrono::steady_clock::time_point lastLibraryPoll_;
    size_t lostHullsPassed_ = 0;     // GameState::lostHulls() already given to the window
    int libraryLooks_ = 0;           // polls without a log, for looking again
    bool libraryPushed_ = false;     // the window has seen the library once
    bool ranksPushed_ = false;       // ...and the ranks
    bool ranksKnown_ = false;        // the logs read to the end, so the ranks mean something
    // The contracts running in the game and the ones finished lately, as the
    // window was last told (see pushContracts)
    bool contractsPushed_ = false;
    int runningSeen_ = -1;
    std::set<std::string> ordersSaid_;   // gathering orders the log line was written for, by MissionId
    int gadgetChangesSeen_ = 0;          // GameState::gadgetChanges(), as last acted on
    bool sessionQuiet_ = false;          // the log has not been written to for a quarter of an hour
    // The box in the Blueprints window: Bedrock's marks in the game's own
    // contract texts, rewritten when the library changes - see GameTexts.
    // gametexts= in region_config.txt. Off until asked for: it writes into
    // the game's folder.
    bool gameTextsWanted_ = false;
    // ...and the box beside it: a component's class, size and grade before
    // its name, a missile's tracking signal and size, in the same file.
    // gamenames= in region_config.txt; off until asked for as well.
    bool gameNamesWanted_ = false;
    bool settingsHeld_ = false;      // a backup was put back: region_config.txt is its until the next start
    bool gameTextsDue_ = true;       // a write is owed - once per run, and after each change
    std::chrono::steady_clock::time_point gameTextsDueAt_{};
    AppJob<std::vector<GameTexts::Outcome>> gameTextsJob_;   // the write in flight, off the UI thread
    std::vector<std::filesystem::path> gameTextsFolders_;    // ...the channels it goes into, the followed one first
    void takeGameTexts();
    void keepGameTextsFresh();
    std::chrono::steady_clock::time_point lastGameTextsCheck_{};
    std::map<std::string, long long> gameTextsAnswered_;   // per channel: the patch already written or cleared for
    std::string gameTextsNote_;      // what the last one said, for the window
    // A look at the game's language files, off the UI thread (serviceLanguageFiles)
    struct LanguageLook {
        LogWords::Learnt words;      // the log's words, out of every file new or changed since
        PanelLabelsFile panel;       // the scan panel's labels, out of the one the game reads
    };
    AppJob<LanguageLook> languageJob_;
    std::chrono::steady_clock::time_point lastLanguageLook_{};
    PanelLabelsFile panelLabelsFile_;    // as the last look left it
    // The Settings' Star Citizen page: Game Telemetry in each channel's
    // settings file (GameTelemetry), set from the box there. A change asked
    // for while the game runs waits for it to close: the game writes the
    // file over (SettingsService.cpp).
    void setGameTelemetryWanted(bool on);
    void serviceGameTelemetry();     // looks while the Settings are open, writes what waits
    void pushGameTelemetry();
    struct TelemetryLook {
        std::vector<GameTelemetry::Channel> channels;
        std::string note;            // what went wrong, where something did
        bool wrote = false;          // what was asked for is in the files now
    };
    GameTelemetry::Cache telemetryCache_;   // the job's alone while one runs (so declared before it)
    AppJob<TelemetryLook> telemetryJob_;
    std::vector<GameTelemetry::Channel> telemetryChannels_;
    int telemetryWanted_ = -1;       // asked for and not written yet: 0 off, 1 on
    bool telemetryGameRunning_ = false;
    std::string telemetryNote_;
    std::chrono::steady_clock::time_point lastTelemetryLook_{};
    bool telemetryLooked_ = false;   // a look has been made at all
    // The Wallet page: the aUEC balance from Game Telemetry's stream, read
    // on a thread of its own, kept in sessions in wallet.txt
    // (WalletService.cpp)
    void serviceWallet();
    std::unique_ptr<Telemetry::Feed> telemetryFeed_;
    // ...the passphrase the game asks of it, out of the settings of the
    // channel whose log Bedrock reads - or the one the player typed into the
    // Star Citizen page, where the game turns that down (TYPED_FILE; set
    // from the field there, SettingsService.cpp) -, and the channel the page
    // was told the game turned the call down in ("" none)
    void serviceTelemetryPassphrase(const Telemetry::Feed::State& state);
    void setTelemetryPassphrase(const std::string& passphrase);
    std::chrono::steady_clock::time_point lastPassphraseLook_{};
    bool telemetryTurnedDownSaid_ = false;
    std::string telemetryTyped_;
    std::string telemetryTurnedDownShown_;
    // ...whether the game's server came up at all, off its log (the lines
    // from PluginService.cpp), and what the Settings were told of it
    Telemetry::Startup telemetryStartup_;
    int telemetryRefusedShown_ = 0;
    std::unique_ptr<Wallet> wallet_;
    static constexpr int WALLET_SETTLE_MS = 3000;
    Settle walletSettle_{WALLET_SETTLE_MS};   // a balance held three seconds is one
    long long walletGame_ = 0;                // the game's start, for the stream that came up...
    long long walletStreamAt_ = 0;            // ...then
    std::filesystem::path walletStreamFolder_;   // ...and its channel's folder, once known (runningChannel)
    bool walletTaken_ = false;                // a balance has held in this stream
    int walletMode_ = -1;                     // the page's as last sent
    bool walletGameRunning_ = false;          // as last looked, while the game's stream is not up
    // The wallet of the channel in `folder` in view ("" none known: LIVE's):
    // its file loaded where it is another than the one in memory, that one
    // flushed first - and the first time a channel is known, wallet.txt split
    // by channel (splitWalletByChannel: what it held from before the channels
    // were apart, what an older Bedrock added after the split). True where
    // another was loaded
    bool showWalletOf(const std::filesystem::path& folder);
    std::filesystem::path walletFolder_;      // the folder of the wallet shown...
    std::filesystem::path walletFile_;        // ...its file...
    std::string walletChannel_;               // ...and the name it carries (AppPaths::fileChannel; "" LIVE's)
    bool walletSplitTried_ = false;
    // What moved the aUEC, from the live log (fed with the plugins'), for
    // the changes to say what made them
    WalletLog walletLog_;
    std::chrono::steady_clock::time_point lastWalletLabel_{};
    long long walletStartedAt_ = 0;           // Unix seconds the wallet was first looked after
    std::filesystem::path walletRenamedWith_;   // the game's texts the labels were last named with (renameLabels)
    // The open session's sales in LIVE's wallet that wait for their check against UEX's prices (SaleCheck.h): found
    // when the session is new here, then each one labelled - a wait has serviceUex fetch the prices
    std::vector<long long> walletSalesWaiting_;
    long long walletSalesOf_ = 0;   // the session they are of: its start (`from`)
    // Where Game Telemetry puts the player (TelemetrySeatService.cpp): the
    // pilot's seat and the ship before the log's word, the MOLE turret's
    // head, the scan slower on foot
    void takeTelemetrySeat(const Telemetry::Feed::State& state);
    bool seated() const;          // in a ship's pilot seat
    // The log followed is not the running game's: another channel's beside it
    // has been written since (GameLogPlaces::writtenSince) - a test build
    // following the PTU's while LIVE is played, or a game started in another
    // channel since. The log's seat then says nothing of where the player is.
    // Looked at every two seconds; empty while the log is the running game's.
    void watchLogLeftBehind();
    std::filesystem::path logWrittenSince_;
    std::chrono::steady_clock::time_point logSinceChecked_{};
    // ...and where it is not, the running game's followed instead, as a start
    // in that channel would: started before the game, Bedrock took the
    // channel the launcher started last. Every half minute, unless gamelog=
    // pins the log (GameLogPlaces::runningGameLog).
    void followRunningGame(std::chrono::steady_clock::time_point now);
    std::chrono::steady_clock::time_point runningGameChecked_{};
    std::string seatShip() const; // the ship's class sat in, else the log's last
    // The seat as the loadout's reading knows it: ship, hull, in or out and
    // the boardings - another key, the loadout read afresh
    std::string seatKey() const;
    bool onFoot() const;          // known to be walking or floating
    Telemetry::Seat telemetrySeat_;
    std::string telemetrySeatSaid_;
    // Which ship a claim was for: ships.txt, and the older logs read once
    void serviceWalletShips();
    bool walletShipsLoaded_ = false;
    bool walletShipsScanned_ = false;
    int walletShipsSaved_ = 0;
    int walletShipsNamed_ = 0;
    AppJob<std::vector<std::pair<std::string, std::string>>> walletShipScan_;
    std::shared_ptr<std::atomic<bool>> walletShipStop_ = std::make_shared<std::atomic<bool>>(false);
    std::chrono::steady_clock::time_point lastWalletLook_{}, lastWalletPush_{}, lastWalletGameLook_{};
    // ...and the time of play by activity: while a session is open, a look
    // at the player every WALLET_ACTIVITY_LOOK_S (WalletActivityService.cpp) -
    // a span ends at most that late after the player moved on to another
    void serviceWalletActivity(bool open, long long now);
    static constexpr int WALLET_ACTIVITY_LOOK_S = 5;
    std::chrono::steady_clock::time_point lastActivityLook_{};
    // ...and its General page: Bedrock opened with the RSI Launcher
    // (LauncherStart) - nothing kept of it but Windows' own list
    void setLauncherStart(bool on);
    void setupSettings();            // the GUI told of both, and their boxes wired up
    // Settings > Overlay's box for the marker label (SettingsService.cpp):
    // ticked as region_config.txt says, a click saved and the label down at once
    void setupMarkerLabelTick();
    void setMarkerLabelOn(bool on);
    // The ping for a target ore (TargetPing.h, TargetPingService.cpp): the
    // Settings' box, off until ticked (targetping=1), and every signature the
    // scan reads handed to the rule that says when a ping is due
    void setupTargetPing();
    void setTargetPing(bool on);
    void targetRead(int signature);
    void soundTargetPing();
    bool targetPing_ = false;
    TargetPing::Heard targetHeard_;
    // ...and an own sound in the ping's place: a file chosen in Settings,
    // checked and copied into the data folder off the UI thread
    void serviceTargetSound();
    void defaultTargetSound();
    AppJob<TargetPing::Sound> targetSoundJob_;
    // The Ore Finder's prices from UEX (uexcorp.space, see UexPrices). Asked
    // for only while the Ore Finder is open: the price list once the one
    // kept is half an hour old, the terminal list once a week; both kept in
    // the data folder's uex\ between runs. What goes along is the version
    // and the platform in the User-Agent, and Bedrock's app token where the
    // build has one (CMakeLists.txt) - nothing of the player. uex=0 in
    // region_config.txt and it is never asked.
public:
    struct UexOutcome {
        std::shared_ptr<const UexPrices> prices;   // null where there is nothing to show
        long long fetchedAt = 0;                   // when the price list was fetched, Unix seconds
        std::string note;                          // why the price list is not fresh; "" when it is
        std::string placesNote;                    // why the offers have no places (the terminal list)
        bool tokenRefused = false;                 // UEX turned Bedrock's app token away, and was asked without it
        // UEX's vehicles (holds and box sizes), for the plugins; kept a week
        std::shared_ptr<const std::vector<UexVehicle>> vehicles;
    };
    // The two lists, kept in `folder` and fetched where they are too old -
    // waits for UEX, so never on the UI thread (--uexprobe calls it as well)
    static UexOutcome loadUex(const std::filesystem::path& folder);
    // Whether the build carries an app token, for the self-test (the token
    // itself goes no further)
    static std::string uexTokenForProbe();
    // ...and the marketplace's listings of one ore, told as lines - no
    // player's name in them
    static std::string uexMarketForProbe(const std::filesystem::path& folder, const std::string& ore);
private:
    bool uexWanted_ = true;
    bool uexPushed_ = false;                       // the window has been told whether it is on
    AppJob<UexOutcome> uexJob_;                    // the asking in flight, off the UI thread
    std::shared_ptr<const UexPrices> uexPrices_;
    std::shared_ptr<const std::vector<UexVehicle>> uexVehicles_;
    std::set<std::string> pluginsHidden_;   // Show unticked in the plugins' list: not on the rail (railhidden=)
    std::vector<std::string> railOrder_;    // the rail's tools and plugins as the player dragged them (railorder=, RailOrder.h)
    long long uexFetchedAt_ = 0;
    std::string uexNote_;
    bool uexTried_ = false;
    std::chrono::steady_clock::time_point uexTriedAt_{};
    // After a failure UEX is asked again only after this long, and only while still wanted
    static constexpr int UEX_RETRY_MINUTES = 10;
    // The shops that sell the mining gear (WhereToBuy.h): UEX's items_prices
    // of category 28 (gadgets), 29 (laser heads) and 30 (modules), kept in
    // uex\ and fetched again once half a day old. Asked for from the start,
    // so the Gear page has them when it opens: first the lists kept from
    // before, however old, without asking UEX - then whichever of them is
    // half a day old is fetched. One that cannot be fetched leaves the one
    // kept in place, however old.
public:
    struct UexShopsOutcome {
        std::shared_ptr<const UexShops> shops;   // null where there is nothing to show
        std::string note;                        // why not, or why not fresh; "" when all went well
        bool keptOnly = false;                   // only the lists kept, without asking UEX
    };
    // (static, and of the folder given: the self-test reads one it has kept).
    // keptOnly: the lists kept, whatever their age, and nothing asked of UEX
    static UexShopsOutcome loadUexShops(const std::filesystem::path& folder, bool keptOnly = false);
private:
    void serviceUexShops();
    AppJob<UexShopsOutcome> uexShopsJob_;
    std::shared_ptr<const UexShops> uexShops_;
    std::string uexShopsNote_;
    bool uexShopsKeptRead_ = false;   // the lists kept from before have been read in
    bool uexShopsTried_ = false;
    std::chrono::steady_clock::time_point uexShopsTriedAt_{};
    static constexpr int UEX_SHOPS_HOURS = 12;
    // UEX's ship prices for the Wallet's savings goal (WalletGoal.h), asked
    // while its picker is up on Ship; kept in uex\ like UEX's other lists
public:
    struct GoalShipsOutcome {
        std::shared_ptr<const std::vector<GoalItem>> ships;   // null where there is nothing to show
        std::string note;                                     // why not, or why not fresh; "" when all went well
    };
    static GoalShipsOutcome loadUexShipPrices(const std::filesystem::path& folder);
private:
    void serviceWalletGoalShips();
    AppJob<GoalShipsOutcome> goalShipsJob_;
    bool goalShipsAsked_ = false;
    bool goalShipsCame_ = false;     // a list has come
    bool goalShipsFailed_ = false;   // ...the last ask brought none
    std::chrono::steady_clock::time_point goalShipsAskedAt_{};
    // The Shops page's lists (ShopSearch.h), read and asked for only once that
    // page was opened: first those kept in uex\ without asking UEX
public:
    struct ShopListsOutcome {
        std::shared_ptr<const ShopCatalogue> catalogue;   // null where there is nothing to show
        std::string note;                                 // why not, or why not fresh; "" when all went well
        bool keptOnly = false;                            // only the lists kept, without asking UEX
    };
    // (static, and of the folder given: the self-test reads one it has kept).
    // keptOnly: the lists kept, whatever their age, and nothing asked of UEX
    static ShopListsOutcome loadShopLists(const std::filesystem::path& folder, bool keptOnly = false);
private:
    void serviceShopLists();
    AppJob<ShopListsOutcome> shopListsJob_;
    std::shared_ptr<const ShopCatalogue> shopCatalogue_;
    bool shopListsKeptRead_ = false;
    bool shopListsAsked_ = false;
    bool shopListsFailed_ = false;   // the last ask brought none, or none fresh
    std::chrono::steady_clock::time_point shopListsAskedAt_{};
    // Reporting to UEX (UexReports.h), opt-in: uexreport= in
    // region_config.txt is 0, or the Unix second the player agreed. What goes
    // is the player's refinery jobs, to their own account there. The key is
    // in uex_key.dat.
    struct UexPending {
        std::string key;                   // what makes it once-only
        UexRefineryJob job;
        // ...or a Datarunner picture's report (shot > 0): ready to go, and
        // the rows it carries
        int shot = 0;
        std::string body;
        std::vector<Datarunner::Sent> rows;
        // ...queued without a click: switched off before it goes, it waits
        // for the player instead (Datarunner::AutoSend::takeBack)
        bool automatic = false;
    };
    struct UexSent {
        std::string key, note, user;
        bool keyTrouble = false;           // UEX turned the key away
        std::string accountTrouble;        // ...or the account behind it (UexReports::accountTrouble)
        bool answered = false;             // UEX answered at all - not sent, it says nothing of the account
        // a Datarunner picture's report: what UEX said of it ("" taken), the
        // ids it gave, the entry a duplicate stopped at
        int shot = 0;
        std::string said, duplicate;
        int httpStatus = 0;                // ...its HTTP status, and the word of its answer (UexReports::statusWord)
        std::string status;
        std::vector<std::string> ids;
        std::vector<Datarunner::Sent> rows;
    };
    long long uexReportSince_ = 0;
    bool uexOffered_ = false;              // uexoffered= : the first start's offer was made
    bool explainedShown_ = false;          // explained_shown= : Bedrock explained was open once (startShows)
    int uexKeyChanges_ = 0;                // every key kept, for the window
    std::string uexKey_;                   // never logged, never in the config
    bool uexKeyTrouble_ = false;           // ...until the key changes, nothing more is sent
    std::string uexAccountTrouble_;        // what UEX said of the account at the last report, for the window
    std::deque<UexPending> uexQueue_;
    std::set<std::string> uexReported_;    // done, and kept in uex\reported.txt
    bool uexReportedRead_ = false;
    AppJob<UexSent> uexSendJob_;
    int uexSendShot_ = 0;                  // ...the picture whose report it carries (0: a refinery job's)
    AppJob<std::shared_ptr<UexDirectory>> uexDirectoryJob_;
    std::shared_ptr<const UexDirectory> uexDirectory_;
    std::chrono::steady_clock::time_point uexDirectoryTried_{};
    bool uexDirectoryAsked_ = false;
    std::string uexReportNote_;            // what came of the last report or press, for the window
    long long uexReportNoteAt_ = 0;
    std::string uexUser_;                  // the name UEX answered with
    // The UEX marketplace (UexMarket.h): the listings of the ore the Ore
    // Finder's UEX tab shows, and of a rock's part of quality 900 or more
    // (the rock view says what a player pays for it); each ore's kept ten
    // minutes. Public and anonymous - no key, no opt-in, uex=0 stops it.
    struct UexMarketAnswer {
        std::string ore;
        std::shared_ptr<std::vector<UexListing>> listings;   // null where there was no answer
        std::shared_ptr<std::map<std::string, int>> items;   // the marketplace's items, where they were read now
        std::string note;
    };
    static UexMarketAnswer loadUexMarket(const std::filesystem::path& folder, const std::string& ore,
                                         std::shared_ptr<const std::map<std::string, int>> items);
    AppJob<UexMarketAnswer> uexMarketJob_;
    std::shared_ptr<const std::map<std::string, int>> uexMarketItems_;
    std::map<std::string, std::chrono::steady_clock::time_point> uexMarketAsked_;
    std::vector<std::string> uexRockOres_;     // the rock on view's ores of quality 900 or more
    void serviceUexMarket();
    // ...and, with the player's key, their own conversations there - so a
    // listing they are talking about opens at their thread - every two
    // minutes while the UEX tab is up
    AppJob<std::shared_ptr<UexThreads>> uexThreadsJob_;
    std::chrono::steady_clock::time_point uexThreadsAsked_{};
    bool uexThreadsEver_ = false;
    static std::shared_ptr<UexThreads> loadUexThreads(const std::string& key);
    // A report to UEX with the app token and the player's key, off the UI
    // thread: what UEX answered read into `sent` (answered, httpStatus, said,
    // user, keyTrouble, accountTrouble); the answer itself for the rest, its
    // `why` where the report did not get there
    static HttpAnswer postToUex(const std::string& url, const std::string& token, const std::string& key,
                                const std::string& body, UexSent& sent);
    static constexpr int UEX_MARKET_MINUTES = 10;
    static constexpr int UEX_MARKET_QUALITY = 900;
    static std::shared_ptr<UexDirectory> loadUexDirectory(const std::filesystem::path& folder);
    void askUexDirectory();          // UEX's lists, asked for off the UI thread where they are not in yet
    // ...`view`: whether a window lay over the game in it (Datarunner::viewOf)
    cv::Mat grabGamePicture(Datarunner::View* view = nullptr);
    void serviceUexReports();
    void readUexReported();
    void rememberUexReported(const std::string& key);
    void pushUexAccount();
    void uexAccountAction(int action, const std::string& text);
    std::string currentSystem_;   // "" until Game.log names one - see MinerGUI

    // UEX Datarunner (Datarunner.h), opt-in on its own: datarunner= in
    // region_config.txt is 0, or the Unix second the player turned it on.
    // While it is on and a key is in, the game's ScreenShots folder is
    // looked at every two seconds; a picture written since it was turned on
    // and since Bedrock started is read off the UI thread, and one that
    // shows a commodity terminal waits on the main window for the player.
    // Nothing goes but on their Send - unless they have switched on sending
    // without a click as well (datarunnerAuto_.on, datarunner_auto= in
    // region_config.txt, off until then): then Bedrock's own pages go by
    // themselves once final and sure.
    long long datarunnerSince_ = 0;
    // "Don't show next time" ticked under its introduction: the rail opens
    // the page without it (region_config.txt datarunnerintro=0)
    bool datarunnerIntroOff_ = false;
    long long datarunnerFrom_ = 0;                          // pictures older than this are not read
    std::filesystem::path datarunnerFolder_;                // the ScreenShots folder looked at
    std::set<std::string> datarunnerKnown_;                 // its pictures dealt with, by name
    struct DatarunnerGrowing {
        std::uintmax_t size = 0;
        std::chrono::steady_clock::time_point since{};
        cv::Mat own;   // Bedrock's picture of the game, taken when this one came (for one the game saved black)
    };
    std::map<std::string, DatarunnerGrowing> datarunnerGrowing_;   // new ones, until the game has written them
    std::deque<std::pair<std::filesystem::path, cv::Mat>> datarunnerToRead_;   // with Bedrock's own of the moment
    // A picture read that showed no terminal, for the foot of the main window
    // for a minute: "" none
    std::string datarunnerNote_;
    std::chrono::steady_clock::time_point datarunnerNoteAt_{};
    int datarunnerNoteRows_ = 0;   // ...the rows its "Sent to UEX" adds up
    std::chrono::steady_clock::time_point datarunnerLooked_{}, datarunnerPushed_{};
    std::unique_ptr<TextLineReader> datarunnerLines_;       // its own reader, used by one job at a time
    AppJob<std::shared_ptr<Datarunner::Shot>> datarunnerReadJob_;        // (after the reader: it goes first)
    std::vector<std::shared_ptr<Datarunner::Shot>> datarunnerShots_;     // waiting for the player, oldest first
    // ...the pages that went to UEX by themselves and left the list, without
    // their pictures: their rows still count among their list's, half an
    // hour (Datarunner::leaveIfOnUex)
    std::vector<std::shared_ptr<Datarunner::Shot>> datarunnerGone_;
    int datarunnerNextId_ = 1;
    // ...and at a commodity terminal without Print Screen (watchTerminal):
    // looks at the game while the log says one is in use, read with a reader
    // of their own
    std::unique_ptr<TextLineReader> terminalLines_;
    AppJob<std::shared_ptr<Datarunner::Shot>> terminalJob_;        // (after the reader: it goes first)
    std::chrono::steady_clock::time_point terminalLooked_{}, terminalSeen_{};
    long long terminalStartedFor_ = 0;      // the log's terminal line the looking began with, ms
    bool terminalLooking_ = false;
    std::shared_ptr<Datarunner::Shot> terminalLastLook_;   // the last look that saw a terminal, null none
    // ...the last one that did since the looking began, kept through looks
    // that missed it (terminalReading)
    std::shared_ptr<const Datarunner::Shot> terminalSeenLook_;
    int terminalReadingPushed_ = -1;        // terminalReadingShot as pushDatarunner last told the window
    // the rows the looks gave the player in the last half hour, whatever came
    // of them - sent, closed or thrown away, they are not offered again
    std::vector<std::shared_ptr<Datarunner::Shot>> terminalOffered_;
    // the lists the player sent or put away while at the terminal, shop and
    // side: read no more until he has left it (Datarunner::listDone)
    std::vector<std::pair<std::string, int>> terminalDone_;
    // the pages that go to UEX without a click: whether they may (its
    // switch, `on`), how many, what UEX said
    Datarunner::AutoSend datarunnerAuto_;
    // Send: one report of a picture - by the player's click, or for a page of
    // Bedrock's own that is final and sure without one (`automatic`)
    void sendDatarunner(Datarunner::Shot& shot, bool automatic);
    std::vector<Datarunner::Sent> datarunnerSent_;          // what went, out of uex\reported.txt
    // UEX's game versions, LIVE and PTU - a report says which it is of
    std::string uexVersions_[2];
    AppJob<std::pair<std::string, std::string>> uexVersionsJob_;
    std::chrono::steady_clock::time_point uexVersionsAsked_{};
    bool uexVersionsEver_ = false;
    // The pictures that wait for the player, at most Datarunner::KEPT: Bedrock's
    // own pages still being read or on their way to UEX by themselves do not
    // count - sure ones do while sending without a click is off
    // (Datarunner::waitingForPlayer)
    int datarunnerWaiting() const;
    // ...whether UEX takes reports from the key and the account as far as is
    // known: the pages that go without a click wait while it does not
    bool uexAccountFine() const { return !uexKey_.empty() && !uexKeyTrouble_ && uexAccountTrouble_.empty(); }
    void serviceDatarunner();
    bool watchScreenshots();
    bool watchTerminal();
    bool terminalReading() const;
    // ...and the picture of the list being read: its id, 0 none yet; -1 not reading
    int terminalReadingShot() const;
    // The picture Bedrock's looks at a shop's list go into: its own of that
    // list not sent yet, taken from `since` on (Unix seconds); null none
    std::shared_ptr<Datarunner::Shot> terminalPicture(const std::string& shop, int side, long long since) const;
    void pushDatarunner();
    // UEX's game version a picture is reported under: PTU's or LIVE's, "" not known yet
    const std::string& uexVersionOf(const Datarunner::Shot& shot) const;
    // The terminal the log saw fill last before a picture, within half an hour; null none
    const TradeBook::TerminalFill* fillFor(const Datarunner::Shot& shot) const;
    // A picture in datarunnerShots_ by its id; end() where none has it
    std::vector<std::shared_ptr<Datarunner::Shot>>::iterator shotById(int id);
    // The terminal's looking ended: its looks and the lists done with forgotten
    void stopTerminalLooking();
    void datarunnerAction(int action, int shot, int row, int value);
    void datarunnerAnswered(const UexSent& sent);
    // A sent report's picture, kept in debug\uex_sent for 30 days: where it
    // went, empty where it was not written
    std::filesystem::path keepSentPicture(const Datarunner::Shot& shot);

    std::atomic<bool> running_ = false;
    std::atomic<bool> scanRequested_ = false;
    std::atomic<bool> liveModeActive_ = false;
    // Live scan interval. Kept short because signatures can flash up for only
    // a moment (in-game bug), and a missed frame means a missed reading.
    int captureIntervalMs_ = 300;
    // What the scan is allowed to cost when nothing is coming back. A
    // scan is expensive - it takes most of a sixteen-core machine, and on
    // a smaller one it takes the lot. None of this ever STOPS the scan:
    // every judgement here about what the player is doing is a guess, and a
    // wrong guess has to cost time, never a reading. ease=0 in
    // region_config.txt turns it off.
    bool easeIdle_ = true;
    // How many Ctrl+Alt+S pictures to keep. Ten for a report; a few
    // hundred while a new cockpit's markers are being collected - seventy
    // of them at ten megabytes each is what a template set is built from,
    // and a cap of ten throws away all but the last handful.
    int snapshotKeep_ = 50;   // a tester's snapshots are the data that comes back
    int scanThreads_ = 0;           // 0 = worked out from the machine
    int effectiveIntervalMs() const;
    PaceScene paceScene() const;   // where the player is, for both scans (ScanPace.h)
    // Whether Star Citizen runs (its window, or else its process)...
    bool gameUp();
    // ...and is not minimised: the screen is read only then
    bool gameOnScreen();
    bool gameProcessUp();   // its process, looked for every two seconds at the most
    std::chrono::steady_clock::time_point gameProcessChecked_{};
    bool gameProcess_ = false;

    // Live mode: last recognized signature (to avoid duplicate updates)
    int lastRecognizedSignature_ = 0;
    std::chrono::steady_clock::time_point lastScanTime_;
    // One line of debug/scan_log.csv (logScan), set anew at each scan's
    // start (processScanWithGUI says why)
    struct ScanLogLine {
        // The duration of the scan being logged, set by the scan itself, split by
        // stage (grab, recorder, tracking, locator) so the log shows where the time
        // goes; the locator is usually most of it.
        double scanMs = 0.0;
        double captureMs = 0.0;   // the screen grab alone
        double recordMs = 0.0;    // handing the frame to ffmpeg
        double trackMs = 0.0;     // camera motion + following the lock
        double locateMs = 0.0;    // finding the marker in the picture
        double cpuMs = 0.0;       // the whole scan's processor time, every thread of the process (processCpuMs)
        // Where the marker that was read sat, against the aim box the player
        // marked. off_x/off_y is its centre against the box's centre; outside is
        // how far it reached past the box's edge, 0 while it is inside.
        //
        // The search area is the aim box plus trackmargin in every direction; this
        // column sizes that margin. 250 px for a 1440-line picture (defaultAimBox):
        // further out stand mostly the cockpit's own figures, read as signatures -
        // one value at one spot for minutes, such as 10,110 (Ouratite x3) low in a
        // fighter's canopy. 73 of 78 such readings stood more than 250 px out, and
        // real readings that far out mostly reappear nearer the box within half a
        // minute.
        int offX = 0, offY = 0, outside = 0;
        bool havePos = false;
        // Whether the pin under this reading only cleared the bar once the
        // comparison was allowed to slide. Such a reading is deliberately held
        // back until it repeats, and without this column the log shows the
        // holding back but never the reason for it.
        bool pinSlid = false;
        // How many candidates the locator handed the reader on this scan, and how
        // the best of them scored as a pin. Without these two a "no-read" line
        // says nothing about WHY: a marker on screen that no channel could cut
        // looks exactly like empty space.
        int found = 0;
        int bestPin = 0;
        const char* font = "";    // "panel" or "canopy": the set the accepted row was read against
        // What the second reader said on this scan - agrees, differs, doubts, reads,
        // none; "agreed before" when it was not asked again, "resting" when the idle
        // pace kept it from reading on its own, blank when it was not asked - and
        // what it cost (TextLineReader)
        std::string line;
        double lineMs = 0.0;
    };
    ScanLogLine scanLine_;
    // Appends one line per live scan to debug/scan_log.csv (ScanLoop.cpp)
    void logScan(int slot, const std::string& result, int value, double confidence, int agreement);
    int scanLogLines_ = 0;   // ...this run's: every 500th looks at the file's size and header first
    // The scan's own counts in this run: the ring of its captures (region_<n>, 40) and of the unread ones (unread_<n>,
    // 20), the wide sweep's beat (captureSignatureCandidates), and the two things done once - the region told on the
    // console, the settings and session.txt written at the first capture
    int debugCounter_ = 0;
    int unreadCounter_ = 0;
    int sweepTick_ = 0;
    bool regionShown_ = false;
    bool sessionNoted_ = false;
    // Recent readings, for the scan's consistency window - each with the
    // moment it was read, because six readings are not a length of time: a
    // scan that finds nothing puts nothing in the window, so through a quiet
    // stretch the six slots can span ten minutes.
    //
    // In a replayed scan log of ~3,600 readings, a confirmed reading found its
    // partner one second old half the time, and five seconds old at the 95th
    // percentile. The exceptions are the cockpit's own furniture. "111,000" is
    // the mining gauge - "0.00 SCU/S" with the gauge arc for a pin - and
    // "10,110" is the MOLE's right-hand display, whose
    // thin tick marks read as ones and zeroes beside an icon that passes for a
    // pin at 81 %. Both are table values, so two agreeing readings are enough
    // to show them; both turn up once a minute or so, far outside the aim box,
    // at 62-81 %. One of eleven 111,000s there was confirmed by a reading 32
    // seconds older.
    //
    // 20 seconds is the bar. In that log every confirmed reading whose partner
    // was older - and which was not read again a moment later anyway - was one
    // of these phantoms, bar a 7,200 whose two readings were 19 and 16 seconds
    // apart. A real marker sits on a rock the player is looking at; it comes
    // back in the same breath, not in the next minute.
    static constexpr int RECENT_SLOTS = 6;
    static constexpr double RECENT_SECONDS = 20.0;
    // `alone` marks a value only the second reader saw. The scan's fragment
    // rule may not lean on such a value: where that reader takes the pin
    // for a leading figure, every correct reading afterwards looks like a
    // fragment of its mistake and is rewritten into it - a 26,800 then
    // holds the display for twenty seconds over a marker that says 6,800.
    // `voice` says which reader read it on that look (see heardEnough)
    struct RecentRead {
        int value = 0;
        std::chrono::steady_clock::time_point when{};
        bool alone = false;
        SignatureVoice voice;
    };
    RecentRead recentReads_[RECENT_SLOTS];
    int recentPos_ = 0;
    double intervalMs_ = 0.0;     // what the scan waited before this one
    // When something was last found - anything at all, including a reading
    // that was held back. Set in logScan so no path can forget it.
    std::chrono::steady_clock::time_point lastFind_ = std::chrono::steady_clock::now();
    // The ship sat in (seatShip(): Game Telemetry, else the log), for the scan
    // log ("" when unknown), and as a name, for the notes (applyShip)
    std::string shipModel_;
    std::string shipLabel_;

    CaptureRegion signatureRegion_;
    // The aim box follows the game: derived from its viewport - the monitor
    // the game is drawn on, scaled to its size - unless the user typed one
    bool aimAuto_ = true;
    cv::Rect aimViewport_;           // the viewport the automatic box was made for
    // viewport height over the reader's reference height - see
    // GlyphReader::REFERENCE_VIEWPORT_HEIGHT; re-read before every scan
    double hudScale_ = 1.0;
    // region_config.txt: hudscale=100 leaves every picture as captured. On
    // 1440p footage shown at 1.5x (4K) and 0.75x (1080p) it read 164 / 94
    // frames right, against 153 / 78 with the locator brought to the
    // reference scale and 146 / 75 with locator and reader both. 0 follows
    // the picture (1.5 on 4K), another number forces that factor; both are
    // for measuring on a real 4K capture.
    int hudScalePercent_ = 100;
    // region_config.txt: uiscale=, the app's own zoom. 0 means the
    // window has never been told, so it keeps whatever it worked out
    // from the screen.
    int uiScalePercent_ = 0;
    std::string captureStats_;       // size and light of the first capture, for the notes
    bool snapshotPending_ = false;   // Ctrl+Alt+S arrived while a scan ran

    // Auto-tracking: with head tracking (Tobii) the marker is anchored to the
    // rock in 3D, so it slides across the screen as the view moves. Instead of
    // cropping fixed coordinates, search a generous area around the configured
    // region and follow the label itself.
    std::atomic<bool> autoTrack_ = true;
    int trackMargin_ = 250;          // how far around the region to search, px (see defaultAimBox)
    cv::Rect lastLabelRect_;         // last located label, virtual screen coords
    bool hasLastLabel_ = false;
    // Scans since the locked marker was last confirmed. The lock survives a
    // run of them instead of being dropped by the first empty frame.
    int lockMisses_ = 0;
    // The marker as it last read. Holding a rectangle only helps while the
    // marker stays inside it, and it does not: the label is anchored to a rock
    // in 3D, so looking around slides it across the screen. Matching this
    // picture inside the search window drags the lock along with it, through
    // the runs of frames where the value itself cannot be read.
    cv::Mat lockPatch_;
    // Scans the lock has been carried by picture matching alone, without a
    // reading confirming it, and whether the last match failed
    int followOnly_ = 0;
    bool followMissed_ = false;
    int lockLost_ = 0;               // scans in a row the follow found it nowhere - see LOCK_LOST_AFTER
    bool followedNow_ = false;       // this scan's follow found the marker: the locator may look near it only
    // The previous scan of the allowed area, greyscale, for measuring how far
    // the view turned between two scans
    cv::Mat previousView_;
    // Detecting a lock that has settled on cockpit furniture: the same value
    // at the same pixel, scan after scan
    int stuckValue_ = 0;
    cv::Rect stuckRect_;
    int stuckCount_ = 0;
    cv::Rect blacklistRect_;    // ignored while blacklistLeft_ counts down
    int blacklistLeft_ = 0;
    bool lastScanTracked_ = false;   // was the last capture taken from a found label?

    // ---- the label under the game's signal marker (MarkerLabel.h) ----
    // region_config.txt marker_label=0 turns it off
    bool markerLabelOn_ = LabelSetting::DEFAULT_ON;
    // (Windows: MarkerLabelWindow.h; Linux, for a game read through X11: MarkerLabelX11.h)
    std::unique_ptr<MarkerLabelWindow> markerLabel_;   // made with the first reading it is for
    std::optional<MarkerLabel::Words> markerLabelWords_;   // what its picture says
    bool markerLabelWanted_ = false;   // ...for an ore the list wants: the red rim
    bool markerLabelRim_ = false;      // ...the rim lit in it
    unsigned markerLabelDpi_ = 0;      // ...painted for this DPI of the game's monitor
    int markerLabelValue_ = 0;         // the value it was put up for
    // MarkerLabelService.cpp: an accepted reading of `value` - its candidate's
    // screen rect, the crop, the plate the reader found in it and the row it
    // read the figures from (empty: not known)
    void markerLabelSighted(int value, const cv::Rect& takenFrom, const cv::Mat& crop, const cv::Rect& plateInCrop,
                            const cv::Rect& digitsInCrop);
    bool markerLabelAllowed() const;
    void paintMarkerLabel(bool rim, unsigned dpi);
    // ...and each round of the main loop: up or down, the rim on the beat
    void tendMarkerLabel();
    // MarkerLabelService.cpp: the signature on show goes with its marker
    // (ShownSignature.h), looked at with tendMarkerLabel each round
    void tendShownSignature();
    // when the scan last read the value on show; none for a typed value
    std::optional<std::chrono::steady_clock::time_point> signatureReadAt_;

    // Overlay window for visualizing the capture region
    HWND overlayHwnd_ = nullptr;
    // The cyan frame on screen, off by default: the box is worked out from
    // the game window, so there is nothing to drag into place, and a frame
    // that only shows while LIVE is off tells the player nothing.
    // overlay=1 in region_config.txt brings it back for a look.
    bool overlayEnabled_ = false;
    void createOverlayWindow(HINSTANCE hInstance);
    void updateOverlayPosition();
    void destroyOverlay();
    static LRESULT CALLBACK OverlayProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    // Persisting the capture region
    void saveRegionConfig();
    void loadRegionConfig();
    // The "what's new" card, once per version - see the definition for why
    // a first-ever run is not an update
    void maybeShowWhatsNew();
public:
    // ...and what it puts up, from the version last seen ("" for none) and
    // this one: nothing, the card, the news window (2.5 and 2.0), 2.6.7's
    // thank-you, or 3.0's tour
    enum class WhatsNew { Nothing, Card, News, Thanks, Tour };
    static WhatsNew whatsNewAfter(const std::string& seen, const std::string& version, bool firstEverRun);
    // What a start brings up by itself: what's new since the version last seen (whatsNewAfter) and Bedrock explained
    // where this install has not had it open yet (`explainedShown`, region_config.txt's explained_shown=) - a new
    // install and an update alike, whatever version came before (his word 22 Dec 2026: "mit der naechsten
    // installation soll das bitte allen angezeigt werden"). One after the other: the tour waits for what's new to be
    // closed (MinerGUI::nextStartCard).
    struct StartShows {
        WhatsNew whatsNew = WhatsNew::Nothing;
        bool explained = false;
    };
    static StartShows startShows(const std::string& seen, const std::string& version, bool firstEverRun,
                                 bool explainedShown);
private:
    // Game.log: what the user pinned, else the running game's own folder,
    // else the folder the launcher last started from; empty when none
    std::filesystem::path locateGameLog() const;
    void followGameLog();            // ...hands it to the library, and keeps it for the next start
    void pollLibrary();              // a step of log reading, now and then
    void pushLibrary();              // hands the window what is owned
    void pushRanks();                // ...and the player's rank with each outfit
    void pushContracts();            // ...and the contracts of the moment
    void applyGadget();              // a gadget stuck on a rock, or taken off it
    void serviceGameTexts();         // starts an owed write, collects a finished one
    void gameTextsChosen();          // either box changed: the file written anew, or taken away
    void serviceLanguageFiles();     // looks for the words of the game's log and its scan panel in another language
    void serviceUex();               // asks UEX while the Ore Finder, plugins or Wallet want prices; collects them

public:
    // Callback for overlay movement (called from OverlayProc)
    void onOverlayMoved(int x, int y, int w, int h);
    // A refinery job read off the REFINEMENT CENTER - the terminal reader
    // hands each one over once it has its method, cost, time and every
    // ore's quantity and yield: reported to the player's UEX account when
    // they have opted in, once a job
    void reportRefineryJob(const UexRefineryJob& job);

private:
    // Domain knowledge for the OCR consensus vote: repair misread digits
    // against the signature table and reward exact hits
    OCREngine::ReadingPolicy readingPolicy();

    // One possible signature label: the cropped image and where it came from
    struct LabelCandidate {
        cv::Mat image;
        cv::Rect screenRect;
        cv::Rect row;   // the digit row inside `image` as the locator saw it; empty if unknown
        // The picture `image` was cut from, and where its corner sat in it -
        // shared, not copied. The second reader cuts its line from here, so
        // the room around the digits does not stop at the candidate's edge.
        cv::Mat source;
        cv::Point origin;
        std::shared_ptr<const ProbedCrop> probed;   // the locator's probe of `image`, for the reader (takeProbed); or null
    };

    // Grabs everything that could be the signature label, best guess first.
    // Other warm HUD elements can look like markers, so the scan tries them
    // in order and keeps the one that actually reads as a table value.
    std::vector<LabelCandidate> captureSignatureCandidates(int maxCandidates = 3);

    // Grabs the image the OCR should read: either the located signature label
    // (auto-tracking) or the configured region. outScreenRect receives where
    // it was taken from, in virtual screen coordinates.
    cv::Mat captureSignatureImage(cv::Rect* outScreenRect = nullptr);

    // Switches live scanning (and with it the rolling recording) on or off.
    // Shared by the LIVE button and by the restart that resumes the previous
    // state, so the two can never drift apart.
    void applyLiveMode(bool active);

    // Copies the rolling recording aside so the ring cannot overwrite it.
    // Bound to a global hotkey: a missed reading is only ever noticed while
    // playing, and by the time it has been reported the clips holding it are
    // long gone.
    void keepRecording();
    // The rolling record started: the area the scan looks at, at its pace
    bool startRecorder();

    // Sets the reader's HUD scale from the picture the game is drawn in:
    // its window when it is running, the monitor under the aim box until
    // then. True when it changed.
    bool refreshHudScale();

    // Ctrl+Alt+S: the game picture as it is captured, with a note of
    // everything the scan works from, to debug/snapshot_*.png|txt - the
    // material for a report of "it reads nothing here". snapshotKeep_ at most.
    void requestSnapshot();
    void saveSnapshot();
    // ...one asked for while a scan ran (snapshotPending_), taken by the next round
    void takeSnapshotAsked();

    // debug/session.txt: what this run works with (screen, viewport, aim
    // box, scale, capture path). One file, rewritten, never growing.
    void writeSessionInfo();
    // ...written with the settings at the first round of the run, and again with a line when the capture path
    // changed (noteCapturePath)
    void noteSession();
    void describeSetup(std::ostream& out) const;
    // A copy of region_config.txt in debug/, so that folder alone is the
    // whole report: settings, session, log and snapshots in one go
    void mirrorConfigToDebug() const;
    void noteCapture(const cv::Mat& image);
    // The scan's capture path changing during the run - GDI while the
    // duplication is refused (DuplicationRetry.h), duplication again after
    // it - a line with the time for session.txt; true when one was added.
    // The last CAPTURE_CHANGES_KEPT lines are kept, the count of all with them.
    bool noteCapturePath();
    static constexpr size_t CAPTURE_CHANGES_KEPT = 20;
    std::string capturePath_;                  // the path the last noted scan took
    std::vector<std::string> capturePathChanges_;
    int capturePathChangeCount_ = 0;

    // The hard boundary the scan may never look outside: the region the user
    // marked, grown by the tracking margin, clipped to the game picture.
    cv::Rect allowedArea() const;

    // How far the view turned since the last scan, in pixels, measured from
    // the picture itself. Moves the lock with it.
    void trackCameraMotion(const cv::Mat& view);

    // Moves the lock onto wherever the marker has drifted to, by matching the
    // last picture of it inside the freshly captured search window. Called
    // when a scan read nothing: the plate is usually still on screen and the
    // view has only turned.
    void followLockedMarker(const cv::Mat& searchImage, const CaptureRegion& search);
    // The marker's lock taken on `onScreen` (virtual screen coordinates) with
    // this picture of it, copied - and let go. Both set lockMisses_,
    // followOnly_, followMissed_ and lockLost_ back, so a lock never starts
    // with the counts of the one before it.
    void takeLock(const cv::Rect& onScreen, const cv::Mat& patch);
    void dropLock();

    // A key typed into the console, in either loop
    void consoleKey(int key);
    // runWithGUI's wiring of the window, before it shows
    void wireWindow(HINSTANCE hInstance);

    // Processes a single scan cycle (console mode)
    void processScan();

    // Live mode scan (quiet, only reports changes)
    void processScanLive();

    // A round of the live or a single scan: the rock's look, then the signature scan - in the live scan only where
    // it is wanted (`signatures`, signatureScanLooks); a scan asked for always reads
    void processScanWithGUI(bool signatures = true);

    // Prints the results to the console
    void displayResults(const std::vector<AnalysisResult>& results, int scannedValue);

    // Compact one-line output for live mode
    void displayResultsCompact(const std::vector<AnalysisResult>& results, int scannedValue);
};

} // namespace SCMiner
