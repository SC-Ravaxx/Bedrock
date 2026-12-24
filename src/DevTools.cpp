// The two measurements the readers are tuned against - see DevTools.h.
// Kept apart from main.cpp so that the Linux build runs the same code
// over the same frames; nothing in it is Windows-only.
#define _CRT_SECURE_NO_WARNINGS
#include "DevTools.h"
#include "CsvText.h"
#include "DevSwitch.h"
#include "FileTimes.h"
#include "GameLogLine.h"
#include "FiveAsMined.h"
#include "LaserRange.h"
#include "GlyphReader.h"
#include "ShipReadouts.h"
#include "OCREngine.h"
#include "PanelFive.h"
#include "PanelKeep.h"
#include "ProcessCpu.h"
#include "RockContents.h"
#include "ScanPanel.h"
#include "ScreenCapture.h"
#include "SignatureAnalyzer.h"
#include "TextLineReader.h"
#include "FabricatorKiosk.h"
#include "FabricatorWatch.h"
#include "CraftingData.h"
#include "RefineryTerminal.h"
#include "RefineryOrders.h"
#include "RefineryShare.h"
#include "CommodityTerminal.h"
#include "Datarunner.h"
#include "RefineryData.h"
#include "RefiningData.h"
#include "Updater.h"
#include "PluginHost.h"
#include "PluginKeys.h"
#include "UexPrices.h"
#include "UexVehicles.h"
#include "resource.h"

#include <opencv2/opencv.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

SCMiner::TextLineReader* panelLines() {
    static SCMiner::TextLineReader lines;
    static const bool loaded = lines.loadEmbedded();
    return loaded ? &lines : nullptr;
}

SCMiner::TextLineReader* panelLinesFive() {
    static SCMiner::TextLineReader lines;
    static const bool loaded = lines.loadEmbedded(SCMiner::TextLineReader::Model::Five);
    return loaded ? &lines : nullptr;
}

// The bench's full log reads every cut on a reader of its own (SCMiner::fiveCutsJson): never handed rows, it reads
// each alone, and the app's reader - its read-ahead, what it keeps - goes on as the steadier asks it
SCMiner::TextLineReader* logLinesFive() {
    static SCMiner::TextLineReader lines;
    static const bool loaded = lines.loadEmbedded(SCMiner::TextLineReader::Model::Five);
    return loaded ? &lines : nullptr;
}

// What the app knew when it took a snapshot, from the .txt beside the PNG:
//   game viewport: 5120x1440 at 0,0
//   aim box: 2384,385 352x180 (auto), search margin 400
//   search area: 1984,0 1152x965
// The PNG is the viewport, so both rects come back relative to it.
std::optional<SnapshotGeometry> sidecarGeometry(const std::string& pngFile) {
    std::filesystem::path sidecar(pngFile);
    sidecar.replace_extension(".txt");
    std::ifstream in(sidecar);
    if (!in.is_open()) return std::nullopt;
    SnapshotGeometry g;
    cv::Point origin(0, 0);
    bool haveAim = false, haveArea = false;
    std::string line;
    while (std::getline(in, line)) {
        int x = 0, y = 0, w = 0, h = 0;
        if (std::sscanf(line.c_str(), "game viewport: %dx%d at %d,%d", &w, &h, &x, &y) == 4) {
            origin = cv::Point(x, y);
        } else if (std::sscanf(line.c_str(), "aim box: %d,%d %dx%d", &x, &y, &w, &h) == 4) {
            g.aim = cv::Rect(x, y, w, h);
            haveAim = true;
        } else if (std::sscanf(line.c_str(), "search area: %d,%d %dx%d", &x, &y, &w, &h) == 4) {
            g.area = cv::Rect(x, y, w, h);
            haveArea = true;
        }
    }
    if (!haveAim || !haveArea) return std::nullopt;
    g.aim -= origin;
    g.area -= origin;
    return g;
}

SearchArea searchAreaOf(const std::string& pngFile, const cv::Size& picture) {
    const cv::Rect whole(0, 0, picture.width, picture.height);
    SearchArea s;
    s.area = whole;
    cv::Point aim(picture.width / 2, picture.height / 2);
    if (const auto geometry = sidecarGeometry(pngFile)) {
        const cv::Rect inside = geometry->area & whole;
        if (inside.width > 10 && inside.height > 6) {
            s.area = inside;
            aim = cv::Point(geometry->aim.x + geometry->aim.width / 2, geometry->aim.y + geometry->aim.height / 2);
            s.fromSidecar = true;
        }
    }
    s.aimInArea = cv::Point(aim.x - s.area.x, aim.y - s.area.y);
    return s;
}

void nearestAimFirst(std::vector<cv::Rect>& labels, cv::Point aimInArea) {
    std::stable_sort(labels.begin(), labels.end(), [&](const cv::Rect& a, const cv::Rect& b) {
        const cv::Point ca(a.x + a.width / 2, a.y + a.height / 2);
        const cv::Point cb(b.x + b.width / 2, b.y + b.height / 2);
        return cv::norm(ca - aimInArea) < cv::norm(cb - aimInArea);
    });
}

std::vector<std::string> picturesIn(const std::string& dir, const std::string& prefix, bool anyCase, bool pngToo) {
    std::vector<std::string> files;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file()) continue;
        std::string ext = entry.path().extension().string();
        if (anyCase) {
            for (char& c : ext) c = (char)std::tolower((unsigned char)c);
        }
        if (ext != ".jpg" && !(pngToo && ext == ".png")) continue;
        if (entry.path().filename().string().rfind(prefix, 0) == 0) files.push_back(entry.path().string());
    }
    std::sort(files.begin(), files.end());
    return files;
}

// The bench the reader is tuned against: a recording cut into frames and read
// exactly the way the app reads the screen, so that a change is measured over
// every frame of a real session instead of judged on the one frame that
// prompted it. A shard and a shard count split the folder, so several of
// these can run at once.
namespace {

std::string sumKeyOf(const std::vector<int>& shares, const std::vector<std::string>& ores, const std::vector<int>& q) {
    std::string key;
    char part[96];
    for (size_t k = 0; k < shares.size(); k++) {
        std::snprintf(part, sizeof(part), "%s:%.2f:%d;", ores[k] == "Inert" ? "-" : ores[k].c_str(), shares[k] / 100.0,
                      q[k]);
        key += part;
    }
    return key;
}

// SCMINER_FIVE_LIST_SUM_CASES=<file> with --panelbench <any folder> <out.csv>:
// the list summed over looks on the probe's cases (five_list_probe.py), each
// look a picture with the panel's labels and size - one line a look:
// case<TAB>picture<TAB>labels x<TAB>labels y<TAB>size, a case's looks in a row.
// Per look the list chosen from it alone and from the case's looks so far.
int runListSumCases(const char* cases, const std::string& outCsv) {
    std::ifstream in(cases);
    std::ofstream out(outCsv, std::ios::trunc);
    if (!in.is_open() || !out.is_open() || !panelLinesFive()) {
        std::cout << "cannot read " << cases << " or write " << outCsv << " (or no 5.0 reader)" << std::endl;
        return 1;
    }
    out << "case,picture,rows,alone,alone_lead,alone_shares_lead,alone_given,summed,summed_lead,summed_shares_lead,"
           "summed_given,looks,counted,nearest,ms,choose_ms\n";
    std::string line, current;
    SCMiner::FiveListSum sum;
    int done = 0;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::vector<std::string> f;
        std::stringstream ss(line);
        for (std::string x; std::getline(ss, x, '\t');) f.push_back(x);
        if (f.size() < 5) continue;
        if (f[0] != current) {
            current = f[0];
            sum = SCMiner::FiveListSum();
        }
        const cv::Mat picture = cv::imread(f[1], cv::IMREAD_COLOR);
        if (picture.empty()) {
            std::cout << "cannot read " << f[1] << std::endl;
            return 1;
        }
        const auto t0 = std::chrono::steady_clock::now();
        std::vector<SCMiner::FiveFigure> rows;
        std::vector<SCMiner::FiveListWords> words;
        SCMiner::fiveListRowsAt(picture, std::atoi(f[2].c_str()), std::atoi(f[3].c_str()), std::atof(f[4].c_str()), rows,
                                words);
        const SCMiner::FiveListLook look = SCMiner::fiveListLookOf(rows, words, *panelLinesFive());
        const auto t1 = std::chrono::steady_clock::now();
        SCMiner::FiveListSum one;
        one.add(look);
        const SCMiner::FiveListChoice alone = one.choose(SCMiner::FIVE_LIST_SUM_BAR, true);
        const double nearest = sum.nearest(look);
        sum.add(look);
        const SCMiner::FiveListChoice summed = sum.choose(SCMiner::FIVE_LIST_SUM_BAR, true);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        const double chooseMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
        char nums[256];
        out << f[0] << "," << f[1] << "," << look.rows.size() << ","
            << SCMiner::csvQuoted(sumKeyOf(alone.shares, alone.ores, alone.qualities));
        std::snprintf(nums, sizeof(nums), ",%.4f,%.4f,%d,", alone.lead, alone.sharesLead, alone.given ? 1 : 0);
        out << nums << SCMiner::csvQuoted(sumKeyOf(summed.shares, summed.ores, summed.qualities));
        std::snprintf(nums, sizeof(nums), ",%.4f,%.4f,%d,%d,%d,%.4f,%.1f,%.1f", summed.lead, summed.sharesLead,
                      summed.given ? 1 : 0, sum.given, sum.counted, nearest, ms, chooseMs);
        out << nums << "\n";
        if (++done % 25 == 0) std::cout << done << " looks" << std::endl;
    }
    std::cout << done << " looks into " << outCsv << std::endl;
    return 0;
}

// SCMINER_BENCH_APP_MISSES (dev, reader round 22): the steadier let go as the
// app lets it go besides the bench's own rule (eight looks in a row without
// the panel, `unseen` below). The app's view (RockFeed.cpp, RockViewHold)
// counts the looks without the panel since the last look that read a rock - a
// look with its labels leaves the count as it is - and from the eighth on each
// such look clears the steadier with the view (rockGone): =1. =2: only the
// eighth clears it (the view going back), the looks after it as the bench.
// =3: as =1, but only a look without any panel clears it - a look the reader
// saw the panel on (by colour under the sure bar, by the learned finder) is
// a miss of the view and leaves the steadier what it summed. =4: =3, and the
// eighth (the view going back) clears it whatever the look. =5: =4, by the
// look as the steadier took it - the app since reader round 22b
// (fiveKeptOverMiss); =1 the app before it. =6: =5, but a look the reader
// saw the panel on that the steadier took as no look clears only where the
// sums hold two line readings of a figure one numeral apart - the app since
// reader round 23 (fiveKeptOverMissAgreeing).
struct AppMisses {
    const char* const mode = DEV_ENV("SCMINER_BENCH_APP_MISSES");
    int misses = 0;
    // after the look went to the steadier: true where the app cleared it there
    // =5 (reader round 22b): =4, but a look the steadier took as
    // no look (the learned finder's it does not read, an edge-agreed one)
    // clears as one without a panel
    bool five() const { return mode && std::string(mode) == "5"; }
    bool six() const { return mode && std::string(mode) == "6"; }
    bool clears(bool unseen, bool read, bool noPanel) {
        if (!mode) return false;
        if (read) {
            misses = 0;
            return false;
        }
        if (!unseen) return false;
        ++misses;
        if (std::string(mode) == "3") return misses >= 8 && noPanel;
        if (std::string(mode) == "4" || std::string(mode) == "5" || std::string(mode) == "6")
            return misses == 8 || (misses > 8 && noPanel);
        return std::string(mode) == "2" ? misses == 8 : misses >= 8;
    }
};

// The bench's clock for the list's jobs, so that its seconds are the app's (FiveListFeed): the looks stand at the
// seconds SCMINER_BENCH_LOOK_TIMES gives them ("file,seconds" a line: a recording's own), else 0.7 s apart, the
// app's pace at a panel; a job takes what the app's own code took on FIVE_LIST_NETS nets, measured at Idle with
// OpenCV at the app's 6 threads (lists_cpp_1212 nets8.out, 160 looks): a look's rows 157 ms in 1.7 passes alone - the
// rows' job runs as a look ends - and a sum 636 ms beside the next look's figures, where the sum's job runs (381 ms
// alone)
constexpr double BENCH_LOOK_S = 0.7;
constexpr double BENCH_LIST_ROWS_S = 0.081;
constexpr double BENCH_LIST_SUM_S = 0.636;

// What a look's rows' job takes by that clock: the rows its walk reads, FIVE_LIST_NETS side by side a pass
double benchRowsS(const SCMiner::FiveListReads& look) {
    const int nets = (int)SCMiner::FIVE_LIST_NETS;
    return (SCMiner::fiveListRowsRead(look) + nets - 1) / nets * BENCH_LIST_ROWS_S;
}
// (a look kept to be read next has its rock's sum had when it is taken: right while no sum can start between - one
// that starts at the rows before is still out when the kept look's rows are read, the longest of them two passes)
static_assert(BENCH_LIST_SUM_S > 2 * BENCH_LIST_ROWS_S, "a sum outlasts a look's rows");

std::map<std::string, double> benchLookTimes(const char* path) {
    std::map<std::string, double> at;
    if (!path) return at;
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
        const size_t comma = line.find(',');
        if (comma != std::string::npos) at[line.substr(0, comma)] = std::atof(line.c_str() + comma + 1);
    }
    return at;
}

// The list's two jobs as that clock runs them: a look's rows out until `rowsUntil`, with what its rock's looks
// summed would give with it, and a sum out until `sumUntil`
struct BenchListJobs {
    bool rowsOut = false, sumOut = false;
    double rowsUntil = 0, sumUntil = 0;
    SCMiner::FiveListReads rows;           // the look whose rows are out, as read
    SCMiner::FiveListStretchSum summing;   // its rock's sum with it...
    SCMiner::FiveListSummed gives;         // ...and what that gives
    int sumStretch = -1, sumMass = 0;      // the rock of the sum that is out...
    SCMiner::FiveListSummed summed;        // ...and what it gives
    SCMiner::FiveListStretchSum nextSumming;   // the look kept to be read next (FiveListFeed::nextRows): its rock's
    SCMiner::FiveListSummed nextGives;         // sum with it, and what that gives
};

}  // namespace

