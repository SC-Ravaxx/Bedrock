// The 5.0 panel's list where the plain tally decides (SCMINER_FIVE_TALLY): a look's list rows, read in a job of
// their own, go to the rule of the tally's stretch (FiveListRule.h), and its list shows beside the rock the tally
// gave - in the place of the contents job's readings and rules (ContentsJob.cpp). The figures never wait for the
// rows: a look taken while the reader is on an earlier look's counts without its own.
#include "AppInternal.h"

namespace SCMiner {

// A 5.0 look the tally took (`givenMass`: the mass of the rock it gave, 0 for none): its rows are read where the
// rule asks for them and the reader is through with the look before's
void Application::fiveListLook(int frameRows, float givenMass) {
    takeFiveListLook();
    FiveListReads look;
    look.stretch = fiveTally_.stretch();
    look.counted = fiveTally_.counted();
    look.mass = fiveTally_.leadingMass();
    if (givenMass > 0) {
        fiveListView_.given(look.stretch);
        fiveListMass_ = givenMass;
        showFiveList();   // (another stretch's list leaves with its rock now, not when this look's rows are read)
    }
    if (fiveListJob_.valid()) {
        fiveListBehind_.push_back(look);   // (looks reach the rule in the order taken)
        return;
    }
    TextLineReader* const lines = fiveReader();
    const FiveLook& five = fiveSteadier_.lastLook();
    // (under 900 lines no list rather than a wrong one: readContentsOnHud)
    if (lines && lines->ready() && five.seen && frameRows >= 900 &&
        fiveListRule_.asks(look.stretch, look.counted, look.mass)) {
        try {
            fiveListAsked_ = look;
            fiveListJob_ = std::async(std::launch::async, [lines, look, list = five.list, words = five.listWords,
                                                           scale = five.scale, sum = fiveListSum_]() mutable {
                FiveListJob job{look, std::move(sum)};
                readFiveListLook(list, words, scale, *lines, &job.sum, false, job.reads);
                return job;
            });
            return;
        } catch (const std::system_error&) {
            // no thread to be had: the look counts without its rows
        }
    }
    fiveListRule_.add(look);
    showFiveList();
}

// The rows read for an earlier look, once their job is done, to the rule - after them the looks taken since - and
// the list on view
void Application::takeFiveListLook() {
    if (fiveListJob_.valid()) {
        if (fiveListJob_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        // (as the contents job's: an exception in the job is a look without its rows)
        FiveListReads look = fiveListAsked_;
        try {
            FiveListJob job = fiveListJob_.get();
            look = std::move(job.reads);
            fiveListSum_ = std::move(job.sum);
        } catch (const std::exception& e) {
            std::cerr << "[rock] list reading failed: " << e.what() << std::endl;
        }
        fiveListRule_.add(look);
        for (const FiveListReads& behind : fiveListBehind_) fiveListRule_.add(behind);
        fiveListBehind_.clear();
    }
    showFiveList();
}

// The rule's list beside the rock on view where that is the rock the tally gave last, and off with it
void Application::showFiveList() {
    const bool onView = rockSeen_ && shownRock_.mass > 0 && shownRock_.mass == fiveListMass_;
    const FiveList& list = fiveListView_.look(onView, fiveListRule_.stretch(), fiveListRule_.list());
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
}

}  // namespace SCMiner
