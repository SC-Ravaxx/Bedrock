// The self-test of the 5.0 reader's work side by side (speed round 1 of 8
// December 2026): the line reader's reading ahead (TextLineReader::expectRows) -
// the rows a 5.0 look cut read side by side on copies of the model read what
// the reader reads of them alone, a picture read before is taken from what was
// kept only where every byte is the same, and a reader no look handed rows to
// reads as before - and the label column's sizes matched side by side
// (findColumn) finding the column the matches one after the other find.
#include "SelfTestSupport.h"

#include "FiveListSum.h"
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
        // A list read side by side (FIVE_LIST_NETS, the rows' job and the sum's): every picture on its net gives
        // the probabilities one net gives it one after another, to the last bit, and the line read alone
        std::vector<cv::Mat> listRows;
        for (const SCMiner::FiveFigure& row : l.list) {
            if (!row.labelRow.empty()) listRows.push_back(row.labelRow);
        }
        for (const cv::Mat& row : rows) {
            if (!row.empty()) listRows.push_back(row);
        }
        for (const cv::Mat& row : more) {
            if (!row.empty()) listRows.push_back(row);
        }
        const std::vector<cv::Mat> one = alone.probabilities(listRows, 1);
        const std::vector<cv::Mat> nets = alone.probabilities(listRows, SCMiner::FIVE_LIST_NETS);
        const std::vector<SCMiner::TextLineReader::Line> lines = alone.readSideBySide(listRows, SCMiner::FIVE_LIST_NETS);
        bool sideAlike = seen && listRows.size() > SCMiner::FIVE_LIST_NETS && one.size() == listRows.size() &&
                         nets.size() == listRows.size() && lines.size() == listRows.size();
        for (size_t k = 0; sideAlike && k < listRows.size(); k++) {
            sideAlike = !one[k].empty() && one[k].size() == nets[k].size() &&
                        cv::norm(one[k], nets[k], cv::NORM_INF) == 0.0 && same(lines[k], alone.read(listRows[k]));
        }
        allPassed &= check(sideAlike, "5.0 list: " + std::to_string(listRows.size()) + " rows read side by side on " +
                                          std::to_string(SCMiner::FIVE_LIST_NETS) +
                                          " nets give each the probabilities and the line one net gives them alone");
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
    // The learned finder's label words beside a column (labelWordsAt): its
    // three strips read side by side, each as a reader alone reads it - the
    // Golem's MASS, RESISTANCE and INSTABILITY
    [&] {
        namespace five = SCMiner::five_detail;
        using Model = SCMiner::TextLineReader::Model;
        const cv::Mat golemCut = testPicture("scanpanel/panel5_golem.png", L"SELFTEST_FIVE_GOLEM");
        SCMiner::TextLineReader ahead, plain;
        const bool ready = ahead.loadEmbedded(Model::Five) && plain.loadEmbedded(Model::Five) && !golemCut.empty();
        std::string words, alone;
        int hits = -1;
        long sideBySide = -1;
        if (ready) {
            const cv::Mat screen = onBlackScreen(golemCut, 3086, 413);
            const cv::Point labels(3165, 526);
            const double s = 1.1229;
            hits = five::labelWordsAt(screen, labels, s, ahead, &words);
            sideBySide = ahead.aheadCounts().sideBySide;
            // the strips as labelWordsAt cuts them, read one after the other
            for (int r = 0; r < 3; r++) {
                const cv::Rect strip =
                    cv::Rect(cv::Point((int)std::lround(labels.x - 6 * s), (int)std::lround(labels.y + (r * 27.0 - 7) * s)),
                             cv::Point((int)std::lround(labels.x + 100 * s),
                                       (int)std::lround(labels.y + (r * 27.0 + five::CAP + 7) * s))) &
                    cv::Rect(0, 0, screen.cols, screen.rows);
                alone += (r ? "|" : "") + plain.read(screen(strip).clone()).text;
            }
        }
        allPassed &= check(ready && hits >= 2 && words == alone && sideBySide == 3,
                           "5.0 label words beside a column read side by side as a reader alone reads them (got " +
                               std::to_string(hits) + " words, '" + words + "' / '" + alone + "', side by side " +
                               std::to_string(sideBySide) + ")");
    }();
    // What is read ahead: while no hand-over of as many groups is remembered,
    // a group's first row with its whole group; at a hand-over's first row
    // asked for, the rows the last such hand-over asked for (one that asked for
    // none is not remembered); a group's second row asked for, the rest of it;
    // else a row alone - more rows than nets read on by the nets there are,
    // and every reading the one a reader alone makes of the same bytes
    [&] {
        using Model = SCMiner::TextLineReader::Model;
        using Counts = SCMiner::TextLineReader::AheadCounts;
        const cv::Mat golemAppCut = testPicture("scanpanel/panel5_golem_app.png", L"SELFTEST_FIVE_GOLEM_APP");
        SCMiner::TextLineReader finder, ahead, alone;
        const bool ready =
            finder.loadEmbedded(Model::Five) && ahead.loadEmbedded(Model::Five) && alone.loadEmbedded(Model::Five);
        SCMiner::ScanPanel p;
        SCMiner::FiveLook l;
        const bool seen = ready && !golemAppCut.empty() &&
                          SCMiner::readPanelFive(onBlackScreen(golemAppCut, 3133, 462), p, &finder, &l) && l.seen;
        // a hand-over of the look's own rows and rows by label, a corner pixel
        // of each off by k: other bytes for every hand-over
        auto handOver = [&](int k) {
            std::vector<std::vector<cv::Mat>> groups(2);
            for (const SCMiner::FiveFigure* f : {&l.mass, &l.res, &l.inst, &l.volume}) {
                for (size_t g = 0; g < 2; g++) {
                    cv::Mat row = (g == 0 ? f->row : f->labelRow).clone();
                    if (!row.empty() && row.type() == CV_8UC3 && k > 0) {
                        cv::Vec3b& px = row.at<cv::Vec3b>(0, 0);
                        px[0] = (unsigned char)((px[0] + k) & 255);
                    }
                    groups[g].push_back(row);
                }
            }
            return groups;
        };
        bool alike = seen, full = seen;
        auto ask = [&](const cv::Mat& row) {
            full = full && !row.empty();
            const SCMiner::TextLineReader::Line a = ahead.read(row), b = alone.read(row);
            alike = alike && a.text == b.text && a.mean == b.mean && a.least == b.least;
        };
        std::string got;
        auto note = [&](const char* when, const Counts& c) {
            got += std::string(" ") + when + " " + std::to_string(c.sideBySide) + "/" + std::to_string(c.kept) + "/" +
                   std::to_string(c.alone);
        };
        bool as = seen;
        if (seen) {
            // 1, nothing remembered: label 0 -> its whole group (4), label 1
            // kept, own 0 -> its whole group (4)
            const auto h1 = handOver(0);
            ahead.expectRows(h1);
            ask(h1[1][0]);
            ask(h1[1][1]);
            ask(h1[0][0]);
            const Counts c1 = ahead.aheadCounts();
            note("1:", c1);
            as = as && c1.sideBySide == 8 && c1.kept == 1 && c1.alone == 0;
            // 2: label 0 -> with what 1 asked for (label 0, label 1, own 0): 3;
            // label 1 and own 0 kept; label 2 -> the rest of its group: 2;
            // own 1 -> the rest of its group: 3
            const auto h2 = handOver(1);
            ahead.expectRows(h2);
            ask(h2[1][0]);
            const Counts c2a = ahead.aheadCounts();
            ask(h2[1][1]);
            ask(h2[0][0]);
            ask(h2[1][2]);
            const Counts c2b = ahead.aheadCounts();
            ask(h2[0][1]);
            const Counts c2 = ahead.aheadCounts();
            note("2:", c2a);
            note("", c2b);
            note("", c2);
            as = as && c2a.sideBySide == 11 && c2b.sideBySide == 13 && c2b.kept == 3 && c2.sideBySide == 16 &&
                 c2.alone == 0;
            // 3: own 3 -> with what 2 asked for (label 0-2, own 0-1): 6 rows on
            // 4 nets; label 3 -> alone (its group asked for nothing yet)
            const auto h3 = handOver(2);
            ahead.expectRows(h3);
            ask(h3[0][3]);
            const Counts c3a = ahead.aheadCounts();
            ask(h3[1][3]);
            const Counts c3 = ahead.aheadCounts();
            note("3:", c3a);
            note("", c3);
            as = as && c3a.sideBySide == 22 && c3.sideBySide == 22 && c3.alone == 1;
            // 4 asks for nothing; 5: label 3 -> with what 3 asked for (own 3): 2
            ahead.expectRows(handOver(3));
            const auto h5 = handOver(4);
            ahead.expectRows(h5);
            ask(h5[1][3]);
            const Counts c5 = ahead.aheadCounts();
            note("5:", c5);
            as = as && c5.sideBySide == 24 && c5.alone == 1;
        }
        allPassed &= check(seen && full && alike && as,
                           "5.0 reading ahead: the rows the last hand-over asked for, the rest of a group at its second "
                           "row, a whole group only while nothing is remembered - each reading the one a reader alone "
                           "makes (got side by side/kept/alone" + got + ")");
    }();
}

}  // namespace selftest_detail
