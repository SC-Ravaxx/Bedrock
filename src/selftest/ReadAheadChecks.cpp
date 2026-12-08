// The self-test of the 5.0 reader's work side by side (speed round 1 of 8
// December 2026): the line reader's reading ahead (TextLineReader::expectRows) -
// the rows a 5.0 look cut read side by side on copies of the model read what
// the reader reads of them alone, a picture read before is taken from what was
// kept only where every byte is the same, and a reader no look handed rows to
// reads as before - and the label column's sizes matched side by side
// (findColumn) finding the column the matches one after the other find.
#include "SelfTestSupport.h"

#include "PanelFive.h"
#include "ScanPanel.h"
#include "TextLineReader.h"
#include "../panel/PanelFiveDetail.h"

#include <opencv2/core.hpp>
#include <opencv2/core/utility.hpp>

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace selftest_detail {

void checkReadAhead(bool& allPassed) {
    [&] {
        using Model = SCMiner::TextLineReader::Model;
        const cv::Mat golemAppCut = testPicture("scanpanel/panel5_golem_app.png", L"SELFTEST_FIVE_GOLEM_APP");
        SCMiner::TextLineReader ahead, alone;
        const bool ready = ahead.loadEmbedded(Model::Five) && alone.loadEmbedded(Model::Five);
        const PanelSwitches keep;
        SCMiner::ScanPanel p;
        SCMiner::FiveLook l;
        const bool seen = ready && !golemAppCut.empty() &&
                          SCMiner::readPanelFive(onBlackScreen(golemAppCut, 3133, 462), p, &ahead, &l) && l.seen;
        auto same = [](const SCMiner::TextLineReader::Line& a, const SCMiner::TextLineReader::Line& b) {
            return a.text == b.text && a.mean == b.mean && a.least == b.least;
        };
        auto shown = [](const SCMiner::TextLineReader::Line& a) {
            return "'" + a.text + "' " + std::to_string(a.mean);
        };
        // The look's rows by label: the first read reads the four side by
        // side, the other three are taken from what was kept - each the same
        // text and the same certainties to the last bit as a reader alone
        const std::vector<cv::Mat> rows = {l.mass.labelRow, l.res.labelRow, l.inst.labelRow, l.volume.labelRow};
        bool alike = seen;
        int n = 0;
        std::string got;
        for (const cv::Mat& row : rows) {
            if (row.empty()) continue;
            n++;
            const SCMiner::TextLineReader::Line a = ahead.read(row), b = alone.read(row);
            alike = alike && same(a, b);
            got += " " + shown(a) + " / " + shown(b);
        }
        const SCMiner::TextLineReader::AheadCounts first = ahead.aheadCounts();
        allPassed &= check(seen && n == 4 && alike && first.sideBySide == 4 && first.kept == 3 && first.alone == 0 &&
                               alone.aheadCounts().sideBySide == 0 && alone.aheadCounts().kept == 0,
                           "5.0 look's rows by label read side by side on copies of the model read as the reader "
                           "alone reads them, three taken from what was kept (got side by side " +
                               std::to_string(first.sideBySide) + ", kept " + std::to_string(first.kept) +
                               ", alone " + std::to_string(first.alone) + ";" + got + ")");
        // The very same picture again: taken from what was kept. One pixel
        // changed in one channel by one: read, never taken - and read as a
        // reader alone reads it
        const SCMiner::TextLineReader::Line again = seen ? ahead.read(l.mass.labelRow.clone())
                                                         : SCMiner::TextLineReader::Line();
        cv::Mat changed = seen ? l.mass.labelRow.clone() : cv::Mat();
        if (!changed.empty()) {
            cv::Vec3b& px = changed.at<cv::Vec3b>(changed.rows / 2, changed.cols / 2);
            px[1] = (unsigned char)(px[1] < 255 ? px[1] + 1 : 254);
        }
        const SCMiner::TextLineReader::AheadCounts before = ahead.aheadCounts();
        const SCMiner::TextLineReader::Line c = changed.empty() ? SCMiner::TextLineReader::Line() : ahead.read(changed);
        const SCMiner::TextLineReader::Line d = changed.empty() ? SCMiner::TextLineReader::Line() : alone.read(changed);
        const SCMiner::TextLineReader::AheadCounts after = ahead.aheadCounts();
        allPassed &= check(seen && same(again, alone.read(l.mass.labelRow)) && before.kept == first.kept + 1 &&
                               after.kept == before.kept && after.alone == before.alone + 1 && same(c, d),
                           "a picture read before is taken from what was kept only where every byte is the same: one "
                           "pixel off by one is read anew (got kept " + std::to_string(before.kept) + " -> " +
                               std::to_string(after.kept) + ", alone " + std::to_string(before.alone) + " -> " +
                               std::to_string(after.alone) + ", " + shown(c) + " / " + shown(d) + ")");
        // The figures' own rows and the tighter cuts, each group on its
        // first read: every row as read alone
        bool ownAlike = seen;
        int own = 0;
        std::vector<cv::Mat> more = {l.mass.row, l.res.row, l.inst.row, l.volume.row};
        for (const SCMiner::FiveLook::Tight& t : l.tight) more.push_back(t.row);
        for (const cv::Mat& row : more) {
            if (row.empty()) continue;
            own++;
            ownAlike = ownAlike && same(ahead.read(row), alone.read(row));
        }
        const SCMiner::TextLineReader::AheadCounts last = ahead.aheadCounts();
        allPassed &= check(seen && own >= 5 && ownAlike && last.sideBySide > after.sideBySide,
                           "5.0 look's own rows and tighter cuts read side by side as the reader alone reads them (got " +
                               std::to_string(own) + " rows, side by side " + std::to_string(last.sideBySide) + ")");
    }();
    // The label column over the whole band, its nine sizes and then its five
    // fine ones matched side by side (findColumn), against the same search
    // with every OpenCV loop on one thread - run inside another loop, where
    // OpenCV runs the loops it meets one after the other: the same column, to
    // the last bit of its score
    [&] {
        namespace five = SCMiner::five_detail;
        const cv::Mat golemCut = testPicture("scanpanel/panel5_golem.png", L"SELFTEST_FIVE_GOLEM");
        five::Column side, alone;
        if (!golemCut.empty()) {
            const cv::Mat screen = onBlackScreen(golemCut, 3086, 413);
            const double s = screen.rows / 1440.0;
            const cv::Rect band = five::bandOf(screen.size());
            cv::Mat ink = cv::Mat::zeros(screen.size(), CV_32F);
            five::inkOf(screen(band), s).copyTo(ink(band));
            std::vector<double> scales;
            for (double f = 0.78; f <= 1.27; f += 0.06) scales.push_back(s * f);
            side = five::findColumn(ink, band, scales);
            cv::parallel_for_(cv::Range(0, 1), [&](const cv::Range&) { alone = five::findColumn(ink, band, scales); });
        }
        char got[160];
        std::snprintf(got, sizeof(got), "%.17g at %d,%d x%.17g / %.17g at %d,%d x%.17g", side.score, side.labels.x,
                      side.labels.y, side.scale, alone.score, alone.labels.x, alone.labels.y, alone.scale);
        allPassed &= check(!golemCut.empty() && side.score >= 0.5 && std::abs(side.labels.x - 3165) <= 6 &&
                               std::abs(side.labels.y - 526) <= 6 && side.score == alone.score &&
                               side.labels == alone.labels && side.scale == alone.scale,
                           std::string("5.0 label column over the whole band with its sizes matched side by side: the "
                                       "column the matches one after the other find (got ") + got + ")");
    }();
}

}  // namespace selftest_detail
