// One 5.0 look's list for the rule of the tally's stretch (FiveListRule.h): its rows read by line, its stretch's
// looks summed - what the bench's log line carries (<csv>.lists.jsonl), and all the rule sees.

#include "RockContents.h"

#include "PanelFive.h"
#include "TextLineReader.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

namespace SCMiner {

namespace {

// The most a lead is written as: a sum with no other list that adds up leads without end
constexpr double LEAD_MOST = 999.0;

double msSince(std::chrono::steady_clock::time_point then) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - then).count();
}

FiveListRowRead readRow(const cv::Mat& cut, TextLineReader& lines) {
    const auto started = std::chrono::steady_clock::now();
    const TextLineReader::Line read = lines.read(cut);
    return {read.text, (float)read.mean, (float)read.least, (float)msSince(started)};
}

// A row's cut by label three units tighter above and below - another cut and, as the reader brings every row to
// one height, another scale (as FiveLook::tight); empty where that leaves no row
cv::Mat tighter(const cv::Mat& row, double scale) {
    const int off = (int)std::lround(3.0 * scale);
    if (off <= 0 || row.rows - 2 * off < 6) return cv::Mat();
    return row.rowRange(off, row.rows - off);
}

FiveListSummed summedOf(const FiveListChoice& choice) {
    FiveListSummed out;
    out.looks = choice.looks;
    if (!choice.any) return out;
    for (size_t k = 0; k < choice.shares.size(); k++) {
        out.list.push_back({choice.ores[k], choice.shares[k], choice.qualities[k]});
    }
    out.lead = (std::max)(-LEAD_MOST, (std::min)(LEAD_MOST, choice.lead));
    return out;
}

// A look into its rock's sum - anew with another stretch or another mass leading - and what the sum then gives
FiveListSummed summedWith(const FiveListLook& look, int stretch, int mass, FiveListStretchSum& sum) {
    if (sum.stretch != stretch || sum.mass != mass) sum = FiveListStretchSum{stretch, mass, FiveListSum()};
    sum.sum.add(look);
    return summedOf(sum.sum.choose());
}

}  // namespace

FiveListSummed sumFiveListLook(const std::vector<FiveFigure>& list, const std::vector<FiveListWords>& words,
                               TextLineReader& lines, int stretch, int mass, FiveListStretchSum& sum) {
    return summedWith(fiveListLookOf(list, words, lines), stretch, mass, sum);
}

void readFiveListLook(const std::vector<FiveFigure>& list, const std::vector<FiveListWords>& words, double scale,
                      TextLineReader& lines, FiveListStretchSum* sum, bool forLog, FiveListReads& out) {
    const auto started = std::chrono::steady_clock::now();
    for (const FiveFigure& row : list) {
        FiveListRowRead read{row.labelText, row.labelMean, row.labelLeast};
        if (row.labelMean < 0) {
            if (row.labelRow.empty() || !lines.ready()) break;
            read = readRow(row.labelRow, lines);
        }
        out.rows.push_back(read);
        if (!forLog && !fiveListWalkOpen(out.rows)) break;
    }
    // ...and a reading's lines on their tighter cut: two cuts alike prove it (FiveListRule)
    const size_t twice = forLog ? out.rows.size() : fiveListReading(out.rows).size();
    for (size_t r = 0; r < twice; r++) {
        const cv::Mat cut = tighter(list[r].labelRow, scale);
        out.tight.push_back(cut.empty() || !lines.ready() ? FiveListRowRead() : readRow(cut, lines));
    }
    out.rowsMs = msSince(started);
    if (!sum && !forLog) return;
    const auto summing = std::chrono::steady_clock::now();
    const FiveListLook look = fiveListLookOf(list, words, lines);
    if (forLog) {
        FiveListSum one;
        one.add(look);
        out.alone = summedOf(one.choose());
    }
    if (sum) out.summed = summedWith(look, out.stretch, out.mass, *sum);
    out.sumMs = msSince(summing);
}

std::string fiveListJson(const FiveListReads& reads) {
    auto text = [](const std::string& t) {
        std::string q = "\"";
        for (char c : t) {
            if (c == '"' || c == '\\') q += '\\';
            q += c;
        }
        return q + "\"";
    };
    // what a read took, where the row was read here
    auto took = [](const char* name, float ms) {
        char part[48];
        if (ms < 0) return std::string();
        std::snprintf(part, sizeof(part), ",\"%s\":%.1f", name, ms);
        return std::string(part);
    };
    char nums[96];
    std::snprintf(nums, sizeof(nums), "{\"st\":%d,\"cn\":%d,\"m\":%d", reads.stretch, reads.counted ? 1 : 0, reads.mass);
    std::string out = nums;
    // the bench's clock: when the look was taken, and whether an earlier look's rows were out then
    if (reads.at >= 0) {
        std::snprintf(nums, sizeof(nums), ",\"at\":%.3f", reads.at);
        out += nums;
    }
    if (reads.behind) out += ",\"bh\":1";
    out += ",\"rows\":[";
    for (size_t i = 0; i < reads.rows.size(); i++) {
        const FiveListRowRead& row = reads.rows[i];
        std::snprintf(nums, sizeof(nums), ",\"m\":%.4f,\"l\":%.4f", row.mean, row.least);
        out += std::string(i ? "," : "") + "{\"t\":" + text(row.text) + nums + took("ms", row.ms);
        if (i < reads.tight.size() && reads.tight[i].mean >= 0) {
            const FiveListRowRead& tight = reads.tight[i];
            std::snprintf(nums, sizeof(nums), ",\"tm\":%.4f,\"tl\":%.4f", tight.mean, tight.least);
            out += ",\"tt\":" + text(tight.text) + nums + took("tms", tight.ms);
        }
        out += "}";
    }
    out += "]";
    auto summed = [&](const char* name, const FiveListSummed& s) {
        if (s.looks <= 0) return;
        std::snprintf(nums, sizeof(nums), ",\"lead\":%.3f,\"n\":%d}", s.lead, s.looks);
        out += std::string(",\"") + name + "\":{\"k\":" + text(fiveListKey(s.list)) + nums;
    };
    summed("sum", reads.summed);
    summed("one", reads.alone);
    std::snprintf(nums, sizeof(nums), ",\"rms\":%.1f,\"sms\":%.1f}", reads.rowsMs, reads.sumMs);
    return out + nums;
}

}  // namespace SCMiner