int runPanelBench(const std::string& dir, const std::string& outCsv, int shard, int shards) {
    if (const char* cases = DEV_ENV("SCMINER_FIVE_LIST_SUM_CASES")) return runListSumCases(cases, outCsv);
    const std::vector<std::string> files = picturesIn(dir, "", true);

    SCMiner::OCREngine ocr;
    SCMiner::OCRConfig cfg;
    if (!ocr.initialize(cfg)) {
        // Not a reason to stop: this is what every fresh install is - no
        // tessdata beside the exe - and a bench that only runs with it can miss
        // a rock view that is dead on every such install. What is lost without
        // Tesseract is what this run then shows against one with it.
        std::cout << "no tessdata, as on a fresh install" << std::endl;
    }

    std::ofstream out(outCsv, std::ios::trunc);
    if (!out.is_open()) {
        std::cout << "cannot write " << outCsv << std::endl;
        return 1;
    }
    out << "file,found,figures,ore,mass,res,res_printed,inst,scu,"
           "box_x,box_y,box_w,box_h,ms,note";
    // SCMINER_FIVE_SEQUENCE=1: the frames are looks one after the other at
    // a 5.0 panel, fed in name order to a FiveSteadier as the app feeds it;
    // what it settles comes as more columns, and every look's figures, sure
    // or not, go to <out>.looks.jsonl. A shard is then a run of frames in a
    // row, not every n-th.
    const bool sequence = DEV_ENV("SCMINER_FIVE_SEQUENCE") != nullptr;
    // SCMINER_FIVE_LABEL_ROWS / _TWICE / _THIRD: the full log - each look's line also carries every cut of the
    // figures' rows, read for the log alone (fiveCutsJson), and the tally's state (fiveTallyJson)
    const bool fullLog = DEV_ENV("SCMINER_FIVE_LABEL_ROWS") != nullptr || DEV_ENV("SCMINER_FIVE_LABEL_TWICE") != nullptr ||
                         DEV_ENV("SCMINER_FIVE_LABEL_THIRD") != nullptr;
    SCMiner::FiveSteadier steadier;
    // Unless SCMINER_FIVE_TALLY=0: the look's rock - the steady_* columns, the rock on view - is the plain tally's of
    // the look's reads (FiveTally.h); the steadier still takes every look, asks for its reads and is let go as before
    SCMiner::FiveTally tally;
    // ...and its gives leave as the rock's figures as mined (FiveAsMined.h)
    SCMiner::FiveAsMined asMined;
    // ...and its stretch's list by the plain rule (FiveListRule.h), beside the rock on view, in the app's order
    // by the bench's clock (FiveListFeed, BenchListJobs); every look's list rows - each cut, the look summed alone
    // - go to <out>.lists.jsonl, whatever decides
    SCMiner::FiveListFeed listFeed;
    SCMiner::FiveListView listView;
    SCMiner::FiveListStretchSum listSum;
    BenchListJobs listJobs;
    const std::map<std::string, double> lookTimes = benchLookTimes(DEV_ENV("SCMINER_BENCH_LOOK_TIMES"));
    double lookAt = -BENCH_LOOK_S;   // the look's second
    std::string listShown;           // the list on view and the second it came
    double listSince = 0;
    std::ofstream looks, lists;
    size_t from = 0, to = files.size();
    if (sequence) {
        out << ",steady,steady_mass,steady_res,steady_inst,steady_resdelta,steady_instdelta,steady_scu,steady_note"
               ",contents,contents_note"
               ",sum,sum_lead,sum_given,sum_looks,sum_counted,sum_note,sum_near,sum_alone,sum_alone_lead,"
               "sumb,sumb_lead,sumb_looks,sumb_counted,sum_ms";
        out << ",list_stretch,list_asked,list_reading,list_rule,list_proved,list_view,list_view_mass,list_rows_ms,"
               "list_sum_ms,list_behind,list_at,list_view_s";
        looks.open(outCsv + ".looks.jsonl", std::ios::trunc);
        lists.open(outCsv + ".lists.jsonl", std::ios::trunc);
        if (shards > 1) {
            from = files.size() * (size_t)shard / (size_t)shards;
            to = files.size() * (size_t)(shard + 1) / (size_t)shards;
        }
    }
    out << std::endl;

    int done = 0;
    // BEDROCK_PANEL_KEEP=<folder>: every frame through the app's keep
    // (PanelKeep.h), the looks 0.7 s apart, and the cut of each frame with a
    // label column written there whatever the keep says, with its size and
    // what the write took
    const char* keepDir = DEV_ENV("BEDROCK_PANEL_KEEP");
    SCMiner::PanelKeep keep;
    int unseen = 0;   // looks in a row without the panel, for the steadier
    AppMisses appMisses;   // (SCMINER_BENCH_APP_MISSES: as the app lets it go)
    // the steadier reads by line the rows a rock still needs, as the app's does
    // (with the 5.0 model)
    steadier.readRowsWith(panelLinesFive());
    // ...and each row where its label stands as well, as the app's does
    // (FiveSteadier::readByLabel; SCMINER_FIVE_NO_BY_LABEL for the bench without)
    steadier.readByLabel(DEV_ENV("SCMINER_FIVE_NO_BY_LABEL") == nullptr);
    // ...and a rock only on independent evidence, as the app's (FiveSteadier::twoVoices;
    // SCMINER_FIVE_ONE_VOICE for the bench without)
    steadier.twoVoices(DEV_ENV("SCMINER_FIVE_ONE_VOICE") == nullptr);
    // The rock on view, for the composition the app reads for it on each look
    // that finds the panel's labels (Application::readContentsOnHud): the
    // steadier's last rock with its ore by line, until the panel is gone for
    // 8 looks. The column `contents` holds a whole list as ore:share:quality
    // per line, the inert rest as '-' (Application::takeRockContents' key).
    SCMiner::RockStats onView;
    // ...and what the looks of the rock on view read of each line of its list,
    // a second voice where a look's own lines give none, as the app's
    // (Application::contentsKept_; SCMINER_FIVE_LIST_VOICES): fed and used on
    // looks whose own mass read is that rock's, the voice in contents_note
    SCMiner::FiveListMemory kept;
    // ...and the rock's looks summed for its list, as the app's
    // (Application::contentsSum_, readFiveListSum; SCMINER_FIVE_LIST_SUM=0 off):
    // sum the app's way - fed on looks whose own mass read is the rock on
    // view's (app_detail::listSums) - and sumb, fed on every look read for the
    // rock on view (not weighed by another rock's mass), for comparison
    SCMiner::FiveListSum summed, summedB;
    // ...and once a sum gives its list, the app shows it and reads the rock's
    // list no more: the bench then reads no more looks into that sum and
    // writes the list it gave on each look of that rock (the same as summing
    // on: the sum does not change without looks) - a bench at the app's cost
    std::string doneKeyA, doneKeyB, doneNoteA;
    double doneLeadA = 0, doneLeadB = 0;
    // ...and where its view lets the rock go, the bench forgets the rock's
    // list memory and its sums as the app's view does (forgetRockLists,
    // Application::clearRockView) - else they live on into the next rock of
    // the same mass or one figure off
    const auto viewGone = [&]() {
        SCMiner::forgetRockLists(kept, summed);
        summedB = SCMiner::FiveListSum();
        listView.gone();
    };
    // The rule's list beside the rock on view as of the second `at`
    const auto listShow = [&](double at) {
        const SCMiner::FiveListRule& rule = listFeed.rule();
        const std::string key = SCMiner::fiveListKey(listView.look(onView.mass > 0, rule.stretch(), rule.list()));
        if (key == listShown) return;
        listShown = key;
        listSince = at;
    };
    // What the list's jobs have read by the second `now`, in the order they end, each to the rule at its second
    // (Application::takeFiveListLook)
    const auto listTake = [&](double now) {
        for (;;) {
            const bool rows = listJobs.rowsOut && listJobs.rowsUntil <= now;
            const bool sum = listJobs.sumOut && listJobs.sumUntil <= now;
            if (!rows && !sum) return;
            if (sum && (!rows || listJobs.sumUntil <= listJobs.rowsUntil)) {
                listJobs.sumOut = false;
                listFeed.sumRead(listJobs.sumStretch, listJobs.sumMass, listJobs.summed);
                listShow(listJobs.sumUntil);
                continue;
            }
            listJobs.rowsOut = false;
            if (listFeed.rowsRead(listJobs.rows)) {
                listSum = listJobs.summing;
                listJobs.sumOut = true;
                listJobs.sumUntil = listJobs.rowsUntil + BENCH_LIST_SUM_S;
                listJobs.sumStretch = listJobs.rows.stretch;
                listJobs.sumMass = listJobs.rows.mass;
                listJobs.summed = listJobs.gives;
            }
            // (the look kept meanwhile has its rows read next: its sum was had when it was taken - no other sum can
            // start before its rows are read, as one is out from the rows before until after them)
            const double read = listJobs.rowsUntil;
            SCMiner::FiveListReads next;
            if (listFeed.nextRows(next)) {
                listJobs.rowsOut = true;
                listJobs.rowsUntil = read + benchRowsS(next);
                listJobs.rows = std::move(next);
                listJobs.summing = std::move(listJobs.nextSumming);
                listJobs.gives = listJobs.nextGives;
            }
            listShow(read);
        }
    };
    for (size_t i = 0; i < files.size(); i++) {
        if (sequence ? (i < from || i >= to) : (shards > 1 && (int)(i % (size_t)shards) != shard)) continue;
        const cv::Mat frame = cv::imread(files[i], cv::IMREAD_COLOR);
        if (frame.empty()) continue;
        SCMiner::fiveHarvestFile(std::filesystem::path(files[i]).filename().string());
        const auto started = std::chrono::steady_clock::now();
        const double cpuAtStart = SCMiner::processCpuMs();
        const SCMiner::ScanPanel p = SCMiner::readScanPanel(frame, ocr, panelLines(), panelLinesFive());
        // in sequence mode the look goes to the steadier, which reads the
        // rows it still needs by line: part of the look's time
        SCMiner::RockStats rock;
        bool settled = false;
        SCMiner::FiveReads reads;   // the look's reads as the log writes them
        bool unread = false;        // ...the panel seen, the steadier left the look unread (the full log's mark)
        if (sequence) {
            // the bench's clock: this look's second, and what the list's jobs have read by then
            const auto timed = lookTimes.find(std::filesystem::path(files[i]).filename().string());
            lookAt = timed != lookTimes.end() ? timed->second : lookAt + BENCH_LOOK_S;
            listTake(lookAt);
            // the app lets a rock go after 8 looks without the panel
            // (RockViewHold) and clears the steadier with it
            const SCMiner::FiveLook& look = SCMiner::lastFiveLook();
            // (a look seen by colour only below the sure bar and not given is
            // a look without the panel where the ink saw none, as in the app:
            // see RockFeed.cpp)
            if (!look.seen || (look.colourBelowBar && !look.inkElsewhere)) unseen++;
            else unseen = 0;
            if (unseen == 8) {
                steadier.clear();
                onView = SCMiner::RockStats();
                viewGone();
            }
            const bool appUnseen = !look.seen || (look.colourBelowBar && !look.inkElsewhere);
            const bool appNoPanel = !look.seen;
            // (the app's view starts its count again on a look that read a rock:
            // one the steadier gave, or one sure of its three figures on its own
            // and not by colour under the sure bar - RockViewHold::read)
            const bool appRead = p.found && !look.colourBelowBar;
            settled = steadier.add(look, rock);
            unread = look.seen && !steadier.lastLook().seen;
            if (settled && look.colourBelowBar) unseen = 0;
            const bool noLook = !steadier.lastLook().seen;
            const bool noLookSix = appNoPanel || (noLook && steadier.linesOneNumeralApart());
            if (appMisses.clears(appUnseen, settled || appRead,
                                 appMisses.six() ? noLookSix : appMisses.five() ? noLook : appNoPanel)) {
                steadier.clear();
                onView = SCMiner::RockStats();
                viewGone();
            }
            reads = SCMiner::fiveReadsOf(steadier.lastLook(), SCMiner::fiveTallyDecides());
            if (SCMiner::fiveTallyDecides()) {
                if (tally.asksOre(reads)) SCMiner::fiveReadOre(reads, steadier.lastLook(), panelLinesFive());
                settled = tally.add(reads, rock);
                asMined.add(reads, settled, rock);
            }
            if (settled) {
                onView = rock;
                if (panelLinesFive() && p.oreRow.area() > 0) {
                    onView.ore = SCMiner::oreByLine(frame, p.oreRow, *panelLinesFive());
                }
            }
        }
        const double ms = std::chrono::duration<double, std::milli>(
                              std::chrono::steady_clock::now() - started).count();
        // SCMINER_LOOK_CPU: the look's process CPU beside its time, every
        // thread ("look_cpu,<file>,<ms>,<cpu ms>" on stdout)
        static const bool lookCpu = DEV_ENV("SCMINER_LOOK_CPU") != nullptr;
        if (lookCpu) {
            std::cout << "look_cpu," << std::filesystem::path(files[i]).filename().string() << "," << ms << ","
                      << SCMiner::processCpuMs() - cpuAtStart << std::endl;
        }
        if (keepDir) {
            using SCMiner::PanelKeep;
            const PanelKeep::Kept kept = keep.look(p, frame.size(), (double)i * 0.7);
            std::string name;
            const auto t0 = std::chrono::steady_clock::now();
            const bool wrote = keep.write(keepDir, frame, p, kept == PanelKeep::Kept::None ? PanelKeep::Kept::Rock : kept,
                                          PanelKeep::About(), &name);
            const double writeMs =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            std::error_code ec;
            const auto bytes = wrote ? std::filesystem::file_size(std::filesystem::path(keepDir) / (name + ".png"), ec) : 0;
            const cv::Rect cut = PanelKeep::cut(p, frame.size());
            std::cout << "keep " << std::filesystem::path(files[i]).filename().string() << " "
                      << (kept == PanelKeep::Kept::Rock ? "rock" : kept == PanelKeep::Kept::Unread ? "unread" : "-") << " "
                      << (wrote ? name : std::string("none")) << " " << cut.width << "x" << cut.height << " " << bytes
                      << " bytes " << writeMs << " ms" << std::endl;
        }
        const SCMiner::RockStats& r = p.stats;
        char figures[160];
        std::snprintf(figures, sizeof(figures), "%.0f,%.0f,%s,%.2f,%.2f", r.mass, r.resistance,
                      r.resistance < 0 ? "" : (r.resistanceAdjusted ? "colour" : "white"),
                      r.instability, r.scu);
        out << std::filesystem::path(files[i]).filename().string() << "," << (p.found ? 1 : 0)
            << "," << p.figuresRead << "," << SCMiner::csvQuoted(r.ore) << "," << figures << ","
            << p.box.x << "," << p.box.y << "," << p.box.width << "," << p.box.height << "," << (int)ms << ","
            << SCMiner::csvQuoted(p.note);
        if (sequence) {
            // the look as the steadier took it, with the rows it read
            looks << "{\"file\":\"" << std::filesystem::path(files[i]).filename().string()
                  << "\",\"look\":" << SCMiner::fiveLookJson(steadier.lastLook(), reads);
            if (fullLog && SCMiner::lastFiveLook().seen && logLinesFive())
                looks << ",\"cuts\":" << SCMiner::fiveCutsJson(SCMiner::lastFiveLook(), *logLinesFive(), unread);
            if (fullLog && SCMiner::fiveTallyDecides()) looks << ",\"tally\":" << SCMiner::fiveTallyJson(tally, reads);
            looks << "}\n";
            char steady[200];
            std::snprintf(steady, sizeof(steady), "%d,%.0f,%.0f,%.2f,%.0f,%.0f,%.2f", settled ? 1 : 0, rock.mass,
                          rock.resistance, rock.instability, rock.resistanceDelta, rock.instabilityDelta, rock.scu);
            out << "," << (settled ? std::string(steady) : std::string("0,,,,,,")) << "," << SCMiner::csvQuoted(steadier.note());
            SCMiner::RockContents contents;
            std::string key;
            std::string sumKey, sumNote, sumAlone, sumbKey;
            double sumLead = 0, sumNear = -1, sumAloneLead = 0, sumbLead = 0, sumMs = 0, sumCpu = 0;
            int sumGiven = 0, sumLooks = 0, sumCounted = 0, sumbLooks = 0, sumbCounted = 0;
            const auto r0 = std::chrono::steady_clock::now();
            const double rc0 = SCMiner::processCpuMs();
            if (onView.mass > 0 && p.labels.x >= 0 && frame.rows >= 900 && panelLines() && panelLinesFive()) {
                const bool voices = SCMiner::fiveListVoices() && p.labelGlyph == SCMiner::FIVE_PANEL;
                if (voices) kept.forRock(onView.mass, steadier.restarts());
                const bool own = voices && SCMiner::fiveOwnMassIs(steadier.lastLook(), onView.mass);
                SCMiner::readContentsOnLook(frame, p, steadier.lastLook(), onView, *panelLinesFive(), contents,
                                            own ? &kept : nullptr);
                if (own) kept.add(contents);
                if (SCMiner::fiveListSumOn() && p.labelGlyph == SCMiner::FIVE_PANEL) {
                    const auto s0 = std::chrono::steady_clock::now();
                    const double c0 = SCMiner::processCpuMs();
                    float mass = onView.mass, scu = onView.scu;
                    const bool weighed = SCMiner::fiveListWeighedBy(steadier.lastLook(), mass, scu);
                    const bool feedA = !weighed && SCMiner::fiveOwnMassIs(steadier.lastLook(), onView.mass);
                    const bool feedB = !weighed;
                    summed.forRock(onView.mass, steadier.restarts());
                    summedB.forRock(onView.mass, steadier.restarts());
                    if (summed.given == 0) doneKeyA.clear();
                    if (summedB.given == 0) doneKeyB.clear();
                    if (feedA && !doneKeyA.empty()) {
                        sumKey = doneKeyA;
                        sumLead = doneLeadA;
                        sumGiven = 1;
                        sumNote = doneNoteA + "; given before";
                        sumLooks = summed.given;
                        sumCounted = summed.counted;
                    }
                    if (feedB && !doneKeyB.empty()) {
                        sumbKey = doneKeyB;
                        sumbLead = doneLeadB;
                        sumbLooks = summedB.given;
                        sumbCounted = summedB.counted;
                    }
                    if ((feedA && doneKeyA.empty()) || (feedB && doneKeyB.empty())) {
                        const SCMiner::FiveListLook look =
                            SCMiner::fiveListLookOf(steadier.lastLook().list, steadier.lastLook().listWords,
                                                    *panelLinesFive());
                        SCMiner::FiveListSum one;
                        one.add(look);
                        const SCMiner::FiveListChoice alone = one.choose();
                        sumAlone = SCMiner::sumKeyOfChoice(alone);
                        sumAloneLead = alone.lead;
                        if (feedA && doneKeyA.empty()) {
                            sumNear = summed.nearest(look);
                            SCMiner::RockContents gives;
                            SCMiner::fiveListSumGives(look, onView.ore, mass, scu, summed, gives);
                            sumKey = gives.summed->list.whole ? SCMiner::sumKeyOfChoice(gives.summed->choice) : "";
                            sumLead = gives.summed->choice.lead;
                            sumGiven = gives.summed->choice.given ? 1 : 0;
                            sumNote = gives.summed->list.note;
                            sumLooks = summed.given;
                            sumCounted = summed.counted;
                            if (!sumKey.empty()) {
                                doneKeyA = sumKey;
                                doneLeadA = sumLead;
                                doneNoteA = sumNote;
                            }
                        }
                        if (feedB && doneKeyB.empty()) {
                            SCMiner::RockContents gives;
                            SCMiner::fiveListSumGives(look, onView.ore, mass, scu, summedB, gives);
                            sumbKey = gives.summed->list.whole ? SCMiner::sumKeyOfChoice(gives.summed->choice) : "";
                            sumbLead = gives.summed->choice.lead;
                            sumbLooks = summedB.given;
                            sumbCounted = summedB.counted;
                            if (!sumbKey.empty()) {
                                doneKeyB = sumbKey;
                                doneLeadB = sumbLead;
                            }
                        }
                    }
                    sumMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - s0).count();
                    sumCpu = SCMiner::processCpuMs() - c0;
                }
                char part[96];
                for (const SCMiner::RockPartRead& line : contents.parts) {
                    std::snprintf(part, sizeof(part), "%s:%.2f:%d;", line.inert ? "-" : line.ore.c_str(), line.percent,
                                  line.quality);
                    key += part;
                }
                if (!contents.whole) key.clear();
            }
            out << "," << SCMiner::csvQuoted(key) << "," << SCMiner::csvQuoted(contents.note);
            {
                char nums[160];
                out << "," << SCMiner::csvQuoted(sumKey);
                std::snprintf(nums, sizeof(nums), ",%.3f,%d,%d,%d,", sumLead, sumGiven, sumLooks, sumCounted);
                out << nums << SCMiner::csvQuoted(sumNote);
                std::snprintf(nums, sizeof(nums), ",%.3f,", sumNear);
                out << nums << SCMiner::csvQuoted(sumAlone);
                std::snprintf(nums, sizeof(nums), ",%.3f,", sumAloneLead);
                out << nums << SCMiner::csvQuoted(sumbKey);
                std::snprintf(nums, sizeof(nums), ",%.3f,%d,%d,%.1f", sumbLead, sumbLooks, sumbCounted, sumMs);
                out << nums;
                // SCMINER_LOOK_CPU: the list's reading and the sum's part of it
                static const bool lookCpu = DEV_ENV("SCMINER_LOOK_CPU") != nullptr;
                if (lookCpu) {
                    std::cout << "list_cpu," << std::filesystem::path(files[i]).filename().string() << ","
                              << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - r0).count()
                              << "," << SCMiner::processCpuMs() - rc0 << "," << sumMs << "," << sumCpu << std::endl;
                }
            }
            // The list by the rule of the tally's stretch, in the app's order: the look's rows and sums read once into
            // `listed` and the log line written from it; the rule takes the look as the app's jobs bring it - one
            // taken while an earlier look's rows are out counts without its own - and its list stands beside the
            // tally's rock on view
            {
                const bool tallied = SCMiner::fiveTallyDecides();
                const SCMiner::FiveLook& look = steadier.lastLook();
                SCMiner::FiveListReads listed;
                if (tallied) {
                    listed.stretch = tally.stretch();
                    listed.counted = tally.counted();
                    listed.mass = tally.leadingMass();
                    listed.at = lookAt;
                    listed.behind = listFeed.rowsOut();
                    if (settled) listView.given(listed.stretch);
                }
                // (its rock's sum with this look, should the sum's job come to run for it: where its rows are asked -
                // now, or once the rows out are read where it is kept to be read next)
                const bool sums = tallied && listFeed.rule().asks(listed.stretch, listed.counted, listed.mass);
                SCMiner::FiveListStretchSum summing;
                if (sums) summing = listSum;
                // (under 900 lines no list rather than a wrong one, as the app)
                if (look.seen && frame.rows >= 900 && panelLinesFive()) {
                    SCMiner::readFiveListLook(look.list, look.listWords, look.scale, *panelLinesFive(),
                                              sums ? &summing : nullptr, true, listed);
                }
                bool asked = false;
                if (tallied) {
                    SCMiner::FiveListReads taken = listed;   // (the sum comes by its own job: listTake)
                    taken.summed = SCMiner::FiveListSummed();
                    asked = listFeed.look(taken, !taken.rows.empty());
                    if (asked) {
                        listJobs.rowsOut = true;
                        listJobs.rowsUntil = lookAt + benchRowsS(taken);
                        listJobs.rows = std::move(taken);
                        listJobs.summing = std::move(summing);
                        listJobs.gives = listed.summed;
                    } else if (listed.behind && !taken.rows.empty()) {
                        listJobs.nextSumming = std::move(summing);   // (kept to be read next: FiveListFeed::look)
                        listJobs.nextGives = listed.summed;
                    }
                    listShow(lookAt);
                }
                lists << "{\"file\":\"" << std::filesystem::path(files[i]).filename().string()
                      << "\",\"list\":" << SCMiner::fiveListJson(listed) << "}\n";
                char nums[96];
                std::snprintf(nums, sizeof(nums), ",%d,%d,", listed.stretch, asked ? 1 : 0);
                out << nums << SCMiner::csvQuoted(SCMiner::fiveListKey(SCMiner::fiveListReading(listed.rows))) << ","
                    << SCMiner::csvQuoted(tallied ? SCMiner::fiveListKey(listFeed.rule().list()) : std::string());
                std::snprintf(nums, sizeof(nums), ",%d,", tallied && listFeed.rule().proved() ? 1 : 0);
                out << nums << SCMiner::csvQuoted(listShown);
                std::snprintf(nums, sizeof(nums), ",%.0f,%.1f,%.1f,%d,", onView.mass, listed.rowsMs, listed.sumMs,
                              listed.behind ? 1 : 0);
                out << nums;
                if (tallied) {
                    std::snprintf(nums, sizeof(nums), "%.3f", lookAt);
                    out << nums;
                }
                out << ",";
                if (!listShown.empty()) {
                    std::snprintf(nums, sizeof(nums), "%.3f", listSince);
                    out << nums;
                }
            }
        }
        out << std::endl;
        if (++done % 25 == 0) std::cout << done << " read" << std::endl;
    }
    std::cout << done << " frames into " << outCsv << std::endl;
    return 0;
}

