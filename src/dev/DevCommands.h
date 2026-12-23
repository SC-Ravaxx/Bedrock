#pragma once
// What main.cpp calls for the options it parses: one function per tool,
// defined in the src/dev/ file of its kind. The parsing and the dispatch stay
// in main.cpp; the benches and the shot run the Linux build shares are in
// include/DevTools.h and include/DevShots.h. At the end, the options that take
// arguments, for refusing a command line that names one without them.
#include <opencv2/core.hpp>

#include <cstring>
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
int runHarvestPin(const std::string& value, const std::vector<std::string>& files,
                  bool mfd);                                                     // --harvestpin, --harvestpin-mfd
int runGlyphPrune();                                                             // --glyphprune
int runFollowOnFiles(const std::vector<std::string>& files);                     // --follow
int runScanStages(const std::vector<std::string>& files);                        // --scanstages
#ifdef _WIN32
// LabelReplay.cpp: the marker label over a recording, or the box grab's cost
int runLabelReplay(const std::vector<std::string>& args);                        // --labelreplay
#endif

// PanelBenches.cpp
int runPanelTiming(const std::string& file, int times);                          // --paneltiming
int runScanPanel(const std::vector<std::string>& files);                         // --scanpanel <files>
int runLabelBoot(const std::vector<std::string>& args);                          // --labelboot
int runLoadoutRead(const std::vector<std::string>& args);                        // --loadoutread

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

// The options that take arguments, each with them as its usage line names
// them. main.cpp looks here only once every tool that got what it needs has
// run and returned: an option still on the command line then came without its
// arguments, or with none it could use, and is refused - started as the app it
// would be a second Bedrock on the player's data. Not here: --pingwav and
// --labelreplay, which refuse an empty list themselves, and --netcompare,
// which goes with the dnn comparison.
struct ToolOption {
    const char* option;
    const char* arguments;
};
inline constexpr ToolOption TOOL_OPTIONS[] = {
    {"--ocr", "<files...>"},
    {"--locate", "<files...>"},
    {"--analyze", "<values...>"},
    {"--labelboot", "<seed frame> <x> <y> <scale> <w1> <h1> <ink> <min score> <frames dir> <prefix> <out dir>"},
    {"--refineryreplay", "<folder> <station> <first frame's UTC> <seconds a frame> [every]"},
    {"--refineryshare", "<picture> <service address> [Game.log]"},
    {"--plugin-check", "<plugin folder> <game folder> [state folder]"},
    {"--plugin-manifest", "<plugin folder> <file>"},
    {"--pack-plugin", "<plugin folder> <package> [signature file]"},
    {"--datarunner", "<pictures, or a folder>"},
    {"--refinery", "<pictures, or a folder> [--draw <dir>]"},
    {"--fabricator", "<picture> <x> <y>"},
    {"--fabricator-margins", "<list>"},
    {"--loadoutread", "<pictures...> | <folder> [shard shards]"},
    {"--paneltiming", "<frame> <times>"},
    {"--grabtiming", "<w> <h> <times>"},
    {"--gametexts", "<channel folder> <out file> [owned rows]"},
    {"--gamenames", "<global.ini> <out file>"},
    {"--payouts", "<channel folder>"},
    {"--ranks", "<channel folder>"},
    {"--uexprobe", "<folder>"},
    {"--trades", "<channel folder>"},
    {"--rankcheck", "<data folder> <channel folder>"},
    {"--backupcheck", "<backup> <folder>"},
    {"--locatecrop", "<x> <y> <w> <h> <frames...>"},
    {"--panelbench", "<folder> <out.csv> [shard shards]"},
    {"--gaugebench", "<folder> <prefix> <out.csv>"},
    {"--screenshot", "<dir>"},
    {"--scanstages", "<frames...>"},
    {"--motion", "[seconds]"},
    {"--follow", "<frames...>"},
    {"--gamelog", "<Game.log>"},
    {"--pipeline", "<files...>"},
    {"--glyph", "<files...>"},
    {"--harvestpin", "[value] <files...>"},
    {"--harvestpin-mfd", "[value] <files...>"},
    {"--harvest", "<value> <files...>"},
    {"--harvest-mfd", "<value> <files...>"},
};

// The first of those on a command line (argv[0] is the program); nullptr for
// one that names none
inline const ToolOption* toolOptionIn(int argc, const char* const* argv) {
    for (int i = 1; i < argc; i++) {
        for (const ToolOption& tool : TOOL_OPTIONS) {
            if (std::strcmp(argv[i], tool.option) == 0) return &tool;
        }
    }
    return nullptr;
}
#endif  // BEDROCK_DEV_TOOLS
