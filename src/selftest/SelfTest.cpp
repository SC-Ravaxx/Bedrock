// The self-test: what the program checks about itself, on both platforms.
//
// The Linux and Windows builds run the same checks: bedrock --selftest,
// Bedrock.exe --selftest. The pictures it reads come out of the program on
// both sides (EmbeddedData); beside a build, the ones under tests/ are taken
// instead.
//
// This file is the runner: runSelfTest calls the areas of src/selftest/ in
// their order, each with a stack frame of its own (SelfTestSupport.h lists them).
#include "SelfTest.h"

#include "SelfTestSupport.h"

#include "Lang.h"

namespace {

// The switches an area may set for its checks and has to put back (DataFolder,
// FitsGeneration, PanelSwitches): one left changed changes every area after it
struct Switches {
    std::filesystem::path data;
    int fits = 0;
    bool hyun = false, toneMapped = false;
};

Switches switchesNow() {
    return {SCMiner::AppPaths::data(), SCMiner::fitsGeneration(), SCMiner::panelHyun(), SCMiner::panelToneMapped()};
}

// the switches `now` has other than `was`, named; "" where none
std::string changedSwitches(const Switches& was, const Switches& now) {
    std::string names;
    const auto name = [&names](bool changed, const char* what) {
        if (changed) names += (names.empty() ? "" : ", ") + std::string(what);
    };
    name(was.data != now.data, "the data folder");
    name(was.fits != now.fits, "the fits generation");
    name(was.hyun != now.hyun, "the Hyun");
    name(was.toneMapped != now.toneMapped, "tone mapping");
    return names;
}

}  // namespace