// The line reader for the gauge's figure, as the app hands it over (see
// readLaserRange), and whose gauge a 5.0 panel's labels place: the app has
// the log's ship, the bench SCMINER_RANGE_SHIP (golem, prospector) or, in a
// replay, a glyph column like "5:golem"
SCMiner::TextLineReader* gaugeLines() {
    return panelLines();
}

const char* gaugeShip() {
    return DEV_ENV("SCMINER_RANGE_SHIP");
}

namespace {

// The gauge's CSV, the bench's and its replay's alike: the replay is there to be compared with the bench
constexpr const char* GAUGE_CSV_HEADER =
    "file,found,labels_x,labels_y,scale,glyph,metres,pointer_x,pointer_y,tilt,least,lead,panel_ms,gauge_ms,note";

void writeGaugeRow(std::ostream& out, const std::string& name, const SCMiner::ScanPanel& p,
                   const SCMiner::LaserRangeLook& g, double panelMs, double gaugeMs) {
    char line[256];
    std::snprintf(line, sizeof(line), "%s,%d,%d,%d,%.3f,%c,%d,%.1f,%.1f,%.0f,%.2f,%.2f,%.1f,%.2f,", name.c_str(),
                  p.found ? 1 : 0, p.labels.x, p.labels.y, p.labelScale, p.labelGlyph ? p.labelGlyph : '-', g.metres,
                  g.pointer.x, g.pointer.y, g.tilt, g.least, g.lead, panelMs, gaugeMs);
    out << line << SCMiner::csvQuoted(g.note) << std::endl;
}

}  // namespace

// The gauge alone on the frames an earlier --gaugebench run lists, each with
// the labels that run found (its CSV's file, found, labels_x, labels_y, scale
// and glyph): the panel is not read again, so a change to the gauge reader
// is compared on the very same labels, in a fraction of the time.
int runGaugeReplay(const std::string& dir, const std::string& labelsCsv, const std::string& outCsv, bool toneMapped) {
    std::ifstream in(labelsCsv);
    if (!in.is_open()) {
        std::cout << "cannot read " << labelsCsv << std::endl;
        return 1;
    }
    std::ofstream out(outCsv, std::ios::trunc);
    if (!out.is_open()) {
        std::cout << "cannot write " << outCsv << std::endl;
        return 1;
    }
    out << GAUGE_CSV_HEADER << std::endl;
    std::string row;
    std::getline(in, row);  // the header
    int done = 0, read = 0, looked = 0;
    double gaugeMs = 0;
    while (std::getline(in, row)) {
        if (!row.empty() && row.back() == '\r') row.pop_back();
        std::vector<std::string> field;
        size_t from = 0;
        for (int k = 0; k < 6; k++) {
            const size_t comma = row.find(',', from);
            if (comma == std::string::npos) break;
            field.push_back(row.substr(from, comma - from));
            from = comma + 1;
        }
        if (field.size() < 6) continue;
        SCMiner::ScanPanel p;
        p.found = field[1] == "1";
        p.labels = cv::Point(std::atoi(field[2].c_str()), std::atoi(field[3].c_str()));
        p.labelScale = std::atof(field[4].c_str());
        p.labelGlyph = field[5] == "-" ? 0 : field[5][0];
        const std::string ship = field[5].size() > 2 && field[5][1] == ':' ? field[5].substr(2) : std::string();
        SCMiner::LaserRangeLook g;
        double gms = 0;
        if (p.labels.x >= 0) {
            const cv::Mat frame = cv::imread((std::filesystem::path(dir) / field[0]).string(), cv::IMREAD_COLOR);
            if (frame.empty()) continue;
            const auto t1 = std::chrono::steady_clock::now();
            g = SCMiner::readLaserRange(frame, p, toneMapped, gaugeLines(), ship.empty() ? gaugeShip() : ship.c_str());
            gms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
            looked++;
        } else {
            g.note = "no labels";
        }
        writeGaugeRow(out, field[0], p, g, 0.0, gms);
        done++;
        if (g.metres > 0) read++;
        gaugeMs += gms;
    }
    std::cout << done << " frames, " << read << " gauges read, " << (looked ? gaugeMs / looked : 0.0)
              << " ms a gauge look on " << looked << " with labels, into " << outCsv << std::endl;
    return 0;
}

