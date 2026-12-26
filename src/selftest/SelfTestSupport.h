// The self-test's shared part: the headers of the old src/SelfTest.cpp in their
// order, the helpers more than one area calls (check, testPicture and the ones
// declared with them) and the areas in the order runSelfTest calls them. No
// checks here.
#pragma once

#include "DevSwitch.h"
#include "Application.h"
#include "AppPaths.h"
#include "BlueprintLibrary.h"
#include "ColourScheme.h"
#include "CraftingData.h"
#include "CraftQuality.h"
#include "CraftedOnly.h"
#include "DataBackup.h"
#include "DevTools.h"
#include "EmbeddedData.h"
#include "GamePlaces.h"
#include "GameFiles.h"
#include "GameTextMarks.h"
#include "GameTexts.h"
#include "LaserRange.h"
#include "HudEvidence.h"
#include "ToneMap.h"
#include "LoadoutReader.h"
#include "MiningHardware.h"
#include "P4kReader.h"
#include "GameState.h"
#include "MiningLocations.h"
#include "OrePlaces.h"
#include "NoteBook.h"
#include "OCREngine.h"
#include "PanelFive.h"
#include "PanelFiveShapes.h"
#include "PanelKeep.h"
#include "PanelShapes.h"
#include "PhoneServer.h"
#include "Plugins.h"
#include "PluginHost.h"
#include "RefineryData.h"
#include "RefiningData.h"
#include "ScanPanel.h"
#include "RockContents.h"
#include "RockScans.h"
#include "Feedback.h"
#include "DebugZip.h"
#include "TextField.h"
#include "RefineryTerminal.h"
#include "RefineryOrders.h"
#include "TradeBook.h"
#include "TextLineReader.h"
#include "MiniJson.h"
#include "RefineryShare.h"
#include "CommodityTerminal.h"
#include "Datarunner.h"
#include "UexPrices.h"
#include "HaloRoute.h"
#include "WhereToBuy.h"
#include "UexReports.h"
#include "UexMarket.h"
#include "Updater.h"
#include "resource.h"
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
#include "SessionRecorder.h"
#endif

#include <zstd.h>
#include <opencv2/opencv.hpp>
#ifdef _WIN32
#include <dwmapi.h>   // DWMWA_TRANSITIONS_FORCEDISABLED, for the minimised game's stand-in
#endif

// rpcndr.h, pulled in by <windows.h>, defines a "small" macro, and one of
// the checks below names a rock that.
#ifdef small
#undef small
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <tuple>
#include <chrono>
#include <cmath>
#include <cstring>
#include <ctime>
#include <memory>
#include <mutex>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace selftest_detail {

bool check(bool condition, const std::string& label);
cv::Mat testPicture(const std::string& underTests, const wchar_t* resource);
// A picture under tests/ beside the build (up to three folders up from where the
// self-test runs); empty where there is none, as in a release folder.
cv::Mat besideBuild(const std::string& underTests);
// A laser or a module by its full name as the game writes it (the HUD checks
// use these); null where there is none of that name
const SCMiner::MiningLaser* laserNamed(const char* name);
const SCMiner::MiningModule* moduleNamed(const char* name);
// A blueprint's row in CRAFT_BLUEPRINTS by its name as the table spells it, -1
// where there is none
int blueprintRow(const char* name);
// The ids among `ids` that no generated table has - lasers, modules, gadgets,
// ships -, joined by ", "; "" where all are there. A check that names table
// entries asks this first and fails once, naming them, instead of following
// a null after a data update renamed one.
std::string notInTables(std::initializer_list<const char*> ids);

