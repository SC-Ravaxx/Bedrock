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
        std::error_code ec;
        std::filesystem::create_directories(dataPath("debug"), ec);
        const std::string path = dataPath("debug") + "/rock_lists.csv";
        const char* HEADER = "time,event,job_mass,rock_mass,whole,lines,sum,ms,tries,note";
        bool stale = std::filesystem::exists(path, ec) && std::filesystem::file_size(path, ec) > 20u * 1024u * 1024u;
        if (!stale && std::filesystem::exists(path, ec)) {
            std::ifstream in(path);
            std::string first;
            std::getline(in, first);
            while (!first.empty() && (first.back() == '\r' || first.back() == '\n')) first.pop_back();
            stale = first != HEADER;
        }
        if (stale) std::filesystem::rename(path, dataPath("debug") + "/rock_lists.old.csv", ec);
        const bool fresh = !std::filesystem::exists(path, ec);
        out.open(path, std::ios::app);
        if (fresh && out.is_open()) out << HEADER << std::endl;
    }
    if (!out.is_open()) return;
    const auto clock = std::chrono::system_clock::now();
    const std::time_t secs = std::chrono::system_clock::to_time_t(clock);
    const int millis = (int)(std::chrono::duration_cast<std::chrono::milliseconds>(clock.time_since_epoch()).count() % 1000);
    std::tm local{};
    localtime_s(&local, &secs);
    char when[16] = {};
    std::strftime(when, sizeof(when), "%H:%M:%S", &local);
    std::string note = why + (read ? (why.empty() ? "" : "; ") + read->note : std::string());
    note = note.substr(0, 160);
    for (char& c : note) {
        if (c == '"') c = '\'';
        if (c == '\n' || c == '\r') c = ' ';
    }
    char line[200];
    std::snprintf(line, sizeof(line), "%s.%03d,%s,%.0f,%.0f,%d,%d,%.2f,%.0f,%d,", when, millis, event, jobMass, rockMass,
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
// after the other do not differ in a single figure.
static bool sameMassRead(float a, float b) {
    if (a <= 0 || b <= 0) return false;
    const std::string x = std::to_string(std::lround(a)), y = std::to_string(std::lround(b));
    if (x == y) return true;
    if (x.size() != y.size()) return false;
    int differ = 0;
    for (size_t i = 0; i < x.size(); i++) differ += x[i] != y[i] ? 1 : 0;
    return differ == 1;
}

bool Application::collectRockContents() {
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
    if (DEV_ENV("SCMINER_CONTENTS_LOG")) {
        std::cout << "\n[rock] list for " << (int)contentsJobMass_ << " kg at " << (int)shownMass_ << " kg: "
                  << (read.whole ? "whole" : "not whole") << ", " << read.parts.size() << " lines, sum " << read.sum
                  << "; " << read.note << std::endl;
    }
    // The rock's line of rock_scans.csv: two readings alike for the mass the
    // view had when each picture was taken, whichever rock is on view now -
    // a pilot who scans the next rock within a second or two would leave
    // every list behind otherwise
    if (read.whole) {
        std::vector<RockScans::ScanPart> parts;
        for (const RockPartRead& part : read.parts) parts.push_back({part.ore, part.inert, part.percent, part.quality});
        if (listReadings_.confirms(contentsJobMass_, parts)) rockScans_.listed(contentsJobMass_, parts);
    }
    const bool thisRock = rockSeen_ && sameMassRead(contentsJobMass_, shownMass_);
    logRockList("result", contentsJobMass_, shownMass_, &read, contentsTries_,
                thisRock ? "for this rock" : "for another mass than on view: dropped");
    if (!thisRock) return false;
    RockStats rock;
    rock.mass = shownMass_;
    rock.ore = shownOre_;
    const bool firstOfTwo = read.whole && contentsFor_ <= 0;
    takeRockContents(read, rock);
    return firstOfTwo && contentsFor_ <= 0;
}

void Application::readContentsOnHud(const cv::Mat& frame, const ScanPanel& panel, const RockStats& rock) {
    // A 5.0 panel's list is read with the 5.0 model, 4.10's with the other.
    // The job's lines share the reader's lock with the panel's (TextLineReader).
    TextLineReader* const lines = panel.labelGlyph == FIVE_PANEL ? fiveReader() : &textLines_;
    if (!gui_ || !lines || !lines->ready() || rock.mass <= 0) return;
    // Under 900 lines the list's figures are a few pixels high: at 720 a
    // reading can pass every check with a figure wrong, twice running, where
    // from 1080 up none did across nine resolutions tested. No list rather
    // than a wrong one.
    if (frame.rows < 900) return;
    if (contentsJob_.valid()) return;   // a reading under way: collectRockContents takes it
    if (sameMassRead(rock.mass, contentsFor_)) return;   // read, and on view
    // Another mass than the list on view was read at. It may be that rock
    // still - with less of it left, or its mass read another way: the same
    // ore, where both looks named one, and the mass no more than a quarter
    // off - and then its list stays while it is read again. Of any other
    // rock it says nothing.
    const auto alike = [&](float mass, const std::string& ore) {
        return mass > 0 && (ore.empty() || rock.ore.empty() || ore == rock.ore) &&
               !RockScans::massFarOff(mass, rock.mass);
    };
    bool shown = alike(contentsFor_, contentsOre_);
    if (!shown && contentsFor_ > 0) {
        logRockList("off", contentsFor_, rock.mass, nullptr, contentsTries_, "the rock on view is another");
        contentsFor_ = 0;
        gui_->setRockContents(RockContents());
    }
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
    // keeps several cores busy for nothing. A rock that may be the one whose
    // list is on view: at once, and then every five seconds for as long as
    // the readings say it is - a mass that goes down or flickers would have
    // the list read on every look for good. Three readings running that do
    // not say so, and the list comes off.
    const auto now = std::chrono::steady_clock::now();
    if (shown && contentsTries_ >= 3) {
        logRockList("off", contentsFor_, rock.mass, nullptr, contentsTries_, "three readings did not say it again");
        contentsFor_ = 0;
        gui_->setRockContents(RockContents());
        shown = false;
    }
    if (shown ? contentsSeen_ == contentsShown_ && now - lastContentsRead_ < std::chrono::seconds(5)
              : contentsTries_ >= LIST_TRIES_RUNNING && now - lastContentsRead_ < std::chrono::seconds(5)) {
        return;
    }
    lastContentsRead_ = now;
    contentsTries_++;
    contentsJobMass_ = rock.mass;
    logRockList("start", rock.mass, rock.mass, nullptr, contentsTries_, shown ? "again, its list on view" : "");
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
            // view's mass and SCU - see readFiveContents
            contentsJob_ = std::async(std::launch::async, [lines, list = fiveSteadier_.lastLook().list, ore = rock.ore,
                                                           mass = rock.mass, scu = rock.scu]() {
                RockContents read;
                readFiveContents(list, ore, mass, scu, *lines, read);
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

void Application::takeRockContents(const RockContents& read, const RockStats& rock) {
    if (!read.whole) return;
    std::string key, words;
    char text[96];
    for (const RockPartRead& part : read.parts) {
        std::snprintf(text, sizeof(text), "%s:%.2f:%d;", part.inert ? "-" : part.ore.c_str(), part.percent, part.quality);
        key += text;
        if (part.inert) std::snprintf(text, sizeof(text), "%.2f %% inert", part.percent);
        else std::snprintf(text, sizeof(text), "%.2f %% %s at %d", part.percent, part.ore.c_str(), part.quality);
        words += (words.empty() ? "" : ", ") + std::string(text);
    }
    if (key != contentsSeen_) {
        // Once: the next look says whether it stands. And a whole list that
        // is not the one on view says that one is another rock's.
        contentsSeen_ = key;
        logRockList("first", rock.mass, rock.mass, &read, contentsTries_, "waits for a second that agrees");
        if (contentsFor_ > 0 && key != contentsShown_) {
            logRockList("off", contentsFor_, rock.mass, nullptr, contentsTries_, "a whole list of another rock read");
            contentsFor_ = 0;
            gui_->setRockContents(RockContents());
        }
        return;
    }
    const bool said = contentsFor_ > 0 && key == contentsShown_;
    if (!said) logRockList("shown", rock.mass, rock.mass, &read, contentsTries_, "");
    contentsFor_ = rock.mass;
    contentsOre_ = rock.ore;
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