int runGaugeBench(const std::string& dir, const std::string& prefixGiven, const std::string& outCsv) {
    // a prefix "hdr:...": the frames are HDR desktops tone mapped the way
    // DxgiCapture does it, as the app's own scan recordings hold them
    const bool toneMapped = prefixGiven.rfind("hdr:", 0) == 0;
    const std::string prefix = toneMapped ? prefixGiven.substr(4) : prefixGiven;
    // a prefix "@<earlier bench.csv>": that run's frames and labels
    if (!prefix.empty() && prefix[0] == '@') return runGaugeReplay(dir, prefix.substr(1), outCsv, toneMapped);
    const std::vector<std::string> files = picturesIn(dir, prefix, true);
    SCMiner::OCREngine ocr;
    SCMiner::OCRConfig cfg;
    if (!ocr.initialize(cfg)) std::cout << "no tessdata, as on a fresh install" << std::endl;
    std::ofstream out(outCsv, std::ios::trunc);
    if (!out.is_open()) {
        std::cout << "cannot write " << outCsv << std::endl;
        return 1;
    }
    out << GAUGE_CSV_HEADER << std::endl;
    int done = 0, read = 0;
    double gaugeMs = 0;
    for (const std::string& file : files) {
        const cv::Mat frame = cv::imread(file, cv::IMREAD_COLOR);
        if (frame.empty()) continue;
        const auto t0 = std::chrono::steady_clock::now();
        const SCMiner::ScanPanel p = SCMiner::readScanPanel(frame, ocr, panelLines(), panelLinesFive());
        const auto t1 = std::chrono::steady_clock::now();
        const SCMiner::LaserRangeLook g = SCMiner::readLaserRange(frame, p, toneMapped, gaugeLines(), gaugeShip());
        const auto t2 = std::chrono::steady_clock::now();
        const double pms = std::chrono::duration<double, std::milli>(t1 - t0).count();
        const double gms = std::chrono::duration<double, std::milli>(t2 - t1).count();
        writeGaugeRow(out, std::filesystem::path(file).filename().string(), p, g, pms, gms);
        done++;
        if (g.metres > 0) read++;
        gaugeMs += gms;
        if (done % 50 == 0) std::cout << done << " frames, " << read << " read" << std::endl;
    }
    std::cout << done << " frames, " << read << " gauges read, " << (done ? gaugeMs / done : 0.0)
              << " ms a gauge look, into " << outCsv << std::endl;
    return 0;
}