// Game.log's lines as the game writes them, for the checks that feed a made-up
// log: what differs between the checks is a parameter, the rest is the game's.
namespace gamelog {
// a line's time stamp, "<2026-08-27T22:00:00.000Z> "
std::string at(const char* day, const char* time);
// the notification of a blueprint received
std::string receivedBlueprint(const char* name);
// the objective marker that names a mission's generator and contract
std::string objectiveMarker(const std::string& mission, const std::string& generator, const std::string& contract,
                            const char* definitionId = "00000000-0000-0000-0000-000000000000",
                            const char* tail = "objectiveId [x]");
// a contract's notification ("Accepted", "Complete", ...) with its mission id
std::string contractNote(const char* kind, const std::string& title, const std::string& mission);
// a line fed to a game state as the app feeds it: applied where it is an event
void feed(SCMiner::GameState& state, const std::string& line);
}  // namespace gamelog
// A cut put back where it was on a black screen of the given size, its top
// left at x,y: the stage the reader checks look at. An empty cut leaves the
// screen black.
cv::Mat onBlackScreen(const cv::Mat& cut, int x, int y, cv::Size screen = cv::Size(5120, 1440));

// A game install's two channels under `root`: LIVE and PTU, each with its Bin64
// and a Game.log that names its channel ("<LIVE>", "<PTU>"); the exes are
// where the game keeps them, not written
struct TwoChannels {
    std::filesystem::path liveLog, ptuLog, liveExe, ptuExe;
};
TwoChannels twoChannels(const std::filesystem::path& root);

// A file's bytes, written whole with the folders above it made first, and read
// back whole ("" where there is none): the bytes as they are, no line end
// translated. Both leave the file closed - one held open keeps Windows from
// deleting it, and the check's folder with it.
void writeFile(const std::filesystem::path& file, const std::string& bytes);
std::string readFile(const std::filesystem::path& file);

// A local time as Unix seconds, whatever the run's time zone and summer time
// (mktime with tm_isdst -1): the moments the game's log names and the wallet's
// days are checked with
long long localSeconds(int year, int month, int day, int hour, int minute = 0, int second = 0);

// A box's line in region_config.txt round the file: `lines` written as the app
// writes the file (text mode, std::endl), then read back line by line as the
// app reads it, through `read`; how many lines `read` took, `on` as they left it
int readBackConfig(const std::filesystem::path& file, const std::vector<std::string>& lines,
                   const std::function<bool(const std::string&, bool&)>& read, bool& on);

// A check's own folder under the temp dir, bedrock_selftest_<name>: emptied
// when this is made (a run that ended early may have left it) and removed when
// its block ends. Not created - the check or what it tests makes it, and one
// check wants to see that none appears.
class TempFolder {
public:
    // name: the part after bedrock_selftest_ (a name that starts with it is
    // taken as it is)
    explicit TempFolder(const std::string& name);
    ~TempFolder();
    TempFolder(const TempFolder&) = delete;
    TempFolder& operator=(const TempFolder&) = delete;
    const std::filesystem::path& path() const { return path_; }
    // ...made, where it is not there yet; one that cannot be made fails the
    // check's own reads, not the run
    const std::filesystem::path& made() const;

private:
    std::filesystem::path path_;
};
// Where TempFolder puts its folders: the temp dir the system gives, or - where
// it gives an error, with a path or without - bedrock_selftest_tmp in the
// working directory, so that a bare name there is never emptied
std::filesystem::path tempFolderBase(const std::filesystem::path& temp, const std::error_code& error);

// The panel readers' switches as a check found them (ScanPanel.h: the Hyun,
// tone mapping). A check that sets one makes this first, and both are put back
// when its block ends - to what they were, which BEDROCK_PANEL_HYUN and its
// like may have set, not to a default. The search's throttle has no getter:
// its two calls stay with the check.
struct PanelSwitches {
    PanelSwitches();
    ~PanelSwitches();
    PanelSwitches(const PanelSwitches&) = delete;
    PanelSwitches& operator=(const PanelSwitches&) = delete;

private:
    bool hyun_;
    bool toneMapped_;
};

// The data folder (AppPaths::useDataFolder) in a folder of the check's own
// while its block runs, and back to the default when the block ends, however
// it ends. The default, not an earlier choice: AppPaths has no getter for it.
struct DataFolder {
    explicit DataFolder(const std::filesystem::path& folder);
    ~DataFolder();
    DataFolder(const DataFolder&) = delete;
    DataFolder& operator=(const DataFolder&) = delete;
};

