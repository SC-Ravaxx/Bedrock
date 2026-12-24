#pragma once
// What main.cpp calls for the options it parses: one function per tool,
// defined in the src/dev/ file of its kind; the benches and the shot run the
// Linux build shares are in include/DevTools.h and include/DevShots.h. At the
// end, the options that take arguments - with the call of each tool that needs
// nothing else, and for refusing a command line that names one without them.
#include <opencv2/core.hpp>

#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "DevTools.h"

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
// LabelReplay.cpp: the marker label over a recording, or the box grab's cost
int runLabelReplay(const std::vector<std::string>& args);                        // --labelreplay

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

// LangFeedTools.cpp
int runLangFeed(const std::string& index, const std::string& dataFolder,
                const std::string& code);                                        // --langfeed

// PingTools.cpp
int runPingWav(const std::string& file);                                         // --pingwav

// CaptureChecks.cpp
int runHideCheck();                                                              // --hidecheck
int runGrabTiming(int w, int h, int times);                                      // --grabtiming
int runMotionCheck(int seconds);                                                 // --motion

// FabricatorMargins.cpp
int runFabricatorMargins(const std::string& listFile);                           // --fabricator-margins

// The command line from `first` on: the list a tool option takes
inline std::vector<std::string> argsFrom(int first) {
    std::vector<std::string> args;
    for (int k = first; k < __argc; k++) args.push_back(__argv[k]);
    return args;
}

// The options that take arguments, each with them as its usage line names
// them. A tool that needs nothing but its arguments also has how many it
// needs at least and its call: main.cpp runs it as soon as its option has that
// many after it. The others are read in main.cpp's option loop. After the loop
// main.cpp looks here again, once every tool that got what it needs has run
// and returned: an option still on the command line then came without its
// arguments, or with none it could use, and is refused - started as the app it
// would be a second Bedrock on the player's data. Not here: --pingwav and
// --labelreplay, which refuse an empty list themselves.
struct ToolOption {
    const char* option;
    const char* arguments;
    int needs = 0;
    int (*run)(int i) = nullptr;
};
inline constexpr ToolOption TOOL_OPTIONS[] = {
    {"--ocr", "<files...>"},
    {"--locate", "<files...>"},
    {"--analyze", "<values...>"},
    {"--labelboot", "<seed frame> <x> <y> <scale> <w1> <h1> <ink> <min score> <frames dir> <prefix> <out dir>", 11,
     [](int i) {
         return runLabelBoot(argsFrom(i + 1));
     }},
    {"--refineryreplay", "<folder> <station> <first frame's UTC> <seconds a frame> [every]", 4, [](int i) {
         return runRefineryReplay(__argv[i + 1], __argv[i + 2], std::atoll(__argv[i + 3]), std::atof(__argv[i + 4]),
                                  i + 5 < __argc ? std::atoi(__argv[i + 5]) : 4);
     }},
    {"--refineryshare", "<picture> <service address> [Game.log]", 2, [](int i) {
         return runRefineryShare(__argv[i + 1], __argv[i + 2], i + 3 < __argc ? __argv[i + 3] : "");
     }},
    {"--plugin-check", "<plugin folder> <game folder> [state folder]", 2, [](int i) {
         return runPluginCheck(__argv[i + 1], __argv[i + 2], i + 3 < __argc ? __argv[i + 3] : "");
     }},
    {"--plugin-manifest", "<plugin folder> <file>", 2, [](int i) {
         return runPluginManifest(__argv[i + 1], __argv[i + 2]);
     }},
    {"--pack-plugin", "<plugin folder> <package> [signature file]", 2, [](int i) {
         return runPackPlugin(__argv[i + 1], __argv[i + 2], i + 3 < __argc ? __argv[i + 3] : "");
     }},
    {"--langfeed", "<index file or url> <data folder> <code>", 3, [](int i) {
         return runLangFeed(__argv[i + 1], __argv[i + 2], __argv[i + 3]);
     }},
    {"--datarunner", "<pictures, or a folder>"},
    {"--refinery", "<pictures, or a folder> [--draw <dir>]"},
    // --fabricator <picture> <x> <y>: the fabrication kiosk read off a
    // picture with the pointer at x,y
    {"--fabricator", "<picture> <x> <y>", 3, [](int i) {
         return runFabricator(__argv[i + 1], std::atoi(__argv[i + 2]), std::atoi(__argv[i + 3]));
     }},
    // --fabricator-margins <list>: the weighing of names a letter apart
    // on pictures whose tooltip is known (src/dev/FabricatorMargins.cpp)
    {"--fabricator-margins", "<list>", 1, [](int i) { return runFabricatorMargins(__argv[i + 1]); }},
    {"--loadoutread", "<pictures...> | <folder> [shard shards]", 1, [](int i) {
         return runLoadoutRead(argsFrom(i + 1));
     }},
    {"--paneltiming", "<frame> <times>", 2, [](int i) {
         return runPanelTiming(__argv[i + 1], std::atoi(__argv[i + 2]));
     }},
    {"--grabtiming", "<w> <h> <times>", 3, [](int i) {
         return runGrabTiming(std::atoi(__argv[i + 1]), std::atoi(__argv[i + 2]), std::atoi(__argv[i + 3]));
     }},
    {"--gametexts", "<channel folder> <out file> [owned rows]", 2, [](int i) {
         return runGameTexts(__argv[i + 1], __argv[i + 2], i + 3 < __argc ? __argv[i + 3] : "");
     }},
    {"--gamenames", "<global.ini> <out file>", 2, [](int i) { return runGameNames(__argv[i + 1], __argv[i + 2]); }},
    {"--payouts", "<channel folder>", 1, [](int i) { return runPayouts(__argv[i + 1]); }},
    {"--ranks", "<channel folder>", 1, [](int i) { return runRanks(__argv[i + 1]); }},
    {"--uexprobe", "<folder>", 1, [](int i) { return runUexProbe(__argv[i + 1]); }},
    {"--trades", "<channel folder>", 1, [](int i) { return runTrades(__argv[i + 1]); }},
    {"--rankcheck", "<data folder> <channel folder>", 2, [](int i) {
         return runRankCheck(__argv[i + 1], __argv[i + 2]);
     }},
    {"--backupcheck", "<backup> <folder>", 2, [](int i) { return runBackupCheck(__argv[i + 1], __argv[i + 2]); }},
    {"--locatecrop", "<x> <y> <w> <h> <frames...>", 5, [](int i) {
         return runLocateCrop(cv::Rect(std::atoi(__argv[i + 1]), std::atoi(__argv[i + 2]), std::atoi(__argv[i + 3]),
                                       std::atoi(__argv[i + 4])),
                              argsFrom(i + 5));
     }},
    {"--panelbench", "<folder> <out.csv> [shard shards]"},
    {"--gaugebench", "<folder> <prefix> <out.csv>"},
    {"--screenshot", "<dir>"},
    {"--scanstages", "<frames...>", 1, [](int i) { return runScanStages(argsFrom(i + 1)); }},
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