// Runs the WHOLE chain on saved frames the way the live scan does it: locate
// the marker, then read the candidates in order. On frames from a recording
// it counts how many frames of an approach actually yield the value, and
// what the others produce instead.
int runPipelineOnFiles(const std::vector<std::string>& files) {
    SCMiner::OCRConfig ocrConfig;
    ocrConfig.tessdataPath = "./tessdata";
    ocrConfig.pageSegMode = 8;
    ocrConfig.minConfidence = 20.0;

    SCMiner::OCREngine ocr;
    const bool ocrReady = ocr.initialize(ocrConfig);
    if (!ocrReady) std::cerr << "Tesseract not available (no tessdata) - OCR paths stay off." << std::endl;

    SCMiner::GlyphReader reader;
    reader.loadTemplates("./glyphs");
    SCMiner::ScreenCapture capture;
    SCMiner::SignatureAnalyzer analyzer;
    auto policy = SCMiner::makeReadingPolicy(analyzer);
    auto isSignature = [&analyzer](int v) { return analyzer.isSingleSignature(v); };
    auto isSum = [&analyzer](int v) { return analyzer.isKnownSignature(v); };
    const std::vector<int> known = analyzer.knownSignatures();
    // The second reader, as the live scan runs it; SCMINER_NO_TEXTLINE=1
    // measures the glyph reader alone
    SCMiner::TextLineReader textLines;
    if (!DEV_ENV("SCMINER_NO_TEXTLINE")) {
        if (!textLines.loadEmbedded()) std::cerr << "The second reader could not be loaded." << std::endl;
    }
    // What counts as a table value for it: what the analyser explains exactly
    // (as live). SCMINER_TEXTLINE_STRICT=1: the scan's own test instead - one
    // ore, one field or a pair - which on the labelled frames lost a real
    // 86,000 and let the glyph reader's 88,000 stand
    static const bool strictKnown = DEV_ENV("SCMINER_TEXTLINE_STRICT") != nullptr;
    // Two rules to weigh against today's, on the same frames:
    //   HOLD        where the readers differ, the frame yields NOTHING - the
    //               next scan is 300 ms away and usually settles it
    //   NOFALLBACK  the second reader never reads a row on its own
    static const bool holdOnDisagree = DEV_ENV("SCMINER_TEXTLINE_HOLD") != nullptr;
    static const bool noFallback = DEV_ENV("SCMINER_TEXTLINE_NOFALLBACK") != nullptr;
    auto lineKnown = [&analyzer](int v) {
        return strictKnown ? analyzer.isKnownSignature(v) : analyzer.explainsExactly(v);
    };

    // Other monitors, without one: SCMINER_SIM_SCALE grows or shrinks every
    // input picture first (1.5 shows 1440p footage the way 4K draws it),
    // SCMINER_HUD_SCALE tells the reader what the live app would know from
    // the viewport. Both 1 when unset.
    const double simScale = DEV_ENV("SCMINER_SIM_SCALE") ? std::atof(DEV_ENV("SCMINER_SIM_SCALE")) : 1.0;
    if (DEV_ENV("SCMINER_HUD_SCALE")) {
        SCMiner::GlyphReader::setHudScale(std::atof(DEV_ENV("SCMINER_HUD_SCALE")));
    }
    if (const char* native = DEV_ENV("SCMINER_READ_NATIVE")) {
        SCMiner::GlyphReader::setReadAtNativeScale(native[0] != '0');
    }
    if (simScale != 1.0 || SCMiner::GlyphReader::hudScale() != 1.0) {
        std::cout << "simulated picture scale " << simScale << ", hud scale "
                  << SCMiner::GlyphReader::hudScale()
                  << (SCMiner::GlyphReader::readAtNativeScale() ? ", reader at native scale" : "") << std::endl;
    }

    int read = 0;
    int fromSidecar = 0;
    std::map<int, int> tally;

    // Where the time goes. A scan that takes longer than the live interval
    // is a scan the player waits for, so every stage is clocked.
    using Clock = std::chrono::steady_clock;
    auto msSince = [](Clock::time_point t) {
        return std::chrono::duration<double, std::milli>(Clock::now() - t).count();
    };
    double totalLocate = 0.0, totalRead = 0.0, totalOcr = 0.0, totalFrame = 0.0, totalLines = 0.0;
    int frames = 0;

    for (const auto& file : files) {
        cv::Mat image = cv::imread(file, cv::IMREAD_COLOR);
        if (image.empty()) {
            std::cout << file << " -> could not load image" << std::endl;
            continue;
        }
        if (simScale > 0.0 && std::abs(simScale - 1.0) > 0.001) {
            cv::resize(image, image, cv::Size(), simScale, simScale,
                       simScale > 1.0 ? cv::INTER_CUBIC : cv::INTER_AREA);
        }

        // The app never hands the locator the whole screen: it searches the
        // area around the aim box - the box plus the tracking margin - and
        // reads the candidates nearest the aim point first. A snapshot
        // carries that geometry in the .txt beside it; a frame without one
        // (the recorded clips ARE the search area) is taken as it is, with
        // its centre for the aim point. On 68 MOLE snapshots searched whole,
        // the turret's own readouts left and right of the canopy took every
        // probe and the marker in the box was never looked at (3 read); on
        // the app's area the same marker came up third.
        const SearchArea searched = searchAreaOf(file, image.size());
        if (searched.fromSidecar) fromSidecar++;
        const cv::Rect area = searched.area;
        cv::Mat search = image(area);

        const auto frameStart = Clock::now();
        // SCMINER_MAX_LABELS sweeps what the live scan uses (SCAN_CANDIDATES)
        static const int maxLabels = DEV_ENV("SCMINER_MAX_LABELS")
                                         ? std::atoi(DEV_ENV("SCMINER_MAX_LABELS")) : 12;
        auto labels = capture.locateSignatureLabels(search, maxLabels);
        nearestAimFirst(labels, searched.aimInArea);
        const double locateMs = msSince(frameStart);
        double readMs = 0.0, ocrMs = 0.0, lineMs = 0.0;
        std::optional<int> value;
        std::string how;
        cv::Rect where;   // which candidate the value came from
        std::string detail;   // ...and the measurements it was judged by
        std::string unknownGood;   // a clean row the table refused, if any
        // The second reader's word on it, for the line: "nn agrees 68000 97/91 55ms"
        auto opinionNote = [](const SCMiner::TextLineReader::Opinion& o) {
            std::ostringstream n;
            n << " nn " << SCMiner::TextLineReader::name(o.verdict);
            if (o.value) n << " " << o.value;
            n << " " << static_cast<int>(std::lround(o.line.mean * 100)) << "/"
              << static_cast<int>(std::lround(o.line.least * 100)) << " " << static_cast<int>(o.line.ms) << "ms";
            // what it read, for weighing a rule on the line's text
            static const bool withText = DEV_ENV("SCMINER_PIPE_TEXT") != nullptr;
            if (withText) n << " '" << o.line.text << "'";
            if (withText && o.left.ms > 0) n << " left '" << o.left.text << "'";
            return n.str();
        };
        // Every row the second reader read again with the pin's room on the
        // left (SCMINER_PIPE_LEFT=1), for weighing that rule: where, what it
        // made of the row, and of the row with the room
        static const bool withLefts = DEV_ENV("SCMINER_PIPE_LEFT") != nullptr;
        std::string lefts;
        auto noteLeft = [&](const SCMiner::TextLineReader::Opinion& o, const cv::Rect& label) {
            if (!withLefts || o.left.ms <= 0) return;
            std::ostringstream n;
            n << " | left " << (label.x + area.x) << "," << (label.y + area.y) << " "
              << SCMiner::TextLineReader::name(o.verdict) << " '" << o.line.text << "' -> '" << o.left.text << "'";
            lefts += n.str();
        };
        // Rows the second reader refuted (Verdict::Refutes): the glyph
        // reader's value on them, as the live scan drops it
        std::string refuted;
        int linesLeft = SCMiner::TextLineReader::FALLBACK_CANDIDATES;
        // What the second reader tries once the glyph reader has tried every
        // candidate (as live - see Application::processScanWithGUI)
        struct LineTry {
            cv::Rect label;
            SCMiner::GlyphReader::Reading reading;
            std::optional<int> cutter;
        };
        std::vector<LineTry> lineTries;

        // Same budget the live scan uses (src/app/AppInternal.h, SECOND_CHANCE_CANDIDATES)
        int nearestLeft = 3;
        for (const auto& label : labels) {
            cv::Mat crop = search(label);
            // Where the locator saw the row inside this crop
            cv::Rect rowHint;
            if (auto row = capture.rowOf(label)) {
                rowHint = cv::Rect(row->x - label.x, row->y - label.y, row->width, row->height);
            }

            SCMiner::GlyphReader::Reading reading;
            const auto readStart = Clock::now();
            auto glyphValue = reader.read(crop, &reading, isSignature, &known, isSum,
                                          rowHint.area() > 0 ? &rowHint : nullptr,
                                          nearestLeft-- > 0, capture.takeProbed(label).get());
            // The ship's own emission readouts are no marker (ShipReadouts.h)
            const bool readout =
                reading.digitBox.area() > 0 && SCMiner::amongShipReadouts(search, reading.digitBox + label.tl());
            readMs += msSince(readStart);
            // SCMINER_PIPE_CANDS=1: every candidate as the reader saw it, one line each, in
            // the frame's pixels - for laying another recogniser over the very same crops
            static const bool listCandidates = DEV_ENV("SCMINER_PIPE_CANDS") != nullptr;
            if (listCandidates) {
                std::cout << "  cand " << (label.x + area.x) << "," << (label.y + area.y) << " " << label.width << "x"
                          << label.height << " pin " << static_cast<int>(std::lround(reading.pinScore * 100))
                          << " marker " << (reading.markerLikely ? 1 : 0) << " value " << (glyphValue ? *glyphValue : 0);
                if (rowHint.area() > 0) {
                    std::cout << " row " << (label.x + area.x + rowHint.x) << "," << (label.y + area.y + rowHint.y) << " "
                              << rowHint.width << "x" << rowHint.height;
                }
                if (reading.digitBox.area() > 0) {
                    std::cout << " digits " << (label.x + area.x + reading.digitBox.x) << ","
                              << (label.y + area.y + reading.digitBox.y) << " " << reading.digitBox.width << "x"
                              << reading.digitBox.height;
                }
                std::cout << " glyphs " << reading.glyphCount << " raw ";
                for (int d : reading.digits) std::cout << (d < 0 ? '?' : static_cast<char>('0' + d));
                if (reading.digits.empty()) std::cout << "-";
                std::cout << " wm " << static_cast<int>(std::lround(reading.weakest)) << "/"
                          << static_cast<int>(std::lround(reading.mean));
                if (reading.plate.area() > 0) {
                    std::cout << " plate " << (label.x + area.x + reading.plate.x) << ","
                              << (label.y + area.y + reading.plate.y) << " " << reading.plate.width << "x"
                              << reading.plate.height;
                }
                if (readout) std::cout << " readouts";
                std::cout << std::endl;
            }
            if (readout) continue;
            if (glyphValue) {
                // A structurally clean row that spells no table value: what the
                // table filter alone is holding back. Counted to know what
                // opening the table to two-ore sums would let through.
                if (SCMiner::GlyphReader::goodEnough(reading) &&
                    !analyzer.isKnownSignature(*glyphValue) && unknownGood.empty()) {
                    std::ostringstream u;
                    u << " unknown-good " << *glyphValue << " pin "
                      << static_cast<int>(std::lround(reading.pinScore * 100))
                      << (reading.separator ? " sep+" : " sep-") << " w/m "
                      << static_cast<int>(std::lround(reading.weakest)) << "/"
                      << static_cast<int>(std::lround(reading.mean))
                      << " dc/pc " << static_cast<int>(std::lround(reading.digitChroma)) << "/"
                      << static_cast<int>(std::lround(reading.pinChroma))
                      << (reading.repaired ? " rep" : "") << " at " << label.x << "," << label.y
                      << " " << label.width << "x" << label.height;
                    unknownGood = u.str();
                }
                // One ore or one field, base times count, on the reader's own
                // bar; anything the table only reaches by adding two things
                // - or not at all - on the strict one (see strictlyGood).
                // The distance labels of the LAMP clips ("4.1km", "535.2m")
                // landed on ore-plus-field splits at weakest 80-85.
                std::string exactName; int exactCount = 0;
                const bool single = analyzer.isExactMatch(*glyphValue, exactName, exactCount);
                const bool sum = !single && analyzer.isKnownSignature(*glyphValue);
                if (SCMiner::GlyphReader::goodEnough(reading) &&
                    (single || (sum && SCMiner::GlyphReader::wellPinned(reading)) ||
                     (reading.unknown && SCMiner::GlyphReader::strictlyGood(reading))) &&
                    !SCMiner::GlyphReader::ambiguousValue(reading, isSum, SCMiner::GlyphReader::ambiguityLead())) {
                    value = *glyphValue;
                    how = reading.unknown ? "unknown" : (reading.grid ? "grid" : "glyphs");
                    where = label + area.tl();   // in the frame's pixels
                    {
                        std::ostringstream d;
                        d << " pin " << static_cast<int>(std::lround(reading.pinScore * 100))
                          << (reading.separator ? " sep+" : " sep-")
                          << " w/m " << static_cast<int>(std::lround(reading.weakest)) << "/"
                          << static_cast<int>(std::lround(reading.mean))
                          << " lead " << static_cast<int>(std::lround(reading.minMargin))
                          << " dc/pc " << static_cast<int>(std::lround(reading.digitChroma)) << "/"
                          << static_cast<int>(std::lround(reading.pinChroma))
                          << " gap " << static_cast<int>(std::lround(reading.commaGap * 100))
                          << (reading.repaired ? " rep" : "")
                          << (reading.pinSlid ? " slid" : "");
                        detail = d.str();
                    }
                    // The second reader reads the same row, as in the live
                    // scan. Agreeing, it backs the value; reading another
                    // table value, it overrules it - live, that value then
                    // has to come back before it is shown (src/app/ScanLoop.cpp)
                    if (textLines.ready()) {
                        const auto opinion = textLines.judge(search, label.tl(), reading, *glyphValue, lineKnown);
                        lineMs += opinion.line.ms + opinion.left.ms;
                        noteLeft(opinion, label);
                        detail += opinionNote(opinion);
                        // As live: a row the second reader reads written as no
                        // signature is no marker's, and the next candidate has
                        // its turn (Application::processScanWithGUI)
                        // ...as is a row it reads as UI text (ShipReadouts.h)
                        if (opinion.verdict == SCMiner::TextLineReader::Verdict::Refutes ||
                            SCMiner::writtenAsUiText(opinion.line.text)) {
                            std::ostringstream r;
                            r << " refuted " << *glyphValue << " at " << (label.x + area.x) << "," << (label.y + area.y)
                              << detail;
                            refuted += r.str();
                            value.reset();
                            how.clear();
                            where = cv::Rect();
                            detail.clear();
                            continue;
                        }
                        if (opinion.verdict == SCMiner::TextLineReader::Verdict::Agrees) {
                            how = "agreed";
                        } else if (opinion.verdict == SCMiner::TextLineReader::Verdict::Differs ||
                                   opinion.verdict == SCMiner::TextLineReader::Verdict::Doubts) {
                            const bool overrule = opinion.verdict == SCMiner::TextLineReader::Verdict::Differs;
                            if (holdOnDisagree) {
                                std::ostringstream d;
                                d << " held: glyphs " << *glyphValue << " vs line " << opinion.value << detail;
                                detail = d.str();
                                value.reset();
                                how = "held";
                            } else if (overrule) {
                                value = opinion.value;
                                how = "overruled";
                            } else {
                                how = "doubted";   // the glyph reader's value, which stands (only noted live)
                            }
                        }
                    }
                    break;
                }
            }
            if (!reading.markerLikely || reading.pinScore < SCMiner::GlyphReader::OCR_MIN_PIN) continue;
            // A marker the glyph reader could not read, kept for the second
            // reader - the first few such candidates only
            if (textLines.ready() && linesLeft > 0 && reading.digitBox.area() > 0) {
                linesLeft--;
                lineTries.push_back({label, reading, glyphValue});
            }
            // As in the live loop: Tesseract only confirms a cutter value
            // that is a signature, so it is not asked about anything else
            if (!analyzer.isKnownSignature(reading.value)) continue;

            // Tesseract is opt-in (SCMINER_OCR=1). Measured on 924 live
            // frames and the 74-crop benchmark: 0 of 68 live readings and
            // none of the 72 benchmark reads needed it, while an attempt
            // cost up to 1.5 s per frame in 20-40 Tesseract calls.
            static const bool useOcr = DEV_ENV("SCMINER_OCR") != nullptr;
            if (!useOcr || !ocrReady) continue;
            const auto ocrStart = Clock::now();
            auto renderings = capture.preprocessCandidates(crop);
            auto ocrValue = ocr.recognizeBest(renderings, policy);
            ocrMs += msSince(ocrStart);
            if (ocrValue && ocr.getLastConfidence() >= SCMiner::MIN_OCR_CONFIDENCE &&
                analyzer.isKnownSignature(*ocrValue) && *ocrValue == reading.value) {
                value = *ocrValue;
                how = "ocr";
                where = label;
                {
                    std::ostringstream d;
                    std::string raw = ocr.getLastRawText();
                    for (char& c : raw) if (c == '\n' || c == '\r' || c == '"') c = ' ';
                    d << " pin " << static_cast<int>(std::lround(reading.pinScore * 100))
                      << " conf " << static_cast<int>(std::lround(ocr.getLastConfidence()))
                      << " cutter " << reading.value << " w/m " << static_cast<int>(std::lround(reading.weakest))
                      << "/" << static_cast<int>(std::lround(reading.mean))
                      << " raw \"" << raw << "\"";
                    detail = d.str();
                }
                break;
            }
        }

        // Nothing the glyph reader would stand behind anywhere: the second
        // reader reads the marker-like rows it kept
        if (!value && !noFallback) {
            for (const auto& tried : lineTries) {
                const auto opinion = textLines.judge(search, tried.label.tl(), tried.reading, std::nullopt, lineKnown);
                lineMs += opinion.line.ms + opinion.left.ms;
                noteLeft(opinion, tried.label);
                if (opinion.verdict != SCMiner::TextLineReader::Verdict::Reads) continue;
                value = opinion.value;
                how = "neural";
                where = tried.label + area.tl();
                std::ostringstream d;
                d << " pin " << static_cast<int>(std::lround(tried.reading.pinScore * 100)) << " cutter "
                  << (tried.cutter ? *tried.cutter : 0) << " w/m "
                  << static_cast<int>(std::lround(tried.reading.weakest)) << "/"
                  << static_cast<int>(std::lround(tried.reading.mean)) << " glyphs " << tried.reading.glyphCount
                  << opinionNote(opinion);
                detail = d.str();
                break;
            }
        }

        std::cout << std::filesystem::path(file).filename().string()
                  << " -> " << labels.size() << " candidate(s), ";
        if (value) {
            std::cout << *value << " (" << how << ") at " << where.x << "," << where.y << " "
                      << where.width << "x" << where.height << detail;
            read++;
            tally[*value]++;
        } else {
            std::cout << "nothing";
        }
        std::cout << refuted << unknownGood << lefts;
        const double frameMs = msSince(frameStart);
        std::cout << " [ms " << static_cast<int>(frameMs) << ": locate " << static_cast<int>(locateMs)
                  << " read " << static_cast<int>(readMs) << " ocr " << static_cast<int>(ocrMs) << " nn "
                  << static_cast<int>(lineMs) << "]";
        std::cout << std::endl;
        totalLocate += locateMs;
        totalRead += readMs;
        totalOcr += ocrMs;
        totalLines += lineMs;
        totalFrame += frameMs;
        frames++;
    }

    if (frames > 0) {
        std::cout << "\naverage ms per frame: " << static_cast<int>(totalFrame / frames)
                  << " (locate " << static_cast<int>(totalLocate / frames)
                  << ", read " << static_cast<int>(totalRead / frames)
                  << ", ocr " << static_cast<int>(totalOcr / frames)
                  << ", second reader " << static_cast<int>(totalLines / frames) << ")" << std::endl;
        const auto& p = SCMiner::GlyphReader::profile();
        auto per = [&](double ms) { return static_cast<int>(ms / frames); };
        std::cout << "  locator: tophat " << per(p.locTophatMs) << " rows " << per(p.locRowsMs)
                  << " probes " << per(p.locProbeMs) << " (" << p.probes / frames << " probes/frame, "
                  << p.extracts / frames << " extracts)" << std::endl;
        std::cout << "  reader: " << p.reads / frames << " reads/frame, analyse " << per(p.analyseMs)
                  << " rows " << per(p.rowsMs) << " (of which doubled " << per(p.doubledMs)
                  << ") whole " << per(p.wholeMs) << " grid " << per(p.gridMs) << " (" << p.grids / frames
                  << " grids/frame)" << std::endl;
        std::cout << "  pin scoring: " << per(p.pinMs) << " ms/frame over " << p.pins / frames
                  << " strips/frame" << std::endl;
        std::cout << "  locator fallback (colour/dark): rows " << per(p.locFallbackRowsMs) << " probes "
                  << per(p.locFallbackProbeMs) << std::endl;
        SCMiner::reportReaderStages(std::cout, frames);
        std::cout << "  probe stages: analyse " << per(p.probeAnalyseMs) << " rows " << per(p.probeRowsMs)
                  << " whole " << per(p.probeWholeMs) << std::endl;
    }
    std::cout << "\n" << read << " of " << files.size() << " frames produced a value";
    if (fromSidecar > 0) std::cout << " (" << fromSidecar << " searched on the app's own area)";
    if (!tally.empty()) {
        std::cout << ":";
        for (const auto& [value, count] : tally) std::cout << " " << value << " x" << count;
    }
    std::cout << std::endl;
    return 0;
}


// A recorded picture made over the way another screen or other light would
// show it (SCMINER_REFINERY_AUGMENT), for the refinery bench: the terminals
// were recorded at 5120x1440 in three lights, and the reader has to stand
// everything else. Steps run in turn, ';' between them - scale=0.75,
// zoom=1.3 (nearer), shrink=0.6 (further off), crop=16:9 (the middle of
// it), tint=1.15,1,0.8 (red, green, blue), gain=0.7, gamma=1.3, blur=1.0,
// jpeg=70, rotate=0.5 (degrees), noise=6.
cv::Mat augmented(const cv::Mat& frame, const std::string& spec) {
    cv::Mat out = frame.clone();
    std::stringstream steps(spec);
    std::string step;
    while (std::getline(steps, step, ';')) {
        const size_t eq = step.find('=');
        if (eq == std::string::npos) continue;
        const std::string name = step.substr(0, eq), value = step.substr(eq + 1);
        const double v = std::atof(value.c_str());
        if (name == "scale" && v > 0) {
            cv::resize(out, out, cv::Size(), v, v, v < 1 ? cv::INTER_AREA : cv::INTER_CUBIC);
        } else if (name == "zoom" && v > 1) {
            // nearer: the middle of it, made as large as the whole
            const cv::Size inner(static_cast<int>(std::lround(out.cols / v)), static_cast<int>(std::lround(out.rows / v)));
            const cv::Rect middle((out.cols - inner.width) / 2, (out.rows - inner.height) / 2, inner.width, inner.height);
            const cv::Mat part = out(middle).clone();   // (never resized into itself)
            cv::resize(part, out, out.size(), 0, 0, cv::INTER_CUBIC);
        } else if (name == "shrink" && v > 0 && v < 1) {
            // further off: the whole of it smaller, in the middle of the same picture
            cv::Mat smaller, canvas = cv::Mat::zeros(out.size(), out.type());
            cv::resize(out, smaller, cv::Size(), v, v, cv::INTER_AREA);
            smaller.copyTo(canvas(cv::Rect((out.cols - smaller.cols) / 2, (out.rows - smaller.rows) / 2, smaller.cols, smaller.rows)));
            out = canvas;
        } else if (name == "crop") {
            const size_t colon = value.find(':');
            if (colon == std::string::npos) continue;
            const double aspect = std::atof(value.substr(0, colon).c_str()) / std::atof(value.substr(colon + 1).c_str());
            const int w = (std::min)(out.cols, static_cast<int>(std::lround(out.rows * aspect)));
            out = out(cv::Rect((out.cols - w) / 2, 0, w, out.rows)).clone();
        } else if (name == "tint") {
            double r = 1, g = 1, b = 1;
            if (std::sscanf(value.c_str(), "%lf,%lf,%lf", &r, &g, &b) != 3) continue;
            std::vector<cv::Mat> ch;
            cv::split(out, ch);
            ch[0].convertTo(ch[0], -1, b);
            ch[1].convertTo(ch[1], -1, g);
            ch[2].convertTo(ch[2], -1, r);
            cv::merge(ch, out);
        } else if (name == "gain") {
            out.convertTo(out, -1, v);
        } else if (name == "gamma" && v > 0) {
            cv::Mat lut(1, 256, CV_8U);
            for (int i = 0; i < 256; i++) lut.at<uchar>(i) = cv::saturate_cast<uchar>(255.0 * std::pow(i / 255.0, v));
            cv::LUT(out, lut, out);
        } else if (name == "blur" && v > 0) {
            cv::GaussianBlur(out, out, cv::Size(), v);
        } else if (name == "jpeg") {
            std::vector<uchar> buf;
            cv::imencode(".jpg", out, buf, {cv::IMWRITE_JPEG_QUALITY, static_cast<int>(v)});
            out = cv::imdecode(buf, cv::IMREAD_COLOR);
        } else if (name == "rotate") {
            const cv::Mat m = cv::getRotationMatrix2D(cv::Point2f(out.cols / 2.0f, out.rows / 2.0f), v, 1.0);
            const cv::Mat before = out.clone();
            cv::warpAffine(before, out, m, out.size(), cv::INTER_LINEAR, cv::BORDER_REPLICATE);
        } else if (name == "noise" && v > 0) {
            cv::Mat wide, grain(out.size(), CV_16SC3);
            cv::RNG rng(7);
            rng.fill(grain, cv::RNG::NORMAL, 0, v);
            out.convertTo(wide, CV_16SC3);
            wide += grain;
            wide.convertTo(out, CV_8UC3);
        }
    }
    return out;
}

