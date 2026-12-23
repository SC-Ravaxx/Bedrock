#pragma once
// The two measurements the readers are tuned against, on both platforms:
// the signature pipeline over saved frames, and the rock-panel bench over a
// recording cut into frames. They live here rather than in main.cpp (the
// Windows program) because a Linux build has to run the very same code
// over the very same frames before anything about it is believed.
#include <opencv2/core.hpp>

#include <optional>
#include <string>
#include <vector>

namespace SCMiner {
class TextLineReader;
}

// What the app knew when it took a snapshot, from the .txt beside the
// PNG - the aim box and the search area, both relative to the picture
struct SnapshotGeometry { cv::Rect aim; cv::Rect area; };
std::optional<SnapshotGeometry> sidecarGeometry(const std::string& pngFile);
// Where the app searched such a picture and where it aimed: the sidecar's area
// (the part inside the picture, if more than 10 x 6) and its aim box's middle,
// else the whole picture and its middle. The aim is relative to the area.
struct SearchArea { cv::Rect area; cv::Point aimInArea; bool fromSidecar = false; };
SearchArea searchAreaOf(const std::string& pngFile, const cv::Size& picture);
// The locator's candidates in the order the app reads them: nearest the aim
// first, as found where two are as near
void nearestAimFirst(std::vector<cv::Rect>& labels, cv::Point aimInArea);

// The pictures of a folder as the tools take them: its files ending in .jpg or
// .png (.PNG and .JPG too with `anyCase`, no .png with `pngToo` false) whose
// names start with `prefix`, sorted by path. None for a folder that is not
// there or cannot be read.
std::vector<std::string> picturesIn(const std::string& dir, const std::string& prefix = "", bool anyCase = false,
                                    bool pngToo = true);

// The second reader the panel reader is given: the one the program carries,
// loaded once, or null where it could not be
SCMiner::TextLineReader* panelLines();
// ...and the one a 5.0 panel and its list are read with, as in the app: the
// 5.0 model (TextLineReader::Model::Five)
SCMiner::TextLineReader* panelLinesFive();

// --panelbench <folder> <out.csv> [shard shards]: every frame of a folder
// through readScanPanel, one CSV row each
int runPanelBench(const std::string& dir, const std::string& outCsv, int shard, int shards);

// The LASER RANGE gauge read on every frame of a folder whose name starts
// with <prefix> (all with an empty one), the panel read first the way the
// app reads it - its labels place the gauge. One line a frame: the panel's
// labels, what the gauge read and how sure, and what each cost.
int runGaugeBench(const std::string& dir, const std::string& prefix, const std::string& outCsv);

// --pipeline <files...>: locate and read the signature marker in each saved
// frame the way the live scan does, one line each
int runPipelineOnFiles(const std::vector<std::string>& files);

// --refinery <pictures, or a folder> [--draw <dir>]: the refinery terminal
// read off each picture - the work-order bars found, then every panel's
// fields - one block each; --draw writes the pictures with the bars and the
// places read marked
int runRefinery(const std::vector<std::string>& files, const std::string& drawDir);

// --fabricator <picture> <x> <y>: the fabrication kiosk read off a picture
// with the pointer at x,y - the list's bar, Owned filter and page counter, the
// tooltip's box, its lines read both ways and the blueprint they name.
// (SCMINER_FABRICATOR_TRACE: every shape and line looked at;
// SCMINER_FABRICATOR_SCALE=<f>: the picture scaled by f first, on a screen at
// least as large as before)
int runFabricator(const std::string& file, int x, int y);
// The picture of --fabricator and --fabricator-margins in another light, as a
// kiosk in a darker or lighter room: SCMINER_FABRICATOR_GAMMA=<y> each level v
// as 255 (v/255)^y (the PTU's dark room against its light one: about 1.5),
// then SCMINER_FABRICATOR_GAIN=<g> each channel times g
void fabricatorInLight(cv::Mat& frame);
// The picture both read: scaled by `scale` (between 0.1 and 4; 1 leaves it) on
// a black screen at least as large as before, then in that light. Returns the
// pointer scaled with it.
cv::Point fabricatorPicture(cv::Mat& frame, cv::Point pointer, double scale);

// --refineryshare <picture> <service address> [Game.log]: one saved picture
// of a refinery terminal read as the app reads it, and what it says of the
// station's workload sent to the service as the app would - taken when the
// picture was written, of the game's version that log's header names (none
// without a log, as the app sends none before it has read one) - with the
// service's answer printed
int runRefineryShare(const std::string& picture, const std::string& service, const std::string& gameLog);

// --refineryreplay <folder> <station> <first frame's UTC> <seconds a frame>
// [every]: a recording cut into frames played through the order book the way
// the app reads it - every <every>-th frame, a reading a second - and the
// book printed at the end
int runRefineryReplay(const std::string& dir, const std::string& station, long long start, double frameSeconds,
                      int every);

// --datarunner <pictures, or a folder>: the commodity terminal's list read
// off each picture as a UEX Datarunner report reads it - every card's name,
// stock level, stock and price, each with how sure the reader is of it
// (S sure, C check, M missing), and which list it is (side 1 BUY, 2 LOCAL
// MARKET VALUE). A picture with no cards shows no commodity terminal.
// (SCMINER_COMMODITY_TRACE: every line of text read)
int runDatarunner(const std::vector<std::string>& files);

// --plugin-check <plugin folder> <game folder> [state folder]: a plugin run
// with no window - started (signed or not), fed the logbackups of the game
// folder as older logs and its Game.log as the live one, then its window
// printed as text: every tab, every card open. The state it saves goes to
// the state folder, a fresh one in the temp folder where none is given.
int runPluginCheck(const std::string& folder, const std::string& gameFolder, const std::string& stateFolder);

// --plugin-manifest <plugin folder> <file>: writes what is signed
// (Plugins::signedText), for ssh-keygen -Y sign
int runPluginManifest(const std::string& folder, const std::string& out);

// --pack-plugin <plugin folder> <package> [signature file]: packs the folder
// with the signature ssh-keygen made, or signed with the test key without
// one; then checks the package (plugins/tools/release.py)
int runPackPlugin(const std::string& folder, const std::string& out, const std::string& signatureFile);
