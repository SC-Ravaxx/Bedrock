#pragma once
// What main.cpp calls for the options it parses: one function per tool,
// defined in the src/dev/ file of its kind. The parsing and the dispatch stay
// in main.cpp; the benches and the shot run the Linux build shares are in
// include/DevTools.h and include/DevShots.h.
#include <opencv2/core.hpp>

#include <string>
#include <vector>

// In every build
int runCaptureCheck();                     // --capture (CaptureChecks.cpp)
int runGameLog(const std::string& file);   // --gamelog (GameDataTools.cpp)

#ifdef BEDROCK_DEV_TOOLS
// SignatureTools.cpp
int runAnalyze(const std::vector<std::string>& values);                          // --analyze
int runLocateCrop(const cv::Rect& aim, const std::vector<std::string>& files);   // --locatecrop
int runLocateOnFiles(const std::vector<std::string>& files);                     // --locate
int runOcrOnFiles(const std::vector<std::string>& files);                        // --ocr
int runGlyphOnFiles(const std::vector<std::string>& files);                      // --glyph
int runHarvest(const std::string& digits, const std::vector<std::string>& files,
               const std::string& outDir);                                       // --harvest, --harvest-mfd
int runFollowOnFiles(const std::vector<std::string>& files);                     // --follow
int runScanStages(const std::vector<std::string>& files);                        // --scanstages
#ifdef _WIN32
// LabelReplay.cpp: the marker label over a recording, or the box grab's cost
int runLabelReplay(const std::vector<std::string>& args);                        // --labelreplay
#endif

// PanelHarvest.cpp
int runPanelGlyphs(const std::vector<std::string>& args);                        // --panelglyphs
int runPanelHarvest(const std::string& framesDir, const std::string& labelsCsv,
                    const std::string& outDir);                                  // --panelharvest
int runFaceHarvest2(const std::string& framesDir, const std::string& labelsCsv,
                    const std::string& outDir);                                  // --faceharvest
int runShapeHarvest(const std::string& framesDir, const std::string& labelsCsv,
                    const std::string& outDir);                                  // --shapeharvest
int runDigitTrain(const std::string& framesDir, const std::string& labelsCsv,
                  const std::string& outDir);                                    // --digittrain
int runTruthCheck(const std::string& framesDir, const std::string& labelsCsv);   // --truthcheck
int runDigitEval(const std::string& bin, const std::string& outHeader);          // --digiteval
// --turretharvest; the definition gives glyph and ink their defaults ('T', 4)
int runTurretHarvest(const std::string& truthCsv, const std::string& outDir, char wantGlyph, int wantInk);

// PanelShapeTools.cpp
int runTextMap(const std::string& in, const std::string& out, int x, int y, int w, int h);   // --textmap
int runFaceDebug(const std::string& in, const std::string& out);                 // --facedebug
int runFaceWhy(const std::string& framesDir, const std::string& labelsCsv, const std::string& outCsv,
               int shard, int shards);                                           // --facewhy
int runLabelSearch(const std::string& yml, const std::vector<std::string>& files);   // --labelsearch
int runShapeBook(const std::string& dir, const std::string& outHeader);          // --shapebook
int runGlyphPair(const std::vector<std::string>& files);                         // --glyphpair
int runGlyphMean(const std::string& dir, const std::string& out, int row, int glyph, int length,
                 const std::vector<std::string>& files);                         // --glyphmean
int runGlyphCompare(const std::vector<std::string>& files);                      // --glyphcompare
int runCompMean(const std::string& dir, const std::string& out,
                const std::vector<std::string>& files);                          // --compmean
int runShapeProbe(const std::vector<std::string>& files);                        // --shapeprobe
int runCutLong(const std::string& file, double x, double y, double size, const std::string& out);   // --cutlong

// PanelBenches.cpp
int runSteadyBench(const std::string& dir, const std::string& outCsv, int step,
                   const std::string& prefix);                                   // --steadybench
int runContents(const std::vector<std::string>& files);                          // --contents
int runPanelTiming(const std::string& file, int times);                          // --paneltiming
int runFiring(const std::string& dir, const std::string& prefix, const std::string& outCsv,
              const std::string& maxPng, const std::string& dump, double angle); // --firing
int runScanPanel(const std::vector<std::string>& files);                         // --scanpanel <files>

// GameDataTools.cpp
int runGameTexts(const std::string& channel, const std::string& outFile,
                 const std::string& ownedFile);                                  // --gametexts
int runGameNames(const std::string& inFile, const std::string& outFile);         // --gamenames
int runBackupCheck(const std::string& backupFile, const std::string& folder);    // --backupcheck
int runPayouts(const std::string& channel);                                      // --payouts
int runTrades(const std::string& channel);                                       // --trades
int runUexProbe(const std::string& folder);                                      // --uexprobe
int runRanks(const std::string& channel);                                        // --ranks
int runRankCheck(const std::string& dataFolder, const std::string& channel);     // --rankcheck
int runCraftTest();                                                              // --crafttest

// PingTools.cpp
int runPingWav(const std::string& file);                                         // --pingwav

// CaptureChecks.cpp
#ifdef _WIN32
int runHideCheck();                                                              // --hidecheck
#endif
int runGrabTiming(int w, int h, int times);                                      // --grabtiming
int runMotionCheck(int seconds);                                                 // --motion

// FabricatorMargins.cpp
int runFabricatorMargins(const std::string& listFile);                           // --fabricator-margins
#endif  // BEDROCK_DEV_TOOLS