int runRefineryShare(const std::string& picture, const std::string& service, const std::string& gameLog) {
    SCMiner::TextLineReader* lines = panelLines();
    if (!lines) return 1;
    const cv::Mat frame = cv::imread(picture, cv::IMREAD_COLOR);
    if (frame.empty()) {
        std::cout << "could not read " << picture << std::endl;
        return 1;
    }
    const std::vector<SCMiner::RefineryBar> bars = SCMiner::findRefineryBars(frame);
    const SCMiner::RefineryScreen screen = SCMiner::readRefineryScreen(frame, bars, *lines);
    std::string station = SCMiner::refineryStationNamed(screen.stationText, "");
    for (const char* system : {"Pyro", "Nyx", "Stanton"}) {
        if (station.empty()) station = SCMiner::refineryStationNamed(screen.stationText, system);
    }
    std::error_code ec;
    const auto written = std::filesystem::last_write_time(picture, ec);
    SCMiner::RefineryShare::Reading r;
    r.station = station;
    r.observed = std::chrono::duration_cast<std::chrono::seconds>(
                     SCMiner::FileTimes::systemTimeOf(written).time_since_epoch())
                     .count();
    r.capacity = screen.capacity;
    r.workload = screen.workload;
    for (const SCMiner::RefineryPanel& panel : screen.panels) {
        if (panel.kind != SCMiner::RefineryBar::Band::Setup || !panel.whole()) continue;
        r = SCMiner::RefineryShare::readingOf(panel, r.station, r.observed, r.capacity, r.workload);
        break;
    }
    if (station.empty() || (r.capacity < 0 && r.workload < 0 && r.items.empty())) {
        std::cout << "nothing to send: station '" << screen.stationText << "', capacity " << r.capacity
                  << ", workload " << r.workload << std::endl;
        return 1;
    }
    // the version off the log's header, read as BlueprintLibrary reads it
    int gameVersion = 0;
    if (!gameLog.empty()) {
        std::ifstream log(gameLog, std::ios::binary);
        for (std::string line; gameVersion == 0 && std::getline(log, line);) {
            gameVersion = SCMiner::GameLogLine::versionIn(line);
        }
    }
    const std::string body = SCMiner::RefineryShare::body(r, BEDROCK_VERSION, gameVersion, "LIVE");
    std::cout << body << std::endl;
    SCMiner::HttpAnswer answer;
    SCMiner::httpsPost(service + "/v1/refinery/observations", {"Content-Type: application/json"}, body, answer);
    std::cout << "-> " << answer.status << " " << answer.body << (answer.why.empty() ? "" : " (" + answer.why + ")")
              << std::endl;
    // ...and the stations as the service hands them back, read as the app reads them
    std::string stations, why;
    std::map<std::string, SCMiner::RefineryShare::StationState> states;
    if (!SCMiner::httpsGet(service + "/v1/refinery/stations", {}, stations, why) ||
        !SCMiner::RefineryShare::readStations(stations, states, why)) {
        std::cout << "stations: " << why << std::endl;
        return 1;
    }
    for (const auto& [name, s] : states) {
        std::cout << "  " << name << ": capacity " << s.capacity << " %, workload " << s.workload << " ("
                  << SCMiner::refineryWorkloadName(s.workload) << "), observed " << s.observed << ", "
                  << s.sources << " source(s)" << (s.confirmed ? ", confirmed" : "") << std::endl;
    }
    return answer.status >= 200 && answer.status < 300 ? 0 : 1;
}

int runRefinery(const std::vector<std::string>& files, const std::string& drawDir) {
    SCMiner::TextLineReader* lines = panelLines();
    if (!lines) return 1;
    const char* augment = DEV_ENV("SCMINER_REFINERY_AUGMENT");
    // every n-th picture only (SCMINER_BENCH_EVERY), for the long runs
    const char* everyEnv = DEV_ENV("SCMINER_BENCH_EVERY");
    const int every = everyEnv ? (std::max)(1, std::atoi(everyEnv)) : 1;
    int index = -1;
    if (!drawDir.empty()) {
        std::error_code ec;
        std::filesystem::create_directories(drawDir, ec);
    }
    int pictures = 0, withBars = 0, wholePanels = 0, panels = 0;
    double findMs = 0, readMs = 0;
    // the notice is looked for on every picture, panels or none
    for (const std::string& file : files) {
        if (++index % every != 0) continue;
        cv::Mat frame = cv::imread(file, cv::IMREAD_COLOR);
        if (frame.empty()) continue;
        if (augment) frame = augmented(frame, augment);
        pictures++;
        const auto t0 = std::chrono::steady_clock::now();
        const std::vector<SCMiner::RefineryBar> bars = SCMiner::findRefineryBars(frame, DEV_ENV("SCMINER_EVERY_BAR") != nullptr);
        const double f = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        findMs += f;
        std::cout << std::filesystem::path(file).filename().string() << ": " << bars.size() << " bars, find "
                  << (int)std::lround(f) << " ms";
        if (!bars.empty()) withBars++;
        const SCMiner::RefineryScreen screen = SCMiner::readRefineryScreen(frame, bars, *lines, true);
        if (bars.empty()) {
            std::cout << (screen.delivered ? "  WORK ORDER DELIVERED" : "") << std::endl;
            continue;
        }
        readMs += screen.ms;
        std::cout << ", read " << (int)std::lround(screen.ms) << " ms" << (screen.delivered ? "  WORK ORDER DELIVERED" : "")
                  << std::endl;
        std::cout << "  station '" << screen.stationText << "' capacity " << screen.capacity << " % workload "
                  << screen.workload << " (" << SCMiner::refineryWorkloadName(screen.workload) << ")" << std::endl;
        for (size_t i = 0; i < screen.panels.size(); i++) {
            const SCMiner::RefineryPanel& p = screen.panels[i];
            panels++;
            if (p.whole()) wholePanels++;
            const SCMiner::RefineryBar* bp = nullptr;
            for (const SCMiner::RefineryBar& b : bars) {
                if (b.bar == p.bar) bp = &b;
            }
            if (!bp) continue;
            const SCMiner::RefineryBar& b = *bp;
            const char* kind = p.kind == SCMiner::RefineryBar::Band::Setup        ? "SETUP"
                               : p.kind == SCMiner::RefineryBar::Band::Processing ? "PROCESSING"
                               : p.kind == SCMiner::RefineryBar::Band::Completed  ? "COMPLETED"
                                                                                  : "none";
            std::cout << "  " << kind << " bar "
                      << b.bar.x << "," << b.bar.y << " " << b.bar.width << "x" << b.bar.height << " band bgr "
                      << (int)b.bandColour[0] << "," << (int)b.bandColour[1] << "," << (int)b.bandColour[2]
                      << (b.theme == SCMiner::RefineryBar::Theme::Pyro ? " pyro" : "") << " | order " << p.order << " method '" << p.method << "' (" << p.methodText << ") manifest "
                      << p.manifest << " to refine " << p.toRefine << " cost " << p.cost << " seconds " << p.seconds
                      << " yield so far " << p.yieldSoFar << (p.whole() ? " WHOLE" : "") << (p.note.empty() ? "" : " | " + p.note)
                      << std::endl;
            for (const SCMiner::RefineryRow& r : p.rows) {
                std::cout << "    [" << (r.inert ? std::string("inert") : r.material.empty() ? "?" : r.material) << " <"
                          << r.text << "> q " << r.quality << " qty " << r.quantity << " yield " << r.yield << " todo "
                          << r.toDo << " done " << r.done << "]" << std::endl;
            }
        }
        if (!drawDir.empty()) {
            cv::Mat shown = frame.clone();
            for (const SCMiner::RefineryBar& b : bars) {
                cv::rectangle(shown, b.bar, b.band == SCMiner::RefineryBar::Band::Setup ? cv::Scalar(0, 0, 255) : cv::Scalar(0, 200, 255), 2);
            }
            cv::imwrite((std::filesystem::path(drawDir) / std::filesystem::path(file).filename()).string(), shown);
        }
    }
    std::cout << pictures << " pictures, " << withBars << " with bars, " << panels << " panels, " << wholePanels
              << " whole; find " << (pictures ? findMs / pictures : 0) << " ms, read "
              << (withBars ? readMs / withBars : 0) << " ms per picture" << std::endl;
    return 0;
}

void fabricatorInLight(cv::Mat& frame) {
    const char* gamma = DEV_ENV("SCMINER_FABRICATOR_GAMMA");
    const char* gain = DEV_ENV("SCMINER_FABRICATOR_GAIN");
    const double y = gamma ? std::atof(gamma) : 1.0, g = gain ? std::atof(gain) : 1.0;
    if (frame.empty() || (y == 1.0 && g == 1.0) || y <= 0 || g <= 0) return;
    cv::Mat levels(1, 256, CV_8U);
    for (int v = 0; v < 256; v++) {
        levels.at<uchar>(0, v) = cv::saturate_cast<uchar>(255.0 * std::pow(v / 255.0, y) * g);
    }
    cv::LUT(frame, levels, frame);
}

cv::Point fabricatorPicture(cv::Mat& frame, cv::Point pointer, double scale) {
    if (scale > 0.1 && scale < 4.0 && std::abs(scale - 1.0) > 1e-6) {
        cv::Mat sized;
        cv::resize(frame, sized, cv::Size(), scale, scale, scale < 1.0 ? cv::INTER_AREA : cv::INTER_CUBIC);
        cv::Mat screen((std::max)(frame.rows, sized.rows), (std::max)(frame.cols, sized.cols), CV_8UC3, cv::Scalar::all(0));
        sized.copyTo(screen(cv::Rect(0, 0, sized.cols, sized.rows)));
        frame = screen;
        pointer = cv::Point(static_cast<int>(std::lround(pointer.x * scale)),
                            static_cast<int>(std::lround(pointer.y * scale)));
    }
    fabricatorInLight(frame);
    return pointer;
}

int runFabricator(const std::string& file, int x, int y) {
    SCMiner::TextLineReader* lines = panelLines();
    if (!lines) return 1;
    cv::Mat frame = cv::imread(file, cv::IMREAD_COLOR);
    if (frame.empty()) {
        std::cerr << "no picture in " << file << std::endl;
        return 1;
    }
    double scale = 1.0;
    if (const char* f = DEV_ENV("SCMINER_FABRICATOR_SCALE")) scale = std::atof(f);
    const cv::Point pointer = fabricatorPicture(frame, cv::Point(x, y), scale);
    const SCMiner::KioskReading r = SCMiner::readFabricatorKiosk(frame, pointer, *lines);
    auto quoted = [](const std::vector<std::string>& texts) {
        std::string out;
        for (const std::string& t : texts) out += (out.empty() ? "'" : " | '") + t + "'";
        return out.empty() ? std::string("-") : out;
    };
    const char* owned = r.list.owned == SCMiner::KioskFilter::On    ? "on"
                        : r.list.owned == SCMiner::KioskFilter::Off ? "off"
                                                                    : "unknown";
    const char* certainty = r.tooltip.certainty == SCMiner::KioskCertainty::Sure     ? "sure"
                            : r.tooltip.certainty == SCMiner::KioskCertainty::Likely ? "likely"
                                                                                     : "none";
    std::cout << std::filesystem::path(file).filename().string() << " pointer " << pointer.x << "," << pointer.y
              << " scale " << scale << " (" << frame.cols << "x" << frame.rows << "): " << std::lround(r.ms) << " ms"
              << std::endl;
    if (r.list.found) {
        std::cout << "  list: bar " << r.list.bar.x << "," << r.list.bar.y << " " << r.list.bar.width << "x"
                  << r.list.bar.height << ", owned " << owned << " (fill " << r.list.ownedFill << ", '"
                  << r.list.filterText << "'), page " << r.list.page << "/" << r.list.pages << " ('" << r.list.pageText
                  << "'), light x" << r.list.gain << std::endl;
        if (!r.list.view.empty()) {
            const cv::Rect bar = SCMiner::kioskBarOnPicture(r.list);
            char turned[64];
            std::snprintf(turned, sizeof turned, "%.2f", r.list.tilt);
            std::cout << "  view: the kiosk turned straight by " << turned << " degrees, in the station's size and colours; "
                      << "its bar " << bar.x << "," << bar.y << " " << bar.width << "x" << bar.height << " on the picture"
                      << std::endl;
        }
    } else {
        std::cout << "  list: none" << std::endl;
    }
    if (r.tooltip.found) {
        std::cout << "  tooltip: box " << r.tooltip.box.x << "," << r.tooltip.box.y << " " << r.tooltip.box.width << "x"
                  << r.tooltip.box.height << ", lines " << quoted(r.tooltip.lines) << ", second " << quoted(r.tooltip.second)
                  << std::endl;
    } else {
        std::cout << "  tooltip: none" << std::endl;
    }
    const char* where = r.tooltipAt == SCMiner::KioskTooltipAt::Pointer      ? "at the pointer"
                        : r.tooltipAt == SCMiner::KioskTooltipAt::BesideList ? "beside the list"
                                                                             : "nowhere";
    std::cout << "  found: " << where << ", " << r.boxesBesideList << " box(es) beside the list like its tooltip"
              << std::endl;
    std::cout << "  blueprint: "
              << (r.tooltip.blueprint >= 0 ? r.tooltip.name + " [" + std::to_string(r.tooltip.blueprint) + "]"
                                           : std::string("-"))
              << " " << certainty << " (" << r.tooltip.why << ")" << std::endl;
    // ...and as the app takes it (FabricatorWatch): the bars looked for over
    // the whole picture, as once a second whatever is on screen; the look
    // near where the bar stood, the tooltip read only with Owned on; and
    // what it would mark
    using Clock = std::chrono::steady_clock;
    const auto t0 = Clock::now();
    const std::vector<cv::Rect> bars = SCMiner::findKioskBars(frame);
    const double barsMs = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
    const SCMiner::KioskReading app =
        SCMiner::FabricatorWatch::look(frame, pointer, *lines, r.list.found ? SCMiner::kioskBarOnPicture(r.list) : cv::Rect());
    const int mark = SCMiner::FabricatorWatch::toMark(app);
    std::cout << "  app: " << bars.size() << " bar(s) over the whole picture in " << std::lround(barsMs)
              << " ms; the look near the bar " << std::lround(app.ms) << " ms, list "
              << (app.list.found ? "found" : "none") << ", marks "
              << (mark >= 0 ? std::string(SCMiner::CRAFT_BLUEPRINTS[mark].name) : std::string("nothing")) << " ("
              << app.tooltip.why << ")" << std::endl;
    if (SCMiner::FabricatorWatch::readsTooltip(app.list)) {
        std::cout << "  console: [fabricator] " << SCMiner::fabricatorConsoleWords(app, mark, true) << std::endl;
    }
    // SCMINER_FABRICATOR_BARS=<w>,<w>...: the boxes anywhere in the picture
    // that look like the tooltip of a list with a bar that wide
    if (const char* widths = DEV_ENV("SCMINER_FABRICATOR_BARS")) {
        std::stringstream list(widths);
        for (std::string w; std::getline(list, w, ',');) {
            const int width = std::atoi(w.c_str());
            if (width <= 0) continue;
            const auto b0 = Clock::now();
            const std::vector<cv::Rect> boxes =
                SCMiner::kioskTooltipBoxes(frame, cv::Rect(0, 0, frame.cols, frame.rows), width);
            const double boxMs = std::chrono::duration<double, std::milli>(Clock::now() - b0).count();
            std::cout << "  boxes like a tooltip of a bar " << width << " wide: " << boxes.size();
            for (const cv::Rect& b : boxes) std::cout << " [" << b.x << "," << b.y << " " << b.width << "x" << b.height << "]";
            std::cout << " (" << std::lround(boxMs) << " ms)" << std::endl;
        }
    }
    return 0;
}

