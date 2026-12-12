// The rock's contents job: the composition list read off the panel, its
// readings collected and taken, and the panel's spot kept for the next look.
#include "AppInternal.h"

namespace SCMiner {

namespace app_detail {

// What happens to a rock's list, step by step: a reading started, what it
// came back with and whether it was taken, the list shown, the list taken off
// and why. The other two logs say when a rock was looked at and what its
// figures read; this one says why its list came late or not at all.
void logRockList(const char* event, float jobMass, float rockMass, const RockContents* read, int tries,
                        const std::string& why) {
#ifndef BEDROCK_DEV_TOOLS
    (void)event; (void)jobMass; (void)rockMass; (void)read; (void)tries; (void)why;
    return;
#endif
    static std::ofstream out;
    static bool opened = false;
    if (!opened) {
        opened = true;
        static constexpr DebugCsv LOG{"rock_lists", "time,event,job_mass,rock_mass,whole,lines,sum,ms,tries,note",
                                      ROCK_LOG_MAX_BYTES};
        openDebugCsv(out, LOG);
    }
    if (!out.is_open()) return;
    const std::string note = csvSafe(why + (read ? (why.empty() ? "" : "; ") + read->note : std::string()), 160);
    char line[200];
    std::snprintf(line, sizeof(line), "%s,%s,%.0f,%.0f,%d,%d,%.2f,%.0f,%d,", clockMillis().c_str(), event, jobMass, rockMass,
                  read ? (read->whole ? 1 : 0) : -1, read ? (int)read->parts.size() : -1, read ? read->sum : -1.0f,
                  read ? read->ms : -1.0, tries);
    out << line << '"' << note << '"' << std::endl;
}
}  // namespace app_detail

// What the rock on view holds: the composition list under the panel's
// figures - a share and a quality for every part of it (RockContents). A
// list is some five lines of two or three words, at 50 ms a word for the
// second reader, so it is read off the window's thread like the loadout, on
// a copy of that corner of the picture, and only while the view has no list
// for this rock: on every look until two readings say the same - two looks,
// over a ground that lets the list be read. A reading counts only when its
// shares add up to the rock and every quality is one its ore has; two alike
// are asked for all the same, because a 6 read for an 8 in a share's last
// place passes both (54 readings to 3 on one Titanium rock).
//
// Which rock a list is of: the one whose mass the view had when the picture
// was taken, and no other - a pilot pans from one rock to the next of its
// kind without the panel going away, say two Hephaestanite rocks of 8,513
// and 7,058 kg one after the other. Two readings that say the same are one
// rock's whatever the mass did in between, for no two rocks have one list.
// The same mass, or the same mass with one figure misread (21,460 and
// 21,464 on one Copper rock, look by look), counts as one: otherwise a list
// read at the one is thrown away at the other, and the second reading that
// would agree with the first never comes. Two rocks a pilot looks at one
// after the other do not differ in a single figure (sameMassRead).

// A list stays on view only beside the mass it was read at, or that mass
// with one figure misread - not beside a rock of its ore within a quarter
// of it, which the view took for the same rock read another way: in every
// replay of the recorded sessions such a list was another rock's (575 kg's
// beside 600 kg's for up to 4.7 s in session 113146; 1,959 kg's beside
// 1,656 kg's for 11.8 s in 145519 once that rock was read). On any other
// mass the list comes off and that look reads it again; a rock mined down
// whose list reads as before has it back on that reading, which equals the
// last whole one (takeRockContents).
bool app_detail::listStaysOn(float listMass, float viewMass) {
    return sameMassRead(listMass, viewMass);
}

// One figure off is the same rock misread only while the steadier sums the
// same looks: rocks of one ore and size lie side by side, and his Gatac Hyun
// recording of 11 December 2026 met two such pairs on Nyx I, Agricium of 157
// and 152 kg and of 166 and 168 kg. With the view holding 166 kg over the
// looks of a rock between them, 168 kg was given after the steadier had
// started its sums again, and 166 kg's list stayed beside it for ten looks
// (the bench's own forgetting; the app's view had let 166 kg go). A list
// stays beside a mass one figure off its own only while the steadier has not
// started again since the list came; beside its own mass it stays whatever
// the starts - a modifier come or gone starts the sums again on the rock.
// Replayed over the 13 truth sets, their variants and that recording: 168
// kg's own list on view instead, and a bank rock of 457 kg its own instead of
// 455 kg's; no right list lost or later.
bool app_detail::listStaysOnRock(float listMass, float viewMass, int listRestarts, int steadierRestarts) {
    if (!listStaysOn(listMass, viewMass)) return false;
    return std::lround(listMass) == std::lround(viewMass) || listRestarts == steadierRestarts;
}

// When a look reads the list of a rock that has none on view: on every look
// for eight readings running, then every five seconds - a list over ground
// too busy to read it against keeps several cores busy for nothing. Read at
// once all the same is the second of two: a reading that came back whole and
// new waits for the next look to say whether it stands, outside the count.
// In session 145519, once its 727 kg rock was read, that rock's list spent
// seven readings without one whole, and the 707 kg rock after it - one
// figure off, of its ore - read its list whole on the eighth and waited five
// seconds for the second, by which time it was gone.
bool app_detail::listReadNow(int tries, double secondsSinceLast, bool secondOfTwo) {
    return secondOfTwo || tries < LIST_TRIES_RUNNING || secondsSinceLast >= 5.0;
}

// Two readings that say the same are one rock's whatever the mass did in
// between - also where the second was weighed by the look's own mass: the
// panel showed a mass other than the view's (fiveListWeighedBy), and the
// list read there is the one the rock on view read last. In the bank
// recording a 13 kg rock of tin read its list once, and the next looks read
// the same list beside 5 kg: dropped as another rock's, the 13 kg rock's list
// never came. Only while the view shows the rock it showed when that list
// was read and when this reading was asked: never another rock's list.
bool app_detail::listIsTheViewsToo(const std::string& key, const std::string& seen, float seenFor, float askedAt,
                                   float viewMass) {
    return !key.empty() && key == seen && sameMassRead(seenFor, viewMass) && sameMassRead(askedAt, viewMass);
}

// A rock's first look on the panel often comes one look before the steadier
// gives it: the look reads the new rock's mass and its list (weighed by that
// mass, fiveListWeighedBy) while the view still holds the rock before. The
// view drops that reading, but it is the first of two for its mass: the
// next reading, once the view shows that rock, shows the list at once. In
// session 105752 (a 10 kg rock after a 189 kg one) and in the recording rec
// (2,642 kg) the list was lost without it.
bool app_detail::listFirstForItsMass(bool whole, float jobMass, float askedAt, const std::string& key,
                                     const std::string& seen) {
    return whole && !key.empty() && key != seen && jobMass > 0 && !sameMassRead(jobMass, askedAt);
}

// The panel moves on to the next rock a look or several before the view
// does: the steadier gives the next rock only on its second agreeing look,
// and until then the view shows the last rock with its list, so no reading
// is asked (listStaysOn). A look that reads a mass of its own, alike on two
// of its readings, that is another rock's (fiveListWeighedBy) reads the list
// all the same, on the list schedule: the reading is that rock's - the view
// drops it as the first of two for its mass (listFirstForItsMass) and keeps
// the list it shows. In session 145519 the 508 kg rock's list was read
// whole on the look the panel first showed it, beside the 81 kg rock's list
// on view, and never asked for; once the view took 508 kg its one whole
// reading came on the rock's last look. Replayed over the 58 sets and
// variants: right lists in the view 219 -> 221 (145519's 508 kg, session
// 105752's 3 kg), none lost, later or another rock's; a fifth more readings.
bool app_detail::listAsked(float listMass, float viewMass, float lookMass) {
    if (!listStaysOn(listMass, viewMass)) return true;
    return lookMass > 0 && !sameMassRead(lookMass, viewMass);
}

// Two readings that say the same for one mass are that rock's list,
// whichever rock was read between them. The view asked the LAST whole
// reading to say it again, so a rock looked at, left for another and looked
// at again started over each time: its list came a look late, and on a
// single look not at all. The rock scans keep each mass's last whole
// reading a few rocks back (RockScans::ListReadings, for rock_scans.csv);
// where that one says what this reading says, read for the mass on view,
// it is the second of two. In the recording pm a pilot looks at two Iron
// rocks in turn, 25,612 and 19,554 kg, a picture each time, and the list
// of 25,612 kg never showed. Replayed over the 58 sets and variants: right
// lists in the view 221 -> 226 (session 232327's 1,515 kg on its second
// sighting, session 105752's 189 kg and 3 kg), none lost, later or another
// rock's; 3 % fewer readings.
bool app_detail::listSecondByItsMass(bool keptSaysIt, float jobMass, float viewMass) {
    return keptSaysIt && sameMassRead(jobMass, viewMass);
}

// The rock's looks summed (the cloud's proposal C, his decision of 6
// December 2026): the likeliest set of shares that adds up over the rock's
// looks, given at a lead of 10 (FiveListSum, readFiveListSum). It gives a list
// only where the view has none for the rock yet - two readings alike stay the
// first way to a list, and a list on view is never replaced by the sum.
bool app_detail::listBySum(bool listOnView, bool summedGiven) {
    return !listOnView && summedGiven;
}

// The sum takes the looks the rock's list memory takes - a reading for the
// rock on view (not weighed by another rock's mass, fiveListWeighedBy) on a
// look whose own mass read is that rock's (fiveOwnMassIs) - and starts anew
// with it (FiveListSum::forRock: another mass on view, the steadier starting
// again): the next rock's looks in the old rock's sum gave, over the recorded
// pairs of rocks, a list of neither at a lead of 10.9.
bool app_detail::listSums(bool sumOn, float jobMass, float viewMass, bool ownMassIsTheView) {
    return sumOn && jobMass == viewMass && ownMassIsTheView;
}

// The sum gives a list once the rock's looks lead by 10, but it was fed only
// on the readings the schedule asks (eight running, then one every five
// seconds), while the looks it needed stood on the screen: in session
// 232327 the tries of the 1,051 kg rock went to its sighting before, and
// three looks the schedule never read summed to its list; on the Gatac Hyun
// (session 111333) the 97 kg rock's looks summed to its list 4.8 s before
// the schedule's next reading. A look the schedule leaves out is read for
// the sum alone, where the sum takes it and the view has no list for the
// rock: the sum's reading only, outside the count - two readings alike stay
// the schedule's. Not in the last second before the schedule's next
// reading: one job at a time, and the sum's would hold that one back.
bool app_detail::listSumAlone(bool sumOn, bool listOnView, bool ownMassIsTheView, bool weighedByAnother,
                              double secondsSinceLast) {
    return sumOn && !listOnView && ownMassIsTheView && !weighedByAnother && secondsSinceLast < 4.0;
}

std::string app_detail::listKeyOf(const RockContents& read) {
    std::string key;
    char text[96];
    for (const RockPartRead& part : read.parts) {
        std::snprintf(text, sizeof(text), "%s:%.2f:%d;", part.inert ? "-" : part.ore.c_str(), part.percent, part.quality);
        key += text;
    }
    return key;
}

bool Application::collectRockContents() {
    collectLinesAlike();   // (an earlier reading's lines, said alike in their own job: fiveListLinesAlike)
    collectPutTogether();   // (an earlier reading's list, put together in its own job: fiveListPutTogether)
    if (!contentsJob_.valid() || contentsJob_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
        return false;
    }
    // (as the loadout's: an exception in the job is a list not read)
    RockContents read;
    try {
        read = contentsJob_.get();
    } catch (const std::exception& e) {
        std::cerr << "[rock] list reading failed: " << e.what() << std::endl;
    }
    const bool alikeAsked = keepLinesAlike(read);   // (its lines' own job, kept until it is done)
    keepPutTogether(read);
    // ...what it read of each line, for the next readings of the rock it was
    // asked for while that rock is on view (fiveListVoices)
    if (contentsJobFeeds_ && sameMassRead(contentsKept_.mass, contentsJobMass_)) contentsKept_.add(read);
    contentsJobFeeds_ = false;
    // ...and what it gave the rock's sum (readFiveListSum), as the job's copy took it
    const bool summed = contentsJobSums_ && read.summed && sameMassRead(contentsSum_.mass, contentsJobMass_);
    if (summed) contentsSum_.add(read.summed->look);
    contentsJobSums_ = false;
    if (DEV_ENV("SCMINER_CONTENTS_LOG")) {
        std::cout << "\n[rock] list for " << (int)contentsJobMass_ << " kg at " << (int)shownRock_.mass << " kg: "
                  << (read.whole ? "whole" : "not whole") << ", " << read.parts.size() << " lines, sum " << read.sum
                  << "; " << read.note << std::endl;
    }
    // The rock's line of rock_scans.csv: two readings alike for the mass the
    // view had when each picture was taken, whichever rock is on view now -
    // a pilot who scans the next rock within a second or two would leave
    // every list behind otherwise
    bool keptSaysIt = false;   // ...and the view's second of two (listSecondByItsMass)
    if (read.whole) {
        std::vector<RockScans::ScanPart> parts;
        for (const RockPartRead& part : read.parts) parts.push_back({part.ore, part.inert, part.percent, part.quality});
        keptSaysIt = listReadings_.confirms(contentsJobMass_, parts);
        if (keptSaysIt) rockScans_.listed(contentsJobMass_, parts);
        // ...and a vote for the list, for the mass it was read for (a 5.0
        // reading: its lines; FiveListVotes)
        if (!read.lines.empty()) contentsVotes_.add(contentsJobMass_, app_detail::listKeyOf(read));
    }
    // (or weighed by the look's own mass and the rock on view's list again:
    // listIsTheViewsToo)
    const bool thisRock = rockSeen_ && (sameMassRead(contentsJobMass_, shownRock_.mass) ||
                                        (read.whole && app_detail::listIsTheViewsToo(
                                                           app_detail::listKeyOf(read), contentsSeen_, contentsSeenFor_,
                                                           contentsJobView_, shownRock_.mass)));
    logRockList("result", contentsJobMass_, shownRock_.mass, &read, contentsTries_,
                thisRock ? "for this rock" : "for another mass than on view: dropped");
    if (!thisRock) {
        // ...the first of two for the look's own mass all the same
        // (listFirstForItsMass)
        const std::string key = app_detail::listKeyOf(read);
        if (app_detail::listFirstForItsMass(read.whole, contentsJobMass_, contentsJobView_, key, contentsSeen_)) {
            contentsSeen_ = key;
            contentsSeenFor_ = contentsJobMass_;
            contentsSecond_ = true;
            logRockList("first", contentsJobMass_, shownRock_.mass, &read, contentsTries_,
                        "for the look's own mass: waits for that rock on view");
        }
        return false;
    }
    // The reading kept for this mass says the same: the second of two,
    // whichever rock's list was read last (listSecondByItsMass)
    if (app_detail::listSecondByItsMass(keptSaysIt, contentsJobMass_, shownRock_.mass)) {
        const std::string key = app_detail::listKeyOf(read);
        if (key != contentsSeen_) {
            logRockList("second", contentsJobMass_, shownRock_.mass, &read, contentsTries_,
                        "the reading kept for its mass says the same");
            contentsSeen_ = key;
            contentsSeenFor_ = shownRock_.mass;
        }
    }
    // ...and one whose every line another look of the rock read alike, a
    // reading for the rock on view, where its lines' own job is done already
    // (fiveListLinesAlike; else at a later look: collectLinesAlike)
    if (alikeAsked && contentsJobMass_ == contentsJobView_ && linesAlikeNow()) {
        const std::string key = app_detail::listKeyOf(read);
        if (key != contentsSeen_) {
            logRockList("second", contentsJobMass_, shownRock_.mass, &read, contentsTries_,
                        "every line read alike on another look of the rock");
            contentsSeen_ = key;
            contentsSeenFor_ = shownRock_.mass;
        }
    }
    RockStats rock;
    rock.mass = shownRock_.mass;
    rock.ore = shownRock_.ore;
    const bool firstOfTwo = read.whole && contentsFor_ <= 0;
    takeRockContents(read, rock);
    // ...and where the view has no list for the rock still, the one its looks
    // summed give (listBySum)
    if (summed && sameMassRead(contentsJobMass_, shownRock_.mass) &&
        app_detail::listBySum(contentsFor_ > 0, read.summed->list.whole)) {
        const RockContents& list = read.summed->list;
        logRockList("summed", contentsJobMass_, shownRock_.mass, &list, contentsTries_, "the rock's looks summed");
        showRockContents(list, rock, app_detail::listKeyOf(list), "by its looks summed");
    }
    return firstOfTwo && contentsFor_ <= 0;
}

namespace {

// A reading's lines said alike on the rock's other looks (fiveListLinesAlike),
// in a job of its own, with a line reader of its own - loaded in its first job
// with the model of the reading's - beside the next reading; none where no
// thread is to be had
std::shared_ptr<std::future<bool>> linesAlikeJob(const RockContents& read, float mass, FiveListMemory memory,
                                                 std::vector<FiveLookBefore> before,
                                                 std::shared_ptr<TextLineReader> own, TextLineReader::Model model) {
    if (!own) return nullptr;
    try {
        return std::make_shared<std::future<bool>>(std::async(
            std::launch::async, [read, mass, memory = std::move(memory), before = std::move(before), own, model]() {
                if (!own->ready() && !own->loadEmbedded(model)) return false;
                return fiveListLinesAlike(read, mass, memory, before, *own);
            }));
    } catch (const std::system_error&) {
        return nullptr;
    }
}

// A reading's list put together line by line (fiveListPutTogether), in a
// job of its own with a line reader of its own - loaded in its first job with
// the model of the reading's -, beside the next reading and the lines-alike
// job
std::shared_ptr<FiveListPut> putTogetherJob(const RockContents& read, std::vector<FiveFigure> list, std::string ore,
                                            float mass, float scu, FiveListMemory memory,
                                            std::vector<FiveLookBefore> before, std::shared_ptr<TextLineReader> own,
                                            TextLineReader::Model model) {
    if (!own) return nullptr;
    try {
        auto put = std::make_shared<FiveListPut>();
        put->job = std::async(std::launch::async, [read, list = std::move(list), ore = std::move(ore), mass, scu,
                                                   memory = std::move(memory), before = std::move(before), own,
                                                   model]() {
            RockContents out;
            if (!own->ready() && !own->loadEmbedded(model)) return out;
            fiveListPutTogether(read, list, ore, mass, scu, memory, before, *own, out);
            return out;
        });
        return put;
    } catch (const std::system_error&) {
        return nullptr;
    }
}

}  // namespace

void Application::readContentsOnHud(const cv::Mat& frame, const ScanPanel& panel, const RockStats& rock) {
    // A 5.0 panel's list is read with the 5.0 model, 4.10's with the other.
    // The job's lines share the reader's lock with the panel's (TextLineReader).
    TextLineReader* const lines = panel.labelGlyph == FIVE_PANEL ? fiveReader() : &textLines_;
    if (!gui_ || !lines || !lines->ready() || rock.mass <= 0) return;
    // Where the plain tally decides, a 5.0 panel's list is the rule's of the tally's stretch (fiveListLook)
    if (panel.labelGlyph == FIVE_PANEL && fiveTallyDecides()) return;
    // Under 900 lines the list's figures are a few pixels high: at 720 a
    // reading can pass every check with a figure wrong, twice running, where
    // from 1080 up none did across nine resolutions tested. No list rather
    // than a wrong one.
    if (frame.rows < 900) return;
    if (contentsJob_.valid()) return;   // a reading under way: collectRockContents takes it
    // read, and on view - unless the panel shows the next rock (listAsked)
    float lookMass = rock.mass, lookScu = rock.scu;
    if (panel.labelGlyph != FIVE_PANEL || !fiveListWeighedBy(fiveSteadier_.lastLook(), lookMass, lookScu)) lookMass = 0;
    // ...and the list of a rock given before the steadier started again comes
    // off beside a mass one figure off its own: another rock (listStaysOnRock)
    if (contentsFor_ > 0 && app_detail::listStaysOn(contentsFor_, rock.mass) &&
        !app_detail::listStaysOnRock(contentsFor_, rock.mass, contentsForRestarts_, fiveSteadier_.restarts())) {
        logRockList("off", contentsFor_, rock.mass, nullptr, contentsTries_, "one figure off after a new start");
        contentsFor_ = 0;
        gui_->setRockContents(RockContents());
    }
    if (!app_detail::listAsked(contentsFor_, rock.mass, lookMass)) return;
    // Another mass than the list on view was read at: the list comes off,
    // and this look reads it again (listStaysOn)
    if (contentsFor_ > 0 && !app_detail::listStaysOn(contentsFor_, rock.mass)) {
        logRockList("off", contentsFor_, rock.mass, nullptr, contentsTries_, "the rock on view is another");
        contentsFor_ = 0;
        gui_->setRockContents(RockContents());
    }
    // The readings asked so far count on for a rock that may be the one
    // they were asked for - the same ore, where both looks named one, and
    // the mass no more than a quarter off
    const auto alike = [&](float mass, const std::string& ore) {
        return mass > 0 && (ore.empty() || rock.ore.empty() || ore == rock.ore) &&
               !RockScans::massFarOff(mass, rock.mass);
    };
    if (!alike(contentsWanted_, contentsWantedOre_)) {
        contentsTries_ = 0;
        lastContentsRead_ = {};
    }
    contentsWanted_ = rock.mass;
    contentsWantedOre_ = rock.ore;
    const cv::Rect part = rockContentsRegion(panel, frame.size());
    if (part.area() <= 0) return;   // this look found no label column to place the list by
    // How often. A rock without a list: on every look, eight running, then
    // every five seconds - a list over ground too busy to read it against
    // keeps several cores busy for nothing. (A list shown asks no more
    // readings, so the first look after it came off reads at once.)
    const auto now = std::chrono::steady_clock::now();
    const bool second = contentsSecond_;
    const double sinceLast = std::chrono::duration<double>(now - lastContentsRead_).count();
    if (!app_detail::listReadNow(contentsTries_, sinceLast, second)) {
        // ...but for the rock's sum alone, where the sum takes this look (listSumAlone)
        if (panel.labelGlyph == FIVE_PANEL &&
            app_detail::listSumAlone(fiveListSumOn(), contentsFor_ > 0,
                                     fiveOwnMassIs(fiveSteadier_.lastLook(), rock.mass), lookMass > 0, sinceLast)) {
            contentsSum_.forRock(rock.mass, fiveSteadier_.restarts());
            contentsJobMass_ = rock.mass;
            contentsJobView_ = rock.mass;
            contentsJobFeeds_ = false;
            contentsJobSums_ = true;
            logRockList("start", rock.mass, rock.mass, nullptr, contentsTries_, "for the rock's sum alone");
            try {
                contentsJob_ = std::async(std::launch::async, [lines, list = fiveSteadier_.lastLook().list,
                                                               words = fiveSteadier_.lastLook().listWords,
                                                               ore = rock.ore, mass = rock.mass, scu = rock.scu,
                                                               sum = contentsSum_]() mutable {
                    RockContents read;
                    readFiveListSum(list, words, ore, mass, scu, *lines, sum, read);
                    read.note = "5.0: read for the rock's sum alone";
                    return read;
                });
            } catch (const std::system_error&) {
                contentsJobSums_ = false;   // no thread to be had: the next look
            }
        }
        return;
    }
    contentsSecond_ = false;
    if (!second) {
        lastContentsRead_ = now;
        contentsTries_++;
    }
    contentsJobMass_ = rock.mass;
    contentsJobView_ = rock.mass;
    logRockList("start", rock.mass, rock.mass, nullptr, contentsTries_, second ? "the second of two" : "");
    rockScans_.tried(rock.mass);
    ScanPanel moved = panel;
    moved.labels -= part.tl();
    // ...and its kg per SCU, which names the lines Hephaestanite and Quartz
    // share (nameContentsByRock) - as a rock of the usual numbers would weigh
    const double kgPerScu = RockScans::usualKgPerScu(rock);
    try {
        if (panel.labelGlyph == FIVE_PANEL) {
            // a 5.0 panel's list by line, off the lines the look cut (the
            // steadier's copy holds those it read already), for the rock on
            // view's mass and SCU - see readFiveContents -, or the look's own
            // where they are another rock's: the list is then that rock's,
            // and taken for the view only once it shows that rock
            // (fiveListWeighedBy, collectRockContents)
            float mass = rock.mass, scu = rock.scu;
            if (fiveListWeighedBy(fiveSteadier_.lastLook(), mass, scu)) contentsJobMass_ = mass;
            // ...and with what the rock's other looks read of each line, as a
            // second voice where this look's lines give no list: kept for the
            // rock on view alone, a copy of it to the job, and only on a look
            // whose own mass read is that rock's (fiveListVoices)
            const bool voices = fiveListVoices() && contentsJobMass_ == rock.mass &&
                                fiveOwnMassIs(fiveSteadier_.lastLook(), rock.mass);
            if (fiveListVoices()) contentsKept_.forRock(rock.mass, fiveSteadier_.restarts());
            contentsJobFeeds_ = voices;
            // ...and every line of a whole reading for the rock on view said
            // alike on another look of it (linesAlikeFor, fiveListLinesAlike)
            const bool alike = linesAlikeFor(rock.mass) && !contentsAlike_.job;   // (one such job at a time)
            if (alike && !alikeLines_) alikeLines_ = std::make_shared<TextLineReader>();
            // ...and the list of a reading not whole put together line by line,
            // on a look whose own mass read is the rock's (fiveListPutTogether)
            const bool putAsked = alike && contentsJobFeeds_ && !contentsPut_.job;
            if (putAsked && !putLines_) putLines_ = std::make_shared<TextLineReader>();
            const TextLineReader::Model model = lines->model();
            // ...and the look into the rock's sum, a copy of it to the job
            // (listSums, readFiveListSum)
            const bool sums = app_detail::listSums(fiveListSumOn(), contentsJobMass_, rock.mass,
                                                   fiveOwnMassIs(fiveSteadier_.lastLook(), rock.mass));
            if (fiveListSumOn()) contentsSum_.forRock(rock.mass, fiveSteadier_.restarts());
            contentsJobSums_ = sums;
            contentsJob_ = std::async(std::launch::async, [lines, list = fiveSteadier_.lastLook().list,
                                                           words = fiveSteadier_.lastLook().listWords, ore = rock.ore,
                                                           mass, scu, voices,
                                                           kept = voices ? contentsKept_ : FiveListMemory(), sums,
                                                           sum = sums ? contentsSum_ : FiveListSum(), alike,
                                                           memory = alike ? contentsKept_ : FiveListMemory(),
                                                           before = alike ? contentsBeforeRock_ : std::vector<FiveLookBefore>(),
                                                           seen = contentsSeen_, putAsked,
                                                           putOwn = putAsked ? putLines_ : std::shared_ptr<TextLineReader>(),
                                                           own = alike ? alikeLines_ : std::shared_ptr<TextLineReader>(),
                                                           model]() mutable {
                RockContents read;
                readFiveContents(list, ore, mass, scu, *lines, read, voices ? &kept : nullptr);
                if (sums) readFiveListSum(list, words, ore, mass, scu, *lines, sum, read);
                // ...and whether each line was said alike on another look of the
                // rock, in a job of its own: the next reading need not wait for it
                if (alike && read.whole && read.note == "5.0: by line" && app_detail::listKeyOf(read) != seen) {
                    read.linesAlike = linesAlikeJob(read, mass, std::move(memory), std::move(before), own, model);
                } else if (putAsked && (!read.whole || read.note == "5.0: by line, a line mended")) {
                    // (a list mended by one edit is put together as well, as
                    // the reading that failed would be: fiveListMended)
                    read.putTogether = putTogetherJob(read, list, ore, mass, scu, std::move(memory), std::move(before),
                                                      putOwn, model);
                }
                return read;
            });
        } else {
            contentsJob_ = std::async(std::launch::async,
                                      [lines, picture = frame(part).clone(), moved, ore = rock.ore, kgPerScu]() {
                                          RockContents read;
                                          readRockContents(picture, moved, ore, *lines, read, kgPerScu);
                                          return read;
                                      });
        }
    } catch (const std::system_error&) {
        // no thread to be had: the reading waits for the next look
    }
}

// A 5.0 look's list kept for the rock of its own mass, read alike twice,
// where the look left no rock on view - decided at the next look (the view
// is then as the look left it): the panel shows the next rock before the
// steadier gives its figures. A view cleared drops it (forgetFiveLooksBefore).
void Application::noteFiveLookForList(int frameRows) {
    if (contentsLookNew_ && shownRock_.mass <= 0) {
        contentsBefore_.push_back(std::move(contentsLookNow_));
        if (contentsBefore_.size() > 8) contentsBefore_.erase(contentsBefore_.begin());
    }
    contentsLookNew_ = false;
    contentsLookNow_ = FiveLookBefore();
    float mass = -1, scu = -1;
    if (frameRows < 900 || !fiveReader() || !fiveListWeighedBy(fiveSteadier_.lastLook(), mass, scu)) return;
    contentsLookNow_.mass = mass;
    contentsLookNow_.list = fiveSteadier_.lastLook().list;
    contentsLookNew_ = true;
}

// A reading for the rock on view (not weighed by another mass): the rock's
// memory of its lines is kept and fed (fiveOwnMassIs) whatever
// SCMINER_FIVE_LIST_VOICES says, and the looks before its figures are handed
// to it at its first reading
bool Application::linesAlikeFor(float mass) {
    if (contentsJobMass_ != mass) return false;
    contentsKept_.forRock(mass, fiveSteadier_.restarts());
    contentsJobFeeds_ = fiveOwnMassIs(fiveSteadier_.lastLook(), mass);
    if (!sameMassRead(contentsBeforeFor_, mass) || contentsBeforeRestarts_ != fiveSteadier_.restarts()) {
        contentsBeforeFor_ = mass;
        contentsBeforeRestarts_ = fiveSteadier_.restarts();
        contentsBeforeRock_ = std::move(contentsBefore_);   // (fiveListLinesAlike reads those of its mass)
        contentsBefore_.clear();
    }
    return true;
}

// A reading's lines' own job (fiveListLinesAlike), kept until it is done: a
// future of std::async waits in its destructor
bool Application::keepLinesAlike(RockContents& read) {
    if (!read.linesAlike) return false;
    contentsAlike_.job = std::move(read.linesAlike);
    read.linesAlike.reset();
    contentsAlike_.read = read;
    contentsAlike_.key = app_detail::listKeyOf(read);
    contentsAlike_.mass = contentsJobMass_;
    contentsAlike_.stale = false;
    return true;
}

// The reading just taken: every line said alike, its job done already
bool Application::linesAlikeNow() {
    if (!contentsAlike_.job || contentsAlike_.stale ||
        contentsAlike_.job->wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
        return false;
    }
    bool alike = false;
    try {
        alike = contentsAlike_.job->get();
    } catch (const std::exception&) {
    }
    contentsAlike_ = LinesAlike();
    return alike;
}

// An earlier reading's job done since: every line said alike, and the rock's
// first of two still that reading, its rock on view without a list - the
// list goes on view as the second of two would put it there
bool Application::collectLinesAlike() {
    if (!contentsAlike_.job || contentsAlike_.job->wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
        return false;
    }
    LinesAlike done = std::move(contentsAlike_);
    contentsAlike_ = LinesAlike();
    bool alike = false;
    try {
        alike = done.job->get();
    } catch (const std::exception&) {
    }
    if (!alike || done.stale || !rockSeen_ || contentsFor_ > 0 || done.key != contentsSeen_ ||
        !sameMassRead(done.mass, shownRock_.mass)) {
        return false;
    }
    RockStats rock;
    rock.mass = shownRock_.mass;
    rock.ore = shownRock_.ore;
    if (contentsVotes_.inDoubt(rock.mass, done.key)) {
        logRockList("held", rock.mass, rock.mass, &done.read, contentsTries_, "a share read otherwise for this rock");
        return false;
    }
    logRockList("second", done.mass, rock.mass, &done.read, contentsTries_,
                "every line read alike on another look of the rock, after it");
    showRockContents(done.read, rock, done.key, "");
    return true;
}

// A reading's list put together in its own job (fiveListPutTogether), kept
// until it is done: a future of std::async waits in its destructor
bool Application::keepPutTogether(RockContents& read) {
    if (!read.putTogether) return false;
    contentsPut_.job = std::move(read.putTogether);
    read.putTogether.reset();
    contentsPut_.mass = contentsJobMass_;
    contentsPut_.stale = false;
    return true;
}

// That job done: the list put together goes on view where its rock is on
// view without a list still, and no other reading of the rock puts a share
// of it in doubt (FiveListVotes::inDoubt)
bool Application::collectPutTogether() {
    if (!contentsPut_.job || contentsPut_.job->job.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
        return false;
    }
    ListPut done = std::move(contentsPut_);
    contentsPut_ = ListPut();
    RockContents list;
    try {
        list = done.job->job.get();
    } catch (const std::exception&) {
    }
    if (!list.whole || done.stale || !rockSeen_ || contentsFor_ > 0 || !sameMassRead(done.mass, shownRock_.mass)) {
        return false;
    }
    RockStats rock;
    rock.mass = shownRock_.mass;
    rock.ore = shownRock_.ore;
    const std::string key = app_detail::listKeyOf(list);
    if (contentsVotes_.inDoubt(rock.mass, key)) {
        logRockList("held", rock.mass, rock.mass, &list, contentsTries_, "a share read otherwise for this rock");
        return false;
    }
    showRockContents(list, rock, key, "put together by its lines");
    return true;
}

void Application::forgetFiveLooksBefore() {
    contentsAlike_.stale = true;   // (an earlier reading's job is dropped once done)
    contentsPut_.stale = true;
    contentsLookNew_ = false;
    contentsBefore_.clear();
    contentsBeforeRock_.clear();
    contentsBeforeFor_ = 0;
    contentsBeforeRestarts_ = -1;
}

void Application::takeRockContents(const RockContents& read, const RockStats& rock) {
    if (!read.whole) return;
    const std::string key = app_detail::listKeyOf(read);
    if (key != contentsSeen_) {
        // Once: the next look says whether it stands. And a whole list that
        // is not the one on view says that one is another rock's.
        contentsSeen_ = key;
        contentsSeenFor_ = rock.mass;
        contentsSecond_ = true;
        logRockList("first", rock.mass, rock.mass, &read, contentsTries_, "waits for a second that agrees");
        if (contentsFor_ > 0 && key != contentsShown_) {
            logRockList("off", contentsFor_, rock.mass, nullptr, contentsTries_, "a whole list of another rock read");
            contentsFor_ = 0;
            gui_->setRockContents(RockContents());
        }
        return;
    }
    // ...unless the rock's other readings put a share of it in doubt
    // (FiveListVotes::inDoubt)
    if (!(contentsFor_ > 0 && key == contentsShown_) && contentsVotes_.inDoubt(rock.mass, key)) {
        logRockList("held", rock.mass, rock.mass, &read, contentsTries_, "a share read otherwise for this rock");
        return;
    }
    showRockContents(read, rock, key, "");
}

void Application::showRockContents(const RockContents& read, const RockStats& rock, const std::string& key,
                                   const char* how) {
    std::string words;
    char text[96];
    for (const RockPartRead& part : read.parts) {
        if (part.inert) std::snprintf(text, sizeof(text), "%.2f %% inert", part.percent);
        else std::snprintf(text, sizeof(text), "%.2f %% %s at %d", part.percent, part.ore.c_str(), part.quality);
        words += (words.empty() ? "" : ", ") + std::string(text);
    }
    const bool said = contentsFor_ > 0 && key == contentsShown_;
    if (!said) logRockList("shown", rock.mass, rock.mass, &read, contentsTries_, how);
    contentsFor_ = rock.mass;
    contentsForRestarts_ = fiveSteadier_.restarts();
    contentsShown_ = key;
    contentsTries_ = 0;
    gui_->setRockContents(read);
    // ...and what players on UEX pay for a part this good
    uexRockOres_.clear();
    for (const RockPartRead& part : read.parts) {
        if (!part.inert && !part.ore.empty() && part.quality >= UEX_MARKET_QUALITY) uexRockOres_.push_back(part.ore);
    }
    if (!said) std::cout << "\n[rock] holds " << words << std::endl;
}

// The last panel's place, across sessions.
//
// A player who quits in the pilot seat sits down in it again: the panel
// comes back where it was, and the glance can look there from the first
// scan instead of after the first full search - which, with nothing known,
// tries the orange ink only every other look and takes up to three seconds
// to notice the first rock. The viewport's size goes with it: another
// resolution puts the panel elsewhere, and a spot that does not fit reaches
// no bar and costs a few milliseconds a scan until a panel is read.
void Application::loadPanelSpot(const cv::Size& viewport) {
    std::ifstream in(dataPath(PANEL_SPOT_FILE));
    if (!in.is_open()) return;
    int w = 0, h = 0, x = -1, y = -1, ink = 0;
    double scale = 0;
    std::string glyph;
    in >> w >> h >> x >> y >> scale >> glyph >> ink;
    if (!in || w != viewport.width || h != viewport.height || x < 0 || y < 0 || scale <= 0 || glyph.size() != 1) return;
    PanelSpot spot;
    spot.known = true;
    spot.labels = cv::Point(x, y);
    spot.scale = scale;
    spot.glyph = glyph[0];
    spot.ink = ink;
    setPanelSpot(spot);
    preferPanelInk(spot.ink);
    keptSpot_ = spot;
}

void Application::keepPanelSpot(const cv::Size& viewport) {
    const PanelSpot spot = lastPanelSpot();
    if (!spot.known) return;
    // a few pixels of sway are the same place; the file is written for a
    // seat change, not for every rock
    if (keptSpot_.known && keptSpot_.glyph == spot.glyph && keptSpot_.ink == spot.ink &&
        std::abs(keptSpot_.scale - spot.scale) < 0.03 && std::abs(keptSpot_.labels.x - spot.labels.x) < 20 &&
        std::abs(keptSpot_.labels.y - spot.labels.y) < 20) {
        return;
    }
    std::ofstream out(dataPath(PANEL_SPOT_FILE), std::ios::trunc);
    if (!out.is_open()) return;
    out << viewport.width << ' ' << viewport.height << ' ' << spot.labels.x << ' ' << spot.labels.y << ' ' << spot.scale
        << ' ' << spot.glyph << ' ' << spot.ink << '\n';
    keptSpot_ = spot;
}

}  // namespace SCMiner
