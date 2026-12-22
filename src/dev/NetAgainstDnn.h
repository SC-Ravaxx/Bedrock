#pragma once
// Bedrock's own engine (src/net/) against OpenCV's dnn module on what the readers feed a net: the same row of text
// or the same band of a frame through both, and what differs. For the self-test's checks of it
// (src/selftest/NetChecks.cpp) and for the developer option --netcompare. This file and whatever calls it leave the
// program together with dnn.

#include "PanelFive.h"
#include "TextLineReader.h"

#include <opencv2/core.hpp>

#include <memory>
#include <string>
#include <vector>

namespace SCMiner {
namespace against_dnn {

// What dnn and the engine make of one row of text
struct RowCompared {
    bool sameFloats = false;    // the row's floats as the engine's side lays them out have the bits of dnn's
    bool readersOwn = false;    // the reader's own answer for the row is, bit for bit, dnn's or the engine's
    std::string dnnText, engineText;   // what each answer decodes to
    int steps = 0;              // the steps of an answer
    int stepsDiffering = 0;     // ...whose likeliest class is not the same
    double largest = 0;         // the largest difference of a probability
    // the same reading: the same text, the same class at every step
    bool same() const { return steps > 0 && dnnText == engineText && stepsDiffering == 0; }
};

// One of the two line models three times: in a reader as the app has it, and its bytes read by dnn and by the
// engine
class LineNets {
public:
    explicit LineNets(TextLineReader::Model model);
    ~LineNets();
    LineNets(const LineNets&) = delete;
    LineNets& operator=(const LineNets&) = delete;
    // False where one of the three did not load, with the reason in why()
    bool ready() const;
    const std::string& why() const;
    // The reader, for a panel reader to cut and read its rows with
    TextLineReader& reader();
    // A row as a reader hands it to the line reader, through dnn and through the engine
    RowCompared compare(const cv::Mat& row);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// What dnn and the engine make of the band of a frame the panel finder looks at
struct BandCompared {
    bool has = false;           // the frame has such a band
    bool sameFloats = false;    // the band's floats as the engine's side lays them out have the bits of dnn's
    bool readersOwn = false;    // the finder's own find is, to the bit, what dnn's maps or the engine's give
    int dnnCell = -1, engineCell = -1;   // the best cell of the first map
    double largest = 0;         // the largest difference of a number of the four maps
    // the same find: the same cell
    bool same() const { return has && dnnCell >= 0 && dnnCell == engineCell; }
};

// The panel finder's model twice: its bytes read by dnn and by the engine (the finder itself is the app's own)
class FinderNets {
public:
    FinderNets();
    ~FinderNets();
    FinderNets(const FinderNets&) = delete;
    FinderNets& operator=(const FinderNets&) = delete;
    bool ready() const;
    const std::string& why() const;
    BandCompared compare(const cv::Mat& frame);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// A row with what it is, for a report
struct CutRow {
    cv::Mat picture;
    std::string what;
};

// The rows a look at a 5.0 panel has cut for the line reader: each figure's own row and its row by label, the
// tighter and the stretched cuts, the list's lines
std::vector<CutRow> rowsOf(const FiveLook& look);

// The rows the scan gives its second reader: a label's figures as the glyph reader finds them, cut round where the
// line reader cuts them (TextLineReader::lineAround)
class MarkerRows {
public:
    MarkerRows();
    ~MarkerRows();
    MarkerRows(const MarkerRows&) = delete;
    MarkerRows& operator=(const MarkerRows&) = delete;
    // ...of every label the locator finds on a picture, at most as many as the scan looks at
    std::vector<CutRow> of(const cv::Mat& picture);
    // ...of a picture that is one label's cut already
    std::vector<CutRow> ofLabel(const cv::Mat& label);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace against_dnn
}  // namespace SCMiner

// --netcompare <list file or folder> [shard shards]: dnn and the engine over the pictures a list file names, one a
// line, or every .png and .jpg under a folder - on the band the panel finder looks at, on the rows a look at a 5.0
// panel cuts and on the rows of the labels the scan finds. A line a picture, "same" or what differs (the texts, the
// steps, the largest difference), and a line of counts; 0 where every picture was read and nothing differs.
int runNetCompare(const std::string& listOrFolder, int shard, int shards);
