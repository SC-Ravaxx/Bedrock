// The 5.0 panel's list where the plain tally decides (fiveTallyDecides): a look's list rows, read in a job of
// their own, go to the rule of the tally's stretch (FiveListRule.h), and its list shows beside the rock the tally
// gave - in the place of the contents job's readings and rules (ContentsJob.cpp). The figures never wait for the
// rows, and the rows never wait for a sum: FiveListFeed keeps the order the looks count in, and the look to be read
// next while a look's rows are out.
#include "AppInternal.h"

namespace SCMiner {

// A 5.0 look the tally took (`givenMass`: the mass of the rock it gave, 0 for none): its rows are read where the
// rule asks for them and the reader is through with the look before's - else, where its rows can be read, it is
// kept to be read next
void Application::fiveListLook(int frameRows, float givenMass) {
    takeFiveListLook();
    FiveListReads look;
    look.stretch = fiveTally_.stretch();
    look.counted = fiveTally_.counted();
    look.mass = fiveTally_.leadingMass();
    if (givenMass > 0) {
        fiveListView_.given(look.stretch);
        fiveListMass_ = givenMass;
    }
    TextLineReader* const lines = fiveReader();
    const FiveLook& five = fiveSteadier_.lastLook();
    // (under 900 lines no list rather than a wrong one: readContentsOnHud)
    const bool readable = lines && lines->ready() && five.seen && frameRows >= 900;
    FiveListCuts cuts{five.list, five.listWords, five.scale};
    const bool waits = fiveListFeed_.rowsOut();
    if (!fiveListFeed_.look(look, readable)) {
        if (waits && readable) fiveListNext_ = std::move(cuts);   // (kept to be read next: FiveListFeed::look)
        showFiveList();   // (another stretch's list leaves with its rock now, not when a look's rows are read)
        return;
    }
    readFiveListRows(look, std::move(cuts));
}

// A look's rows read in a job of their own, side by side on the reader's nets (readFiveListLook)
void Application::readFiveListRows(FiveListReads look, FiveListCuts cuts) {
    fiveListAsked_ = look;
    fiveListCuts_ = std::move(cuts);
    TextLineReader* const lines = fiveReader();
    if (!lines) {
        takeFiveListRows(look);   // no reader: the look counts without its rows
        showFiveList();
        return;
    }
    try {
        fiveListJob_ = std::async(std::launch::async,
                                  [lines, look, list = fiveListCuts_.list, scale = fiveListCuts_.scale]() mutable {
                                      readFiveListLook(list, {}, scale, *lines, nullptr, false, look);
                                      return look;
                                  });
        rockScans_.tried((float)look.mass);   // (a reading of the rock's list began, for its scan)
        showFiveList();
    } catch (const std::system_error&) {
        takeFiveListRows(look);   // no thread to be had: the look counts without its rows
        showFiveList();
    }
}

// What the list's jobs have read, once they are done, to the rule - the main loop asks every round, so a list
// shows the moment its rows are read and not at the next look - and the list on view
void Application::takeFiveListLook() {
    const auto done = [](const auto& job) {
        return job.valid() && job.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    };
    if (done(fiveListJob_)) {
        // (as the contents job's: an exception in the job is a look without its rows)
        FiveListReads look = fiveListAsked_;
        try {
            look = fiveListJob_.get();
        } catch (const std::exception& e) {
            std::cerr << "[rock] list reading failed: " << e.what() << std::endl;
        }
        takeFiveListRows(look);
    }
    if (done(fiveListSumJob_)) {
        FiveListSumJob job;
        try {
            job = fiveListSumJob_.get();
            fiveListSum_ = std::move(job.sum);
        } catch (const std::exception& e) {
            std::cerr << "[rock] list sum failed: " << e.what() << std::endl;
        }
        fiveListFeed_.sumRead(job.stretch, job.mass, job.summed);
    }
    showFiveList();
}

// A look's rows as read, to the rule; where its rock has no list after them the rock's looks are summed with this
// one, in the sum's own job - and the look kept meanwhile has its rows read next
void Application::takeFiveListRows(const FiveListReads& look) {
    if (fiveListFeed_.rowsRead(look)) sumFiveListRock(look);
    FiveListReads next;
    if (fiveListFeed_.nextRows(next)) readFiveListRows(next, std::move(fiveListNext_));
}

// The rock's looks summed with the look whose rows were read last, in a job of their own
void Application::sumFiveListRock(const FiveListReads& look) {
    try {
        if (TextLineReader* const lines = fiveReader()) {
            fiveListSumJob_ = std::async(std::launch::async,
                                         [lines, stretch = look.stretch, mass = look.mass,
                                          list = std::move(fiveListCuts_.list), words = std::move(fiveListCuts_.words),
                                          sum = fiveListSum_]() mutable {
                                             FiveListSumJob job{stretch, mass, FiveListSummed(), std::move(sum)};
                                             job.summed = sumFiveListLook(list, words, *lines, stretch, mass, job.sum);
                                             return job;
                                         });
            return;
        }
    } catch (const std::system_error&) {
        // no thread to be had
    }
    fiveListFeed_.sumRead(look.stretch, look.mass, FiveListSummed());   // no reader, no thread: no sum
}

// The rule's list beside the rock on view where that is the rock the tally gave last, and off with it
void Application::showFiveList() {
    const bool onView = rockSeen_ && shownRock_.mass > 0 && shownRock_.mass == fiveListMass_;
    const FiveListRule& rule = fiveListFeed_.rule();
    const FiveList& list = fiveListView_.look(onView, rule.stretch(), rule.list());
    const std::string key = fiveListKey(list);
    if (key == fiveListShown_) return;
    fiveListShown_ = key;
    if (list.empty()) {
        app_detail::logRockList("off", contentsFor_, shownRock_.mass, nullptr, 0, "the tally's stretch has no list");
        contentsFor_ = 0;
        gui_->setRockContents(RockContents());
        return;
    }
    RockStats rock;
    rock.mass = shownRock_.mass;
    rock.ore = shownRock_.ore;
    showRockContents(fiveListContents(list), rock, key, "by the rule of the tally's stretch");
    // ...and to the rock's line of rock_scans.csv and the service where two of its looks read it alike
    rockScans_.listed(rock.mass, fiveListForRecord(rule, list));
}

}  // namespace SCMiner