int runRefineryReplay(const std::string& dir, const std::string& station, long long start, double frameSeconds,
                      int every) {
    SCMiner::TextLineReader* lines = panelLines();
    if (!lines) return 1;
    const std::vector<std::string> files = picturesIn(dir);
    SCMiner::RefineryOrderBook book;
    // SCMINER_REFINERY_BOOK: a book to start from - orders placed before the
    // pictures, to be seen done and collected in them
    if (const char* from = DEV_ENV("SCMINER_REFINERY_BOOK")) {
        std::cout << "starting from " << from << ": " << (book.load(from) ? book.orders().size() : 0) << " orders"
                  << std::endl;
    }
    // ...and the notice looked for as the app does (Application::lookForRefinery)
    long long lastPanels = -1000;
    for (size_t i = 0; i < files.size(); i += (size_t)(std::max)(1, every)) {
        const cv::Mat frame = cv::imread(files[i], cv::IMREAD_COLOR);
        if (frame.empty()) continue;
        const long long taken = start + (long long)std::llround(i * frameSeconds);
        const std::vector<SCMiner::RefineryBar> bars = SCMiner::findRefineryBars(frame);
        const bool notice = book.anyDone(taken);
        const SCMiner::RefineryScreen read = bars.empty() && !(notice && taken - lastPanels < 30)
                                                 ? SCMiner::RefineryScreen()
                                                 : SCMiner::readRefineryScreen(frame, bars, *lines, notice);
        if (!read.panels.empty()) lastPanels = taken;
        const size_t had = book.orders().size();
        const bool changed = book.take(station, read, taken);
        std::cout << std::filesystem::path(files[i]).filename().string() << ": " << read.panels.size() << " panels"
                  << (read.delivered ? ", WORK ORDER DELIVERED" : "")
                  << (changed ? (book.orders().size() > had   ? "  -> new order"
                                 : book.orders().size() < had ? "  -> collected"
                                                              : "  -> updated")
                              : "")
                  << std::endl;
    }
    std::cout << "\nbook:" << std::endl;
    for (const SCMiner::RefineryOrder& o : book.sorted()) {
        std::cout << "  " << o.station << " #" << o.number << " placed " << o.placed << " due " << o.due << " (in "
                  << (o.due - start) << " s from the first frame) method '" << o.method << "' cost " << o.cost
                  << " seconds " << o.seconds << (o.completed > 0 ? " COMPLETED" : "") << (o.complete() ? " WHOLE" : "")
                  << " |";
        for (const SCMiner::RefineryOrder::Part& p : o.parts) {
            std::cout << " " << p.material << " " << p.quality << " " << p.quantity << " -> " << p.yield;
        }
        std::cout << std::endl;
    }
    // ...and SCMINER_REFINERY_SAVE: where to keep the book for the next set
    if (const char* to = DEV_ENV("SCMINER_REFINERY_SAVE")) book.save(to);
    return 0;
}

// --datarunner with SCMINER_DATARUNNER_PAGES=<folder>: the pictures taken as
// looks at one terminal, one after the other, the way watchTerminal takes
// them - a look's complete rows count as standing still. With
// SCMINER_DATARUNNER_UEX=<folder> (copies of UEX's terminals.json,
// commodities.json and methods.json) its rows are UEX's commodities first,
// as in the app. The rows whole on a look that no page so far has turn the
// list's newest page to the look where it shows all of that page's rows
// whole, else start a page of their own (takeLook); each page is written to
// the folder as UEX gets it.
static int runDatarunnerPages(const std::vector<std::string>& files, const std::filesystem::path& folder,
                                SCMiner::TextLineReader& lines) {
    namespace D = SCMiner::Datarunner;
    const bool anyRow = DEV_ENV("SCMINER_DATARUNNER_ANYROW") != nullptr;
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    std::unique_ptr<SCMiner::UexDirectory> directory;
    if (const char* uex = DEV_ENV("SCMINER_DATARUNNER_UEX")) {
        auto slurp = [&](const char* name) {
            std::ifstream in(std::filesystem::path(uex) / name, std::ios::binary);
            return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        };
        directory = std::make_unique<SCMiner::UexDirectory>();
        std::string why;
        if (!directory->read(slurp("terminals.json"), slurp("commodities.json"), slurp("methods.json"), why)) {
            std::cout << "UEX's lists not read: " << why << std::endl;
            directory.reset();
        }
    }
    std::vector<std::shared_ptr<D::Shot>> pictures;
    std::map<int, std::string> lookOf;   // each page's look
    int next = 1;
    long long taken = 1000;
    for (const std::string& file : files) {
        const std::string name = std::filesystem::path(file).filename().string();
        const cv::Mat frame = cv::imread(file, cv::IMREAD_COLOR);
        if (frame.empty()) {
            std::cout << name << ": not read" << std::endl;
            continue;
        }
        auto look = std::make_shared<D::Shot>(D::readPicture(frame, lines));
        look->automatic = true;
        look->look = frame;
        look->jpeg.clear();
        look->taken = ++taken;
        look->shop = "dev";
        if (anyRow) {
            // his kept pictures are JPEG copies: the compression takes the
            // level's thin bars, a card reads without its level - for a proof
            // of the layout every card with a name counts as read
            for (D::Row& row : look->rows) {
                if (row.read.empty()) continue;
                if (row.level < 1 || row.level > 7) row.level = 1;
                row.stock = (std::max)(row.stock, 0);
                row.price = (std::max)(row.price, 0);
                if (row.levelSure == SCMiner::Certainty::Missing) row.levelSure = SCMiner::Certainty::Check;
                if (row.stockSure == SCMiner::Certainty::Missing) row.stockSure = SCMiner::Certainty::Check;
                if (row.priceSure == SCMiner::Certainty::Missing) row.priceSure = SCMiner::Certainty::Check;
            }
        }
        if (directory) {
            D::Shot named = *look;
            D::match(named, *directory, nullptr);
            for (size_t i = 0; i < look->rows.size() && i < named.rows.size(); i++) {
                look->rows[i].commodity = named.rows[i].commodity;
            }
        }
        if (directory && anyRow) {
            // ...and a name read with its level's words run into it
            // ("DYNAFLEX OFSTOCK DU"), which the reader leaves without a
            // level and the app does not take: its first words, as many as
            // name a commodity - else the card would go in twice, once by
            // each name
            for (D::Row& row : look->rows) {
                if (row.commodity > 0) continue;
                std::vector<std::string> words;
                std::istringstream in(row.read);
                for (std::string word; in >> word;) words.push_back(word);
                for (size_t k = words.size(); k-- > 1;) {
                    D::Shot one = *look;
                    one.rows.assign(1, row);
                    std::string shorter = words[0];
                    for (size_t i = 1; i < k; i++) shorter += " " + words[i];
                    one.rows[0].read = shorter;
                    D::match(one, *directory, nullptr);
                    if (one.rows[0].commodity > 0) {
                        row.commodity = one.rows[0].commodity;
                        break;
                    }
                }
            }
        }
        // every card of the look: whole on it or cut
        std::cout << name << ": " << frame.cols << "x" << frame.rows << ", side " << look->side << ", "
                  << look->rows.size() << " rows read";
        for (const D::Row& row : look->rows) {
            std::cout << "\n    '" << row.read << "' #" << row.commodity << (row.closed ? " whole" : " CUT") << " at "
                      << row.whole.x << "," << row.whole.y << " " << row.whole.width << "x" << row.whole.height;
        }
        // ...with UEX's lists, as in the app: the rows UEX has a commodity for
        D::Shot fresh = D::newRowsOf(D::wholeRowsOf(directory ? D::namedRowsOf(*look) : *look), pictures, 0);
        std::cout << "\n  " << fresh.rows.size() << " new whole";
        if (!fresh.rows.empty()) {
            // the list's newest page, as terminalPicture has it
            std::shared_ptr<D::Shot> into;
            for (const auto& picture : pictures) {
                if (picture->side == fresh.side) into = picture;
            }
            if (D::takeLook(into.get(), fresh, *look)) {
                lookOf[into->id] = name;
                std::cout << " -> page " << into->id << " turns to this look";
            } else {
                fresh.id = next++;
                lookOf[fresh.id] = name;
                std::cout << " -> page " << fresh.id << (into ? ", a new one: this look does not show all of the last" : ", a new one");
                pictures.push_back(std::make_shared<D::Shot>(std::move(fresh)));
            }
        }
        std::cout << std::endl;
    }
    for (const auto& picture : pictures) {
        const cv::Mat laid = cv::imdecode(picture->jpeg, cv::IMREAD_COLOR);
        const std::filesystem::path to = folder / ("page_" + std::to_string(picture->id) + ".jpg");
        std::ofstream out(to, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(picture->jpeg.data()), (std::streamsize)picture->jpeg.size());
        std::printf("page %d: %s cut %d,%d %dx%d -> %dx%d, %d rows, %d bytes -> %s\n", picture->id,
                    lookOf[picture->id].c_str(), picture->cut.x, picture->cut.y, picture->cut.width,
                    picture->cut.height, laid.cols, laid.rows, (int)picture->rows.size(), (int)picture->jpeg.size(),
                    to.string().c_str());
        for (const D::Row& row : picture->rows) {
            const bool inside = (row.whole & picture->cut) == row.whole;
            std::printf("    '%s' #%d whole %d,%d %dx%d%s\n", row.read.c_str(), row.commodity, row.whole.x, row.whole.y,
                        row.whole.width, row.whole.height, inside ? "" : " NOT INSIDE THE CUT");
        }
    }
    return 0;
}

int runDatarunner(const std::vector<std::string>& files) {
    SCMiner::TextLineReader* lines = panelLines();
    if (!lines) return 1;
    if (const char* pages = DEV_ENV("SCMINER_DATARUNNER_PAGES")) return runDatarunnerPages(files, pages, *lines);
    auto mark = [](SCMiner::Certainty c) {
        return c == SCMiner::Certainty::Sure ? "S" : c == SCMiner::Certainty::Check ? "C" : "M";
    };
    int pictures = 0, withCards = 0, cards = 0, whole = 0, sure = 0;
    double ms = 0;
    for (const std::string& file : files) {
        const cv::Mat frame = cv::imread(file, cv::IMREAD_COLOR);
        if (frame.empty()) continue;
        pictures++;
        const SCMiner::CommodityScreen screen = SCMiner::readCommodityScreen(frame, *lines);
        ms += screen.ms;
        std::cout << std::filesystem::path(file).filename().string() << ": " << frame.cols << "x" << frame.rows << ", "
                  << screen.cards.size() << " cards, " << screen.lines << " lines, " << (int)std::lround(screen.ms)
                  << " ms, side " << screen.side << std::endl;
        if (!screen.cards.empty()) withCards++;
        for (const SCMiner::CommodityCard& c : screen.cards) {
            cards++;
            const bool all = !c.name.empty() && c.level > 0 && c.stock >= 0 && c.price >= 0 && (!c.perUnit || c.oneScuBox());
            if (all) whole++;
            const bool green = c.levelSure() == SCMiner::Certainty::Sure && c.stockSure() == SCMiner::Certainty::Sure &&
                               c.priceSure() == SCMiner::Certainty::Sure;
            if (green) sure++;
            std::cout << "    '" << c.name << "' level " << c.level << " " << mark(c.levelSure()) << ", stock " << c.stock
                      << " SCU " << mark(c.stockSure()) << ", " << c.price << (c.perUnit ? " a unit " : " a SCU ")
                      << mark(c.priceSure()) << "  at " << c.card.x << "," << c.card.y << " " << c.card.width << "x"
                      << c.card.height << "  whole " << c.whole.x << "," << c.whole.y << " " << c.whole.width << "x"
                      << c.whole.height << (c.boxed ? " boxed" : "") << (c.closed ? " closed" : " cut")
                      << "  level slips " << c.levelSlips << "/" << c.levelMargin;
            if (c.perUnit) {
                std::cout << "  total " << c.totalScu << " SCU (read " << c.totalReads << "x)"
                          << (c.oneScuBox() ? " - one 1 SCU box, the price a SCU's" : "");
            }
            std::cout << std::endl;
        }
    }
    std::cout << pictures << " pictures, " << withCards << " with cards: " << cards << " cards, " << whole
              << " read whole, " << sure << " with level, stock and price sure; "
              << (pictures ? (int)std::lround(ms / pictures) : 0) << " ms a picture" << std::endl;
    return 0;
}