int runSelfTest() {
    std::cout << "\n=== Bedrock self-test ===\n" << std::endl;
    bool allPassed = true;
    // (developer builds: BEDROCK_LANG=pseudo runs every check with the texts marked)
    SCMiner::Lang::fromEnvironment();
    const Switches atStart = switchesNow();
#ifdef _WIN32
    // one GDI+ under every check's own: the faces text is set in are found once and kept (GuiInternal.cpp), and one
    // kept from a GDI+ that is gone is no face for the next check
    const GdiplusRun gdiplus;
#endif

    checkGuiLeavesGdiplus(allPassed);   // (first: before a face is kept, see the check)
    checkDecimalPoint(allPassed);
    checkBlueprintLog(allPassed);
    checkOrdersAndRockScans(allPassed);
    checkFeedbackMessage(allPassed);
    checkPanelPictures(allPassed);
    checkDebugZip(allPassed);
    checkTypedFields(allPassed);
    checkGadgetOnRock(allPassed);
    checkRockContents(allPassed);
    checkRefineryTerminal(allPassed);
    checkFabricatorKiosk(allPassed);
    checkFabricatorNeighbours(allPassed);
    checkCompositionList(allPassed);
    checkTradeBook(allPassed);
    checkUexPrices(allPassed);
    checkGearShops(allPassed);
    checkShopSearch(allPassed);
    checkHaloRoute(allPassed);
    checkUexReports(allPassed);
    checkDatarunnerCard(allPassed);
    checkDatarunnerReport(allPassed);
    checkDatarunnerPage(allPassed);
    checkUexMarket(allPassed);
    checkGameTexts(allPassed);
    checkNotebookNames(allPassed);
    checkColours(allPassed);
    checkSecondReader(allPassed);
    checkBackup(allPassed);
    checkCraftingCards(allPassed);
    checkNotes(allPassed);
    checkNotesLook(allPassed);
    checkKeyCardSentences(allPassed);
    checkOverlayInCaptures(allPassed);
    checkOverlayScreens(allPassed);
    checkOverlayScreensKeptSide(allPassed);
    checkOverlayStripWindowScreens(allPassed);
    checkOverlayWideScreens(allPassed);
    checkOverlayStrip(allPassed);
    checkLinuxOverlay(allPassed);
    checkLinuxDragFollow(allPassed);
    checkOverlayStripWindow(allPassed);
    checkOverlayStripWallet(allPassed);
    checkOverlayStripDock(allPassed);
    checkOverlayStripKeptSide(allPassed);
    checkOverlayStripBack(allPassed);
    checkBlueprintsSubtitle(allPassed);
    // --- Analyzer ---
    SCMiner::SignatureAnalyzer analyzer;
    checkAnalyzer(allPassed, analyzer);
    checkOtherMonitors(allPassed);
    checkShipOffLog(allPassed);
    checkGameLogPlaces(allPassed);
    checkGameLogOffProc(allPassed);
    checkGenerationOffHead(allPassed);
    checkPlacesOffLog(allPassed);
    checkRockPlace(allPassed);
    checkShipFits(allPassed);
    checkHudLoadout(allPassed);
    checkLaserRange(allPassed);
    checkOreNames(allPassed);
    checkRockViewHold(allPassed);
    checkReadAhead(allPassed);
    checkFiveTally(allPassed);
    checkFiveAsMined(allPassed);
    checkFiveListRule(allPassed);
    checkFiveListToRecord(allPassed);
    checkBerylRows(allPassed);
    checkNet(allPassed);
    checkLookCost(allPassed);
    checkBreakModel(allPassed);
    checkFivePanel(allPassed);
    checkQualitySlider(allPassed);
    checkMissionBook(allPassed);
    checkGrindRowWords(allPassed);
    checkComponentGroups(allPassed);
    checkBlueprintList(allPassed);
    checkBlueprintRecipe(allPassed);
    checkSignaturesInSpace(allPassed);
    checkNyxSignatures(allPassed);
    checkCaptureMasking(allPassed);
    checkLinuxCaptureOwnWindows(allPassed);
    checkSignatureRepairs(allPassed, analyzer);
    checkOcr(allPassed);
    checkSignatureTable(allPassed, analyzer);
    checkScanKernels(allPassed);
    checkLabelLocator(allPassed);
    checkMarkerLabel(allPassed);
    checkMarkerLabelWindowShare(allPassed);
    checkShownSignature(allPassed);
    checkScanPace(allPassed);
    checkReportAndWhereToFind(allPassed, analyzer);
    checkOreFinderPage(allPassed);
    checkRefineryTables(allPassed);
    checkRefineryWindow(allPassed);
    checkPhone(allPassed);
    checkHdrToneCurve(allPassed);
    checkDuplicationRetry(allPassed);
    checkPlugins(allPassed);
    checkGameSettingsFiles(allPassed);
    checkGameTelemetry(allPassed);
    checkLauncherStart(allPassed);
    checkLanguageChoice(allPassed);
    checkWindowSize(allPassed);
    checkSettingsPanels(allPassed);
    checkPageScroll(allPassed);
    checkMarkerLabelTick(allPassed);
    checkTranslateLink(allPassed);
    checkTelemetryFeed(allPassed);
    checkWallet(allPassed);
    checkWalletChannels(allPassed);
    checkWalletLog(allPassed);
    checkTelemetrySeat(allPassed);
    checkWalletKinds(allPassed);
    checkWalletPeriods(allPassed);
    checkWalletLabels(allPassed);
    checkWalletSplitCarriesLabels(allPassed);
    checkWalletActivity(allPassed);
    checkWalletSplit(allPassed);
    checkWalletSaleLiveOnly(allPassed);
    checkWalletGoal(allPassed);
    checkWalletWholeLines(allPassed);
    checkWalletEsc(allPassed);
    checkWalletCockpit(allPassed);
    checkWalletSaleFetch(allPassed);
    checkRailOrder(allPassed);
    checkCargoPack(allPassed);
    checkSessionRecording(allPassed);
    checkCursorLog(allPassed);
    checkTypedCaret(allPassed);
    checkHalfPixelType(allPassed);
    checkOverlayHalfPixelType(allPassed);
    checkFormatNumber(allPassed);
    checkStateColumn(allPassed);
    checkWhatsNewPanels(allPassed);
    checkTourLinks(allPassed);
    checkExplainedTour(allPassed);
    checkExplainedAtStart(allPassed);
    checkExplainedLanguageFile(allPassed);
    checkSystemWideKeys(allPassed);
    checkToolWindowKeys(allPassed);
    checkMainWindowKeys(allPassed);
    checkWaylandWindows(allPassed);
    checkCoreHelpers(allPassed);
    checkAppServices(allPassed);
    checkCommunity(allPassed);
    checkCommunityPanels(allPassed);
    checkDiscordLink(allPassed);
    checkTargetPing(allPassed);
    checkLanguage(allPassed);
    checkLineBreaks(allPassed);
    checkLanguageFaces(allPassed);
    checkLanguageFeed(allPassed);
    checkCockpitIcons(allPassed);
    checkCockpitWords(allPassed);
    checkCockpitColours(allPassed);
    checkCockpitDrawing(allPassed);
    const std::string left = changedSwitches(atStart, switchesNow());
    allPassed &= check(left.empty(), "every area put back the switches it changed: the data folder, the fits generation, "
                                     "the panel's Hyun and tone mapping" +
                                         (left.empty() ? std::string() : " (left changed: " + left + ")"));

    std::cout << "\n=== Self-test " << (allPassed ? "PASSED" : "FAILED") << " ===\n" << std::endl;
    return allPassed ? 0 : 1;
}