// The fits generation (setFitsGeneration) a check asks for while its block
// runs, and back to what it was when the block ends
struct FitsGeneration {
    explicit FitsGeneration(int generation);
    ~FitsGeneration();
    FitsGeneration(const FitsGeneration&) = delete;
    FitsGeneration& operator=(const FitsGeneration&) = delete;

private:
    int before_;
};

#ifdef _WIN32
// GDI+ for one check: started, and shut down once the check's own GDI+
// objects are gone (made after it)
struct GdiplusRun {
    ULONG_PTR token = 0;
    bool started = false;
    GdiplusRun();
    ~GdiplusRun();
    GdiplusRun(const GdiplusRun&) = delete;
    GdiplusRun& operator=(const GdiplusRun&) = delete;
};
#endif

// Each area runs in a stack frame of its own, and the largest come near the 1 MB
// main stack: a check that makes big objects (pictures, readers, steadiers) makes
// them inside an immediately called lambda, `[&] { ... }();`.
// The areas, in the order runSelfTest calls them (src/selftest/<area>Checks.cpp)
void checkDecimalPoint(bool& allPassed);   // LangChecks.cpp
void checkBlueprintLog(bool& allPassed);
// OrdersAndScansChecks.cpp:
void checkOrdersAndRockScans(bool& allPassed);
void checkFeedbackMessage(bool& allPassed);
void checkPanelPictures(bool& allPassed);
void checkDebugZip(bool& allPassed);
void checkTypedFields(bool& allPassed);
void checkGadgetOnRock(bool& allPassed);
void checkRockContents(bool& allPassed);
void checkRefineryTerminal(bool& allPassed);
void checkFabricatorKiosk(bool& allPassed);
void checkFabricatorNeighbours(bool& allPassed);
void checkCompositionList(bool& allPassed);
void checkTradeBook(bool& allPassed);
void checkUexPrices(bool& allPassed);
void checkGearShops(bool& allPassed);
void checkShopSearch(bool& allPassed);
void checkHaloRoute(bool& allPassed);
void checkUexReports(bool& allPassed);
void checkDatarunnerCard(bool& allPassed);
void checkDatarunnerReport(bool& allPassed);
void checkDatarunnerPage(bool& allPassed);
void checkUexMarket(bool& allPassed);
void checkGameTexts(bool& allPassed);
void checkNotebookNames(bool& allPassed);
void checkColours(bool& allPassed);
void checkSecondReader(bool& allPassed);
void checkBackup(bool& allPassed);
void checkCraftingCards(bool& allPassed);
void checkNotes(bool& allPassed);
void checkNotesLook(bool& allPassed);
void checkKeyCardSentences(bool& allPassed);   // the keys card's caps in sentences (GuiChecks.cpp)
void checkOverlayInCaptures(bool& allPassed);
// the overlay dragged across the border of two screens of different scale (OverlayScreens.h; GuiChecks.cpp)
void checkOverlayScreens(bool& allPassed);
void checkOverlayScreensKeptSide(bool& allPassed);   // ...with the strip's side kept where it was docked by hand
void checkOverlayStripWindowScreens(bool& allPassed);   // ...with the strip in a window of its own
void checkOverlayWideScreens(bool& allPassed);          // ...and from a 4K screen to a wide one
void checkBlueprintsSubtitle(bool& allPassed);
void checkTranslateLink(bool& allPassed);
void checkAnalyzer(bool& allPassed, SCMiner::SignatureAnalyzer& analyzer);
void checkOtherMonitors(bool& allPassed);
void checkShipOffLog(bool& allPassed);
void checkGameLogPlaces(bool& allPassed);
void checkGameLogOffProc(bool& allPassed);
void checkGenerationOffHead(bool& allPassed);
void checkPlacesOffLog(bool& allPassed);
void checkRockPlace(bool& allPassed);
void checkShipFits(bool& allPassed);
void checkHudLoadout(bool& allPassed);
void checkLaserRange(bool& allPassed);
void checkOreNames(bool& allPassed);
void checkRockViewHold(bool& allPassed);
// the line reader's reading ahead (TextLineReader::expectRows; ReadAheadChecks.cpp)
void checkReadAhead(bool& allPassed);
// the plain tally of a 5.0 look's reads (FiveTally.h; FiveTallyChecks.cpp)
void checkFiveTally(bool& allPassed);
// a rock's figures as mined, on the tally's gives (FiveAsMined.h; FiveAsMinedChecks.cpp)
void checkFiveAsMined(bool& allPassed);
// the plain rule of a 5.0 list in the tally's stretch (FiveListRule.h; FiveListRuleChecks.cpp)
void checkFiveListRule(bool& allPassed);
// ...its list to the rock scans' record, and Beryl's two rows of quality values (FiveListRuleChecks.cpp)
void checkFiveListToRecord(bool& allPassed);
void checkBerylRows(bool& allPassed);
// Bedrock's own inference engine on the three nets the program carries (src/net/; NetChecks.cpp)
void checkNet(bool& allPassed);
// what a look for the 5.0 panel does to spare the processor, against the plain way (LookCostChecks.cpp)
void checkLookCost(bool& allPassed);
void checkBreakModel(bool& allPassed);
void checkFivePanel(bool& allPassed);
void checkQualitySlider(bool& allPassed);
void checkMissionBook(bool& allPassed);
void checkGrindRowWords(bool& allPassed);   // BlueprintChecks.cpp
void checkComponentGroups(bool& allPassed);
void checkBlueprintList(bool& allPassed);
void checkBlueprintRecipe(bool& allPassed);
void checkSignaturesInSpace(bool& allPassed);
void checkNyxSignatures(bool& allPassed);
void checkCaptureMasking(bool& allPassed);
// ...no window of Bedrock's own taken for the game on Linux (LinuxCapture::ownWindow; no checks on Windows)
void checkLinuxCaptureOwnWindows(bool& allPassed);
void checkSignatureRepairs(bool& allPassed, SCMiner::SignatureAnalyzer& analyzer);
void checkOcr(bool& allPassed);
void checkSignatureTable(bool& allPassed, SCMiner::SignatureAnalyzer& analyzer);
// the signature scan's own loops against what they stand for (MaskParts.h, GlyphLanes.h; ScanKernelChecks.cpp)
void checkScanKernels(bool& allPassed);
void checkLabelLocator(bool& allPassed);
void checkMarkerLabel(bool& allPassed);
void checkMarkerLabelWindowShare(bool& allPassed);
void checkShownSignature(bool& allPassed);
// the pace of the signature scan and the panel search by ship (ScanPace.h)
void checkScanPace(bool& allPassed);
void checkReportAndWhereToFind(bool& allPassed, SCMiner::SignatureAnalyzer& analyzer);
void checkOreFinderPage(bool& allPassed);
void checkRefineryTables(bool& allPassed);
void checkRefineryWindow(bool& allPassed);
void checkPhone(bool& allPassed);
void checkHdrToneCurve(bool& allPassed);
void checkDuplicationRetry(bool& allPassed);
void checkPlugins(bool& allPassed);
void checkGameSettingsFiles(bool& allPassed);
void checkGameTelemetry(bool& allPassed);
void checkLauncherStart(bool& allPassed);
void checkLanguageChoice(bool& allPassed);
void checkWindowSize(bool& allPassed);
void checkSettingsPanels(bool& allPassed);
void checkPageScroll(bool& allPassed);
void checkMarkerLabelTick(bool& allPassed);
void checkTelemetryFeed(bool& allPassed);
void checkWallet(bool& allPassed);
void checkWalletChannels(bool& allPassed);
void checkWalletLog(bool& allPassed);
void checkTelemetrySeat(bool& allPassed);
void checkWalletKinds(bool& allPassed);
void checkWalletPeriods(bool& allPassed);
void checkWalletLabels(bool& allPassed);
void checkWalletSplitCarriesLabels(bool& allPassed);
void checkWalletActivity(bool& allPassed);
void checkWalletSplit(bool& allPassed);
void checkWalletSaleLiveOnly(bool& allPassed);
void checkWalletGoal(bool& allPassed);
void checkWalletWholeLines(bool& allPassed);
void checkWalletEsc(bool& allPassed);
void checkWalletCockpit(bool& allPassed);
void checkWalletSaleFetch(bool& allPassed);
void checkRailOrder(bool& allPassed);
void checkGuiLeavesGdiplus(bool& allPassed);   // a window never opened ends no GDI+ (runSelfTest calls it first)
void checkCargoPack(bool& allPassed);
void checkSessionRecording(bool& allPassed);
void checkCursorLog(bool& allPassed);
void checkTypedCaret(bool& allPassed);
void checkHalfPixelType(bool& allPassed);
void checkOverlayHalfPixelType(bool& allPassed);
void checkFormatNumber(bool& allPassed);
void checkStateColumn(bool& allPassed);
void checkWhatsNewPanels(bool& allPassed);   // the What's New card
void checkTourLinks(bool& allPassed);
void checkExplainedTour(bool& allPassed);   // Bedrock explained's pictures
void checkExplainedAtStart(bool& allPassed);   // ...and when it comes up by itself
void checkExplainedLanguageFile(bool& allPassed);   // ...and its page's offer of Bedrock's language file
void checkSystemWideKeys(bool& allPassed);
void checkToolWindowKeys(bool& allPassed);
void checkMainWindowKeys(bool& allPassed);
void checkWaylandWindows(bool& allPassed);
void checkCoreHelpers(bool& allPassed);
// OverlayStripChecks.cpp: the overlay's strip of Bedrock's windows (OverlayStrip.h)
void checkOverlayStrip(bool& allPassed);
// ...and the overlay on Linux as on Windows (LinuxWindows.h; no checks on Windows)
void checkLinuxOverlay(bool& allPassed);
// ...its drag kept under the pointer off the GUI thread while the GUI is behind (no checks on Windows)
void checkLinuxDragFollow(bool& allPassed);
void checkOverlayStripWindow(bool& allPassed);
void checkOverlayStripWallet(bool& allPassed);   // the Wallet on the strip, its six icons whole in its window
void checkOverlayStripDock(bool& allPassed);     // a moved strip let go at the card's side docks there again
void checkOverlayStripKeptSide(bool& allPassed); // ...and keeps that side while it fits there, across a restart
void checkOverlayStripBack(bool& allPassed);     // ...back as if never docked by a double click on its grip
// AppChecks.cpp: the app's shared helpers (src/app)
void checkAppServices(bool& allPassed);
// CommunityChecks.cpp: the Community page's core (Crews.h)
void checkCommunity(bool& allPassed);
void checkCommunityPanels(bool& allPassed);
// DiscordLinkChecks.cpp: the Discord link's core (DiscordLink.h)
void checkDiscordLink(bool& allPassed);
// TargetPingChecks.cpp: the ping for a target ore (TargetPing.h)
void checkTargetPing(bool& allPassed);
// LangChecks.cpp: the language in use, line breaks and faces (and, first of all
// the areas, figures with a decimal point whatever the system's language)
void checkLanguage(bool& allPassed);
void checkLineBreaks(bool& allPassed);
void checkLanguageFaces(bool& allPassed);
// language files from the server (LangFeed.h)
void checkLanguageFeed(bool& allPassed);
// CockpitChecks.cpp: the Cockpit kit (src/gui/Cockpit.h)
void checkCockpitIcons(bool& allPassed);
void checkCockpitWords(bool& allPassed);
void checkCockpitColours(bool& allPassed);
void checkCockpitDrawing(bool& allPassed);

}  // namespace selftest_detail

// seen as the anonymous namespace of the old src/SelfTest.cpp was
using namespace selftest_detail;