// ---- plugins ----------------------------------------------------------------

namespace {

void printPieces(const std::vector<SCMiner::Plugins::UiItem>& items) {
    using SCMiner::Plugins::UiItem;
    static const char* const TONES[] = {"", " (good)", " (warn)", " (bad)", " (dim)"};
    int depth = 0;
    for (const UiItem& it : items) {
        const std::string pad(depth * 4, ' ');
        const char* tone = TONES[static_cast<int>(it.tone)];
        switch (it.kind) {
            case UiItem::Kind::Heading:
                std::cout << pad << "== " << it.text << (it.mark.empty() ? "" : "  |  mark: " + it.mark) << "\n";
                break;
            case UiItem::Kind::Text: std::cout << pad << it.text << tone << "\n"; break;
            case UiItem::Kind::Tabs:
            case UiItem::Kind::Chips: {
                std::cout << pad << (it.kind == UiItem::Kind::Tabs ? "TABS" : "CHIPS") << " " << it.id << ":";
                for (size_t k = 0; k < it.options.size(); k++) {
                    std::cout << ((int)k + 1 == it.picked ? " [" : " ") << it.options[k]
                              << ((int)k + 1 == it.picked ? "]" : "");
                }
                std::cout << "\n";
                break;
            }
            case UiItem::Kind::Search: std::cout << pad << "SEARCH " << it.id << ": '" << it.text << "' (" << it.value << ")\n"; break;
            case UiItem::Kind::Card:
                std::cout << pad << (it.open ? "v " : "> ") << it.text << "  |  " << it.value
                          << (it.note.empty() ? "" : "  |  note: " + it.note) << (it.mark.empty() ? "" : "  |  mark: " + it.mark)
                          << (it.chip.empty() ? "" : "  |  " + it.chip)
                          << tone << (it.faint ? " (faint)" : "") << "\n";
                break;
            case UiItem::Kind::CardEnd: break;
            case UiItem::Kind::Row:
                std::cout << pad << "  " << it.text << " .... " << it.value << tone
                          << (it.id.empty() ? "" : "  [" + it.id + (it.open ? ", open]" : "]")) << "\n";
                break;
            case UiItem::Kind::Counter: std::cout << pad << "  " << it.text << "  [- " << it.value << " +]" << tone << "\n"; break;
            case UiItem::Kind::Number: std::cout << pad << "  " << it.text << "  [" << it.value << " " << it.note << "]\n"; break;
            case UiItem::Kind::Buttons:
                std::cout << pad << "  ";
                for (size_t k = 0; k < it.options.size(); k++) std::cout << "<" << it.options[k] << "> ";
                std::cout << "\n";
                break;
            case UiItem::Kind::Progress: std::cout << pad << "  [" << (int)(it.fraction * 100) << " %] " << it.text << "\n"; break;
            case UiItem::Kind::Gap: break;
        }
        if (it.kind == UiItem::Kind::Card && it.open) depth = 1;
        if (it.kind == UiItem::Kind::CardEnd) depth = 0;
    }
}

}  // namespace

int runPluginCheck(const std::string& folder, const std::string& gameFolder, const std::string& stateFolder) {
    namespace P = SCMiner::Plugins;
    std::error_code ec;
    const std::filesystem::path root = std::filesystem::path(folder).parent_path();
    std::filesystem::path state = stateFolder.empty() ? std::filesystem::temp_directory_path() / "bedrock_plugin_check"
                                                      : std::filesystem::path(stateFolder);
    if (stateFolder.empty()) std::filesystem::remove_all(state, ec);
    P::Host host(root.empty() ? std::filesystem::path(".") : root, state, BEDROCK_VERSION, P::trustedKeys(), true);
    // a plugin with game-files access backs up into the state folder unless
    // a folder is named: never into the player's own
    if (!DEV_ENV("BEDROCK_BLACKBOX_ROOT")) host.setBackupRoot(state / "blackbox-backups");
    // (the game's folder first, as Bedrock has it when a plugin starts)
    host.setGameFolder(gameFolder);
    // BEDROCK_PLUGIN_CHECK_UEX: a folder with UEX's answers as Bedrock keeps
    // them (prices.json, terminals.json, vehicles.json, commodities.json) -
    // bedrock.uex then gives those, as of the prices' file time
    if (const char* uex = DEV_ENV("BEDROCK_PLUGIN_CHECK_UEX"); uex && *uex) {
        const std::filesystem::path dir(uex);
        const auto whole = [](const std::filesystem::path& p) {
            std::ifstream in(p, std::ios::binary);
            return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        };
        const long long at = SCMiner::FileTimes::writtenAt(dir / "prices.json");
        auto prices = std::make_shared<SCMiner::UexPrices>();
        auto vehicles = std::make_shared<std::vector<SCMiner::UexVehicle>>();
        std::string why;
        if (!prices->read(whole(dir / "prices.json"), whole(dir / "terminals.json"), at, why,
                          whole(dir / "commodities.json"))) {
            std::cout << "UEX prices not read: " << why << std::endl;
            return 1;
        }
        if (!SCMiner::readUexVehicles(whole(dir / "vehicles.json"), *vehicles, why)) vehicles.reset();
        host.setUex(prices, at, vehicles);
        const auto illegal = std::count_if(prices->rows().begin(), prices->rows().end(),
                                           [](const SCMiner::UexCommodityLine& r) { return r.illegal; });
        std::cout << "UEX: " << prices->rows().size() << " price lines (" << illegal << " illegal), "
                  << (vehicles ? vehicles->size() : 0) << " vehicles" << std::endl;
    }
    host.load();
    const std::string id = std::filesystem::path(folder).filename().string();
    P::Plugin* plugin = host.plugin(id);
    if (!plugin) {
        std::cout << "No plugin in " << folder << std::endl;
        return 1;
    }
    std::cout << id << " " << plugin->info().version << (plugin->info().trusted ? ", signed" : ", not signed")
              << (plugin->running() ? ", running" : ", stopped: " + plugin->error()) << std::endl;
    if (!plugin->running()) return 1;
    // the older logs, all of them, then the live one
    const auto t0 = std::chrono::steady_clock::now();
    int done = 0, all = 0;
    host.readingHistory(id, &done, &all);
    const int logs = all;
    while (host.readingHistory(id, &done, &all)) host.tick(1000);
    const double historyMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    {
        std::ifstream in(std::filesystem::path(gameFolder) / "Game.log", std::ios::binary);
        std::string line;
        int lines = 0;
        while (std::getline(in, line)) {
            host.liveLine(line);
            lines++;
        }
        std::cout << logs << " older logs read in " << (int)historyMs << " ms, " << lines << " lines of Game.log"
                  << std::endl;
    }
    if (!plugin->running()) {
        std::cout << "Stopped: " << plugin->error() << std::endl;
        return 1;
    }
    // ...and what it does by itself, once (bedrock.every)
    if (host.runTimers(true)) std::cout << "its timers ran once" << std::endl;
    if (!plugin->running()) {
        std::cout << "Stopped: " << plugin->error() << std::endl;
        return 1;
    }
    std::string noteId, note;
    while (host.takeNote(noteId, note)) std::cout << "NOTE " << note << std::endl;
    // BEDROCK_PLUGIN_CHECK_STEPS: what a player does, step by step, the
    // window printed after each - open=<card>;close=<card>;click=<button or
    // card>;pick=<tabs or chips>:<n>;type=<search>:<text>;sleep=<ms>;tick
    if (const char* steps = DEV_ENV("BEDROCK_PLUGIN_CHECK_STEPS"); steps && *steps) {
        P::UiState view;
        int k = 0;
        auto show = [&](const std::string& what) {
            const auto t1 = std::chrono::steady_clock::now();
            const std::vector<P::UiItem> items = host.draw(id, view);
            const double drawMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
            std::cout << "\n---- step " << k << ": " << what << ", " << items.size() << " pieces, drawn in "
                      << (int)drawMs << " ms ----\n";
            std::cout << "TITLE " << plugin->title() << "  |  " << plugin->subtitle() << "\n";
            printPieces(items);
            std::string nid, n;
            while (host.takeNote(nid, n)) std::cout << "NOTE " << n << std::endl;
        };
        show("as it opens");
        const std::string list = steps;
        size_t from = 0;
        while (from < list.size()) {
            size_t semi = list.find(';', from);
            if (semi == std::string::npos) semi = list.size();
            const std::string step = list.substr(from, semi - from);
            from = semi + 1;
            if (step.empty()) continue;
            k++;
            const size_t eq = step.find('=');
            const std::string verb = step.substr(0, eq), arg = eq == std::string::npos ? "" : step.substr(eq + 1);
            const size_t colon = arg.find(':');
            const std::string key = arg.substr(0, colon), value = colon == std::string::npos ? "" : arg.substr(colon + 1);
            if (verb == "open") view.open.insert(arg);
            else if (verb == "close") view.open.erase(arg);
            else if (verb == "click") view.clicked = arg;
            else if (verb == "pick") {
                // (the figure after the last colon: a chips' id may hold one, "module:RSI Galaxy")
                const size_t last = arg.rfind(':');
                view.picks[arg.substr(0, last)] = std::atoi(arg.substr(last + 1).c_str());
            }
            else if (verb == "type") view.typed[key] = value;
            else if (verb == "sleep") std::this_thread::sleep_for(std::chrono::milliseconds(std::atoi(arg.c_str())));
            else if (verb == "tick") host.runTimers(true);
            else {
                std::cout << "No such step: " << step << std::endl;
                return 1;
            }
            show(step);
            if (!plugin->running()) {
                std::cout << "Stopped: " << plugin->error() << std::endl;
                return 1;
            }
        }
        std::cout << "\nState kept in " << state.string() << std::endl;
        return 0;
    }
    // every tab, every card open: the cards a draw shows are opened and it
    // draws again, until nothing new opens
    P::UiState ui;
    std::vector<P::UiItem> first = host.draw(id, ui);
    std::vector<std::string> tabs;
    for (const auto& it : first) {
        if (it.kind == P::UiItem::Kind::Tabs) {
            for (size_t k = 0; k < it.options.size(); k++) tabs.push_back(it.id + "\t" + std::to_string(k + 1));
        }
    }
    if (tabs.empty()) tabs.push_back("");
    for (const std::string& tab : tabs) {
        P::UiState view;
        if (!tab.empty()) view.picks[tab.substr(0, tab.find('\t'))] = std::atoi(tab.substr(tab.find('\t') + 1).c_str());
        std::vector<P::UiItem> items;
        for (int round = 0; round < 3; round++) {
            items = host.draw(id, view);
            size_t before = view.open.size();
            for (const auto& it : items) {
                if (it.kind == P::UiItem::Kind::Card) view.open.insert(it.id);
            }
            if (view.open.size() == before) break;
        }
        const auto t1 = std::chrono::steady_clock::now();
        items = host.draw(id, view);
        const double drawMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
        std::cout << "\n---- " << (tab.empty() ? std::string("the window") : "tab " + tab.substr(tab.find('\t') + 1))
                  << ", " << items.size() << " pieces, drawn in " << (int)(drawMs * 1000) / 1000.0 << " ms ----\n";
        std::cout << "TITLE " << plugin->title() << "  |  " << plugin->subtitle() << "\n";
        printPieces(items);
    }
    std::cout << "\nState kept in " << state.string() << std::endl;
    return plugin->running() ? 0 : 1;
}

int runPluginManifest(const std::string& folder, const std::string& out) {
    namespace P = SCMiner::Plugins;
    const std::string manifest = P::manifestOf(folder);
    if (manifest.empty()) {
        std::cout << "No manifest: " << folder << " cannot be read" << std::endl;
        return 1;
    }
    const std::string text = P::signedText(manifest);
    std::ofstream file(out, std::ios::binary | std::ios::trunc);
    file.write(text.data(), (std::streamsize)text.size());
    if (!file.good()) {
        std::cout << "Could not write " << out << std::endl;
        return 1;
    }
    std::cout << out << ": " << text.size() << " bytes" << std::endl;
    return 0;
}

int runPackPlugin(const std::string& folder, const std::string& out, const std::string& signatureFile) {
    namespace P = SCMiner::Plugins;
    std::string why, package;
    if (signatureFile.empty()) {
        package = P::pack(folder, P::testSeed(), why);
    } else {
        std::ifstream in(signatureFile, std::ios::binary);
        const std::string signature((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        if (signature.empty()) {
            std::cout << "No signature in " << signatureFile << std::endl;
            return 1;
        }
        package = P::pack(folder, signature, why);
    }
    if (package.empty()) {
        std::cout << "Not packed: " << why << std::endl;
        return 1;
    }
    std::ofstream file(out, std::ios::binary | std::ios::trunc);
    file.write(package.data(), (std::streamsize)package.size());
    if (!file.good()) {
        std::cout << "Could not write " << out << std::endl;
        return 1;
    }
    // unpacked again as a release build would, then as a developer build
    const std::filesystem::path tryRoot = std::filesystem::temp_directory_path() / "bedrock_pack_check";
    std::error_code ec;
    std::filesystem::remove_all(tryRoot, ec);
    std::string id;
    const bool ravaxx = P::unpack(package, tryRoot, P::RAVAXX_PLUGIN_KEYS, false, id, why);
    std::filesystem::remove_all(tryRoot, ec);
    const bool test = !ravaxx && P::unpack(package, tryRoot, {P::publicKeyOf(P::testSeed())}, false, id, why);
    std::filesystem::remove_all(tryRoot, ec);
    std::cout << out << ": " << package.size() << " bytes, "
              << (ravaxx ? "signed by Ravaxx" : test ? "signed with THE TEST KEY" : "DOES NOT CHECK OUT - " + why)
              << std::endl;
    return ravaxx || (test && signatureFile.empty()) ? 0 : 1;
}
