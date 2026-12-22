// The rock view's feed: the scan panel's looks (lookForRock), the steady rock,
// the panel pictures, rock_readings.csv and when a rock is gone.
#include "AppInternal.h"
#include "CsvText.h"
#include "ProcessCpu.h"
#include "RockLookPace.h"

namespace SCMiner {

// The middle reading of the recent ones, figure by figure.
//
// A median rather than an average: OCR fails by reading a whole digit wrong,
// so a bad reading is not a little off but a lot, and an average carries it
// into the answer where a median throws it away. The ore's name is not a
// number, so it takes the one seen most often.
RockStats Application::steadyRock(const std::deque<RockStats>& readings) {
    RockStats out;
    if (readings.empty()) return out;

    auto middle = [&](float RockStats::*field) {
        std::vector<float> seen;
        for (const RockStats& r : readings) {
            if (r.*field > 0) seen.push_back(r.*field);
        }
        if (seen.empty()) return 0.0f;
        std::sort(seen.begin(), seen.end());
        return seen[seen.size() / 2];
    };
    out.mass = middle(&RockStats::mass);
    out.instability = middle(&RockStats::instability);
    out.scu = middle(&RockStats::scu);
    // Resistance is the one figure that is legitimately zero - plenty of
    // rocks have none - so it cannot be filtered on "greater than zero". It
    // CAN be missing, though, and a reader that failed hands back -1: that is
    // not a reading and must not be averaged with ones that are, or shown as
    // "-1 %".
    //
    // And a reading from the cockpit and one from the turret are two figures
    // for one rock - 75 % white and 52 % green, or red - whose middle is
    // neither. The kind seen more often wins, the newer one on a tie, and only
    // its own readings go into the middle.
    {
        int lowered = 0, plain = 0;
        for (const RockStats& r : readings) {
            if (r.resistance < 0) continue;
            if (r.resistanceAdjusted) lowered++; else plain++;
        }
        bool useLowered = lowered > plain;
        if (lowered == plain && lowered > 0) {
            for (auto it = readings.rbegin(); it != readings.rend(); ++it) {
                if (it->resistance >= 0) { useLowered = it->resistanceAdjusted; break; }
            }
        }
        std::vector<float> seen;
        for (const RockStats& r : readings) {
            if (r.resistance >= 0 && r.resistanceAdjusted == useLowered) {
                seen.push_back(r.resistance);
            }
        }
        std::sort(seen.begin(), seen.end());
        out.resistance = seen.empty() ? -1.0f : seen[seen.size() / 2];
        out.resistanceAdjusted = useLowered && !seen.empty();
        // 5.0 prints the laser's modifiers beside the figures: the newest
        // reading of the kind taken carries them on
        for (auto it = readings.rbegin(); it != readings.rend(); ++it) {
            if (!it->deltasRead) continue;
            out.deltasRead = true;
            if (it->resistance >= 0 && it->resistanceAdjusted == useLowered) {
                out.resistanceDelta = it->resistanceDelta;
                break;
            }
        }
        for (auto it = readings.rbegin(); it != readings.rend(); ++it) {
            if (it->deltasRead && it->instability >= 0) {
                out.instabilityDelta = it->instabilityDelta;
                break;
            }
        }
    }
    {
        std::map<std::string, int> votes;
        for (const RockStats& r : readings) {
            if (!r.ore.empty()) votes[r.ore]++;
        }
        int best = 0;
        for (const auto& v : votes) {
            if (v.second > best) { best = v.second; out.ore = v.first; }
        }
    }
    return out;
}

// Nyx I's rocks are made of the 5.0 numbers (RockModel in MiningAdvice.h):
// where the place says so, or in Nyx before the log names the body, where
// the figures fit only those
void Application::rockModelFor(RockStats& rock) const {
    using Rocks = SignatureAnalyzer::Rocks;
    const Rocks here = analyzer_.rocksHere();
    rock.v5 = here == Rocks::Own || (here == Rocks::Either && RockScans::v5Fits(rock));
}

namespace app_detail {
const DebugCsv ROCK_READINGS_LOG{"rock_readings",
                                 "time,figures,ore,mass,res,res_printed,inst,scu,"
                                 "steady_mass,steady_res,steady_res_printed,steady_inst,steady_scu,"
                                 "range_m,steady_range_m,box_x,box_y,box_w,box_h,note",
                                 ROCK_LOG_MAX_BYTES};
}  // namespace app_detail

// What the reader made of a panel, one line per look, for laying against
// a recording of the same minutes. The figures of this one look sit
// beside what the median over the last five made of them: a misread shows up
// in the first set, and whether the smoothing swallowed it or passed it on
// shows up in the second.
//
// Local time to the millisecond, because a video's file name says when it
// started and nothing finer. Written only while a panel is on screen, so
// flying about with nothing scanned writes nothing.
void Application::logRockReading(const ScanPanel& panel, const RockStats* steady, int rangeMetres,
                                 const std::string& notTaken) {
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
    // ...and for the look's picture in a session recording: whether the view
    // took the figures (rockToView puts them in shownRock_), and why not
    lookRead_.settled = steady == &shownRock_ ? 1 : 0;
    if (steady) {
        lookRead_.hasSteady = true;
        lookRead_.steadyMass = steady->mass;
        lookRead_.steadyResistance = steady->resistance;
        lookRead_.steadyInstability = steady->instability;
        lookRead_.steadyScu = steady->scu;
    }
    lookRead_.notTaken = notTaken;
#endif
    // a long session's worth, then it starts over - and a log with other
    // columns in it starts over too. It is written in a release as well, a
    // line a look while a panel is up: without the cap it grew by about a
    // megabyte an hour of mining.
    static std::ofstream out;
    static bool opened = false;
    if (!opened) {
        opened = true;
        openDebugCsv(out, ROCK_READINGS_LOG);
    }
    if (!out.is_open()) return;

    auto colour = [](const RockStats& r) {
        return r.resistance < 0 ? "" : (r.resistanceAdjusted ? "colour" : "white");
    };

    const RockStats& read = panel.stats;
    char line[512];
    std::snprintf(line, sizeof(line), "%s,%d,%s,%.0f,%.0f,%s,%.2f,%.2f,",
                  clockMillis("%Y-%m-%d %H:%M:%S").c_str(), panel.figuresRead, csvQuoted(read.ore).c_str(), read.mass,
                  read.resistance, colour(read), read.instability, read.scu);
    out << line;
    if (steady) {
        std::snprintf(line, sizeof(line), "%.0f,%.0f,%s,%.2f,%.2f,", steady->mass,
                      steady->resistance, colour(*steady), steady->instability, steady->scu);
        out << line;
    } else {
        out << ",,,,,";
    }
    out << rangeMetres << "," << (steady ? std::to_string((int)std::lround(steady->distance)) : std::string()) << ",";
    out << panel.box.x << "," << panel.box.y << "," << panel.box.width << ","
        << panel.box.height << ","
        << csvQuoted(notTaken.empty() ? panel.note : "not taken: " + notTaken + "; " + panel.note) << std::endl;
}

// The middle of the gauge's recent readings: the figure a flash or a
// misread numeral put there once does not move it - and none until three
// looks read one (shownLaserRange), or a rock's first figure, misread, is
// the one shown.
float Application::laserRange(std::chrono::steady_clock::time_point now) const {
    std::vector<int> recent;
    for (const auto& r : rangeReadings_) {
        if (now - r.first <= std::chrono::seconds(RANGE_KEPT_SECONDS)) recent.push_back(r.second);
    }
    return (float)shownLaserRange(recent);
}

void Application::rockToView(RockStats& rock, std::chrono::steady_clock::time_point look) {
    // a look of this rock without its SCU keeps the one on view - and so does
    // the caller's rock, for the composition's kg per SCU
    if (shownRock_.mass > 0) RockScans::keepScu(shownRock_, rock);
    // another rock: the range read at the last one is not this one's
    if (shownRock_.mass > 0 && RockScans::anotherRock(shownRock_, rock)) {
        while (!rangeReadings_.empty() && rangeReadings_.front().first < look) rangeReadings_.pop_front();
    }
    rock.distance = laserRange(look);
    gui_->updateRock(rock);
    shownRock_ = rock;
}

// The glance at the last 5.0 panel's place: its label column at its size in
// a few hundred pixels about it (glanceAtFiveSpot), a capture of that part
// alone. -1 where the game's picture cannot be had.
static double glanceAtFivePlace(ScreenCapture& capture, const FiveSpot& spot) {
    auto viewport = ScreenCapture::gameViewport();
    if (!viewport) return -1;
    const cv::Rect window = fiveGlanceWindow(spot, cv::Size(viewport->width, viewport->height));
    if (window.width <= 20 || window.height <= 20) return -1;
    const cv::Mat piece = capture.captureRegion(regionOf(window + viewport->tl()));
    setPanelToneMapped(capture.lastSource() == ScreenCapture::Source::DxgiHdr);
    return glanceAtFiveSpot(spot, piece, viewport->height);
}

// Every look at the screen for a rock, read or not, with what it cost and
// when it came. rock_readings.csv holds only the looks that read something,
// and what makes a rock come in late is the looks in between.
static void logRockLook(double lookMs, double sinceLastMs, int waitMs, bool panelUp, bool quick, int misses,
                        double glance, const ScanPanel& panel, const LaserRangeLook& range, double cpuMs) {
#ifndef BEDROCK_DEV_TOOLS
    // The notes in this log say in words how the reader works. A release
    // keeps the figures of a scan (scan_log.csv) and not this.
    (void)lookMs; (void)sinceLastMs; (void)waitMs; (void)panelUp; (void)quick; (void)misses; (void)glance; (void)panel;
    (void)range; (void)cpuMs;
    return;
#endif
    static std::ofstream out;
    static bool opened = false;
    if (!opened) {
        opened = true;
        // a long session's worth, then it starts over - and a log with other
        // columns in it starts over too
        static constexpr DebugCsv LOG{
            "rock_looks",
            "time,look_ms,since_last_ms,wait_ms,panel_up,quick,misses,found,figures,labels_x,labels_y,scale,ink,glance,"
            "range_m,note,range_note,cpu_ms",
            ROCK_LOG_MAX_BYTES};
        openDebugCsv(out, LOG);
    }
    if (!out.is_open()) return;
    const std::string note = csvSafe(panel.note, 110);
    const std::string rangeNote = csvSafe(range.note, 160);
    char line[220];
    std::snprintf(line, sizeof(line), "%s,%.0f,%.0f,%d,%d,%d,%d,%d,%d,%d,%d,%.3f,%d,%.2f,%d,", clockMillis().c_str(), lookMs,
                  (std::min)(sinceLastMs, 99999.0), waitMs, panelUp ? 1 : 0, quick ? 1 : 0, misses, panel.found ? 1 : 0,
                  panel.figuresRead, panel.labels.x, panel.labels.y, panel.labelScale, panel.ink, glance, range.metres);
    // (the process's CPU over the look, every thread: what the machine paid)
    out << line << '"' << note << "\",\"" << rangeNote << "\"," << (long)std::lround(cpuMs) << std::endl;
}

// The ship the log names mines - or no ship is named yet, which says nothing
// either way. The four Bedrock reads, and whatever else carries a mining
// head: its scan panel comes up there too, even where the view cannot read
// its HUD yet. Standing beside the ship, or in one of a MOLE's turrets, the
// ship is still the one last boarded. Out of a ship's seat the panel is
// looked for whatever ship that was (panelsWanted): the next one may be
// boarded without the log saying so.
bool Application::shipCanMine() const {
    return panelsWanted(seatShip(), seated());
}

// The rock in front of the ship, if the game is showing its figures: this
// is what makes the window switch to the rock view.
//
// On its own clock, and a slow one. The panel slides with the rock, so the
// search has to cover the whole viewport (5120x1440 on a 32:9 screen)
// where the signature reader only ever looks at a few hundred pixels. Once
// every second and a half is cheap enough not to be felt, and a glance at
// the place the last panel stood goes with every scan, so that a rock is
// not waited for.
void Application::lookForRock() {
    rockLookAgain_ = false;
    if (!gui_) return;
    const auto now = std::chrono::steady_clock::now();
    const double cpuAtStart = processCpuMs();
    // A list reading come back is taken before the look; where it was the
    // first of two for the rock on view, the look comes now and the second
    // reading starts off it
    const bool listAgain = collectRockContents();
    // ...and where the plain tally decides, the rows read for the look before (fiveListLook)
    if (fiveTallyDecides()) takeFiveListLook();
    // While a panel is up its figures settle over several looks, so it is
    // looked at twice as often then; with none on screen, every second and a
    // half is enough to notice one come up. A panel whose labels are up and
    // whose figures are not - the zeros while the scan runs, or a look caught
    // while the HUD swayed - is looked at again on the next scan: a rock's
    // figures can stand for only two seconds after four of zeros, and the
    // regular looks can miss them altogether.
    // A panel the face reader read counts as up too: in the MOLE's turrets
    // that is the only reader of the figures, and at a look every second and
    // a half the rock comes in late and goes out late.
    const bool panelUp = rockHold_.misses() < 4 &&
                         (rockSteadier_.looks() > 0 || fiveSteadier_.looks() > 0 || !rockReadings_.empty());
    // Only where a rock panel can come up: in a ship that mines, or before the
    // log has named a ship at all. A full look with nothing on screen costs
    // 216 ms of the whole viewport every second and a half - for nothing in a
    // ship that cannot mine: none in its seat, none out of it after a quiet
    // minute unless Game Telemetry says on foot (panelSearchLooks).
    if (!panelUp && !(shipCanMine() && panelSearchLooks(paceScene()))) return;
    // ...three times running at most: labels whose figures cannot be read at
    // all would otherwise be looked at on every scan, and the signatures wait.
    // A 5.0 rock held and not given yet, twelve times: it is given on the
    // next look that agrees, and after the pause that look came 1.6 s after
    // the one before (recording of 23 November 2026, Nyx I)
    const int quickMost = fiveSteadier_.waiting() ? 12 : 3;
    const bool quick = rockLabelsOnly_ && rockQuickLooks_ < quickMost;
    // A panel found whose figures have not settled is looked at again on the
    // very next scan, four times at most: the steadier wants a second look
    // that agrees, and at 700 ms between looks that second look comes 0.9 to
    // 1.0 s after the first.
    const bool settling = rockSettling_ && rockSettlingLooks_ < 4;
    int waitMs = quick || settling || listAgain ? 0 : (panelUp ? 700 : 1500);
    // The glance: between two full looks, with nothing on screen, the place
    // the last panel stood is captured on its own - a few hundred pixels
    // each way - and looked at for that one column at that one size. A few
    // milliseconds; the full look with nothing on screen costs a tenth of a
    // second, which is why it waits a second and a half, and that wait is
    // most of the time to a rock (1.8 s between looks in the median). When
    // the column is there the full look comes now; when that finds nothing
    // the glance rests for three scans, so a cockpit that looks like a
    // column at that spot costs no more than the plain wait.
    double glance = -1;
    if (!panelUp && !quick && now - lastRockLook_ < std::chrono::milliseconds(waitMs)) {
        if (glanceQuiet_ > 0) {
            glanceQuiet_--;
        } else if (fiveSpot_.known) {
            // ...and for a 5.0 panel at the place its labels last stood sure:
            // its values can stand from its first frame (a rock scanned from
            // afar, a piece of one just broken), and a look every second and
            // a half came up to 1.6 s after them
            glance = glanceAtFivePlace(screenCapture_, fiveSpot_);
            if (glance >= FIVE_GLANCE_BAR) {
                waitMs = 0;
                glanceQuiet_ = 3;
            }
        } else if (const PanelSpot spot = lastPanelSpot(); spot.known) {
            if (auto viewport = ScreenCapture::gameViewport()) {
                const cv::Rect window = panelSpotWindow(spot, cv::Size(viewport->width, viewport->height));
                if (window.width > 20 && window.height > 20) {
                    const cv::Mat piece = screenCapture_.captureRegion(regionOf(window + viewport->tl()));
                    setPanelToneMapped(screenCapture_.lastSource() == ScreenCapture::Source::DxgiHdr);
                    glance = glanceAtPanelSpot(spot, piece);
                    if (glance >= glanceBar(spot)) {
                        waitMs = 0;
                        glanceQuiet_ = 3;
                        preferPanelInk(spot.ink);
                    }
                }
            }
        }
    }
    if (now - lastRockLook_ < std::chrono::milliseconds(waitMs)) return;
    const double sinceLastMs = std::chrono::duration<double, std::milli>(now - lastRockLook_).count();
    lastRockLook_ = now;

    auto viewport = ScreenCapture::gameViewport();
    if (!viewport) return;          // the game is not up; leave the view alone

#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
    const auto lookWall = std::chrono::system_clock::now();
    const auto lookGrab = std::chrono::steady_clock::now();
#endif
    const cv::Mat frame = screenCapture_.captureRegion(regionOf(*viewport));
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
    const double lookGrabMs =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - lookGrab).count();
#endif
    if (frame.empty()) return;
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
    // Ctrl+Alt+R: the look's picture as captured - after the HDR tone mapping,
    // before anything reads it - to the session recording, with what the look
    // read once it returns, whichever way it does
    struct LookToRecording {
        Application& app;
        SessionRecorder::Picture picture;
        double captureMs;
        ~LookToRecording() { app.recordLook(std::move(picture), captureMs); }
    } lookToRecording{*this, session_.take("view", frame, lookWall, lookGrab), lookGrabMs};
    lookRead_ = SessionRecorder::Reading();
#endif
    // an HDR desktop comes tone mapped - see readLaserRange, and the Golem's
    // lettering (setPanelToneMapped)
    const bool toneMapped = screenCapture_.lastSource() == ScreenCapture::Source::DxgiHdr;
    setPanelToneMapped(toneMapped);
    // Which game draws the panel, by the live log's header (41002 is 4.10.2,
    // 50000 5.0.0, 0 not read yet: the 4.10 readers)
    {
        const int generation = library_.liveGameVersion() / 10000;
        if (generation != panelGeneration()) {
            setPanelGeneration(generation);
            std::cout << "[rock] panel of game " << (generation > 0 ? std::to_string(generation) : std::string("unknown"))
                      << std::endl;
        }
        // ...and in the Gatac Hyun's lettering, by the ship sat in
        const bool hyun = hyunShip(seatShip());
        if (hyun != panelHyun()) {
            setPanelHyun(hyun);
            std::cout << "[rock] panel of the Hyun: " << (hyun ? "on" : "off") << std::endl;
        }
    }

    if (!rockOcrTried_) {
        rockOcrTried_ = true;
        OCRConfig config;
        rockOcrReady_ = rockOcr_.initialize(config);
        throttlePanelSearch(true);
        loadPanelSpot(cv::Size(viewport->width, viewport->height));
        std::cout << "[rock] text reader: " << (rockOcrReady_ ? "on" : "off - no tessdata beside the exe; "
                     "the figures are read by their shapes, the ore's name is not read") << std::endl;
    }
    // NOT a condition for looking. The shapes read the panel's figures on
    // their own; Tesseract only names the ore and backs the figures up where
    // it is there, and an engine that did not start answers every question
    // with nothing. Packages carry no tessdata: returning here without one
    // blinds the rock view for every download while it still works beside a
    // build tree that has one.
    // ...and the second reader behind the shapes, for a HUD whose numerals
    // they were not cut for - the MOLE's turret (see readPanelByLines)
    // (a 5.0 game's panel with the 5.0 model, fiveLines_)
    ScanPanel panel = readScanPanel(frame, rockOcr_, &glyphReader_, &textLines_, fiveReader());
    // A 5.0 panel's looks go to the FiveSteadier as well. A look sure of the
    // three figures on its own is taken as before; one that is not takes the
    // rock the steadier has settled over the looks of it so far, and the
    // checks below hold it as they hold any look (LookCheck, anotherRock).
    // The steadier reads by line the rows of the panel the rock still needs.
    if (panel.labelGlyph == FIVE_PANEL) {
        RockStats settled;
        fiveSteadier_.readRowsWith(fiveReader());
        // ...and each row where its label stands as well, whatever the glyphs
        // found there: on the seven bench sets 3 more rocks of 138, none wrong
        // (NOTES_five_glyph, round 5)
        fiveSteadier_.readByLabel(true);
        // ...and gives a rock only on independent evidence: the cuts of one row
        // are one voice (FiveSteadier::add, NOTES_five_glyph round 10)
        fiveSteadier_.twoVoices(true);
        bool steady = fiveSteadier_.add(lastFiveLook(), settled);
        // Where the tally decides (fiveTallyDecides): the plain tally of the look's reads gives the rock in the
        // steadier's place (FiveTally.h), as the rock's figures as mined (FiveAsMined.h), and a look sure on its own
        // is taken only as the tally gives it
        if (fiveTallyDecides()) {
            const FiveReads reads = fiveReadsOf(fiveSteadier_.lastLook(), true);
            steady = fiveTally_.add(reads, settled);
            fiveAsMined_.add(reads, steady, settled);
            panel.found = false;
            fiveListLook(frame.rows, steady ? settled.mass : 0.0f);   // (its list: the rule of the tally's stretch)
        }
        noteFiveLookForList(frame.rows);   // (the list's looks before the figures: fiveListLinesAlike)
        panel.note += "; " + fiveSteadier_.note();
        // A look seen by colour only below the sure bar (FiveLook::colourBelowBar)
        // is taken only as the steadier gives it, never on its own reading
        const bool byColourBelowBar = lastFiveLook().colourBelowBar;
        if ((!panel.found || byColourBelowBar) && steady) {
            if (TextLineReader* const five = fiveReader(); five && panel.oreRow.area() > 0) {
                settled.ore = oreByLine(frame, panel.oreRow, *five);
            }
            panel.stats = settled;
            panel.found = true;
            panel.figuresRead = 3 + (settled.ore.empty() ? 0 : 1);
            panel.note += "; taken settled";
        }
        // ...and not given it is taken for nothing; where the ink saw no
        // column either it is no panel for the rest of the look (a miss, as
        // before), where the ink's stood elsewhere the panel is seen, as before
        if (byColourBelowBar && !steady) {
            panel.found = false;
            if (!lastFiveLook().inkElsewhere) panel.labels = cv::Point(-1, -1);
        }
    }
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
    noteLookPanel(panel);
#endif
    if (panel.found || panel.labels.x >= 0) lastRockPanel_ = std::chrono::steady_clock::now();
    // The app's own picture of the panel, for a bug report: one per rock, and
    // one of a panel seen and not read (PanelKeep.h)
    keepPanelPicture(frame, panel, toneMapped, now);
    if (panel.found) keepPanelSpot(cv::Size(viewport->width, viewport->height));
    // The panel's own ship, where the log has the player in no seat
    if (const char* id = panelShip_.look(panel.found && panel.labels.x >= 0 ? panel.labelGlyph : 0,
                                         seated())) {
        if (const MiningShip* ship = shipById(id)) gui_->shipSeenOnHud(*ship);
        std::cout << "\n[rock] the panels are a " << id << "'s and the log has no seat: that fit" << std::endl;
    }
    readLoadoutOnHud(frame, panel);
    // (a look at a rock the 5.0 steadier holds whose panel it saw, weakly or
    // under the sure bar, counts as one that found the labels while no rock is
    // on view: fiveHeldLookAgain)
    const bool heldAgain = fiveHeldLookAgain(panel, lastFiveLook(), fiveSteadier_.waiting(), rockSeen_);
    rockLabelsOnly_ = (!panel.found && panel.labels.x >= 0) || heldAgain;
    rockQuickLooks_ = quick ? rockQuickLooks_ + 1 : 0;
    rockSettlingLooks_ = settling ? rockSettlingLooks_ + 1 : 0;
    rockSettling_ = false;
    // A 5.0 panel whose rock is not given yet is looked at again at once:
    // the scan round ends with this look (processScanWithGUI), and the next
    // look does not wait for the signature's scan (fivePanelWaits)
    rockLookAgain_ = rockLabelsOnly_ && rockQuickLooks_ < quickMost && (fivePanelWaits(panel) || heldAgain);
    // ...and its place kept for the glance (fiveSpotOf)
    if (const FiveSpot spot = fiveSpotOf(panel); spot.known) fiveSpot_ = spot;
    if (panel.found) glanceQuiet_ = 0;
    // The laser's range, off the gauge the panel's labels place: on every
    // look that found them, whether or not its figures were read, and kept
    // for the rock on view - see laserRange. A 5.0 panel is the same for
    // every ship: the log's seat and ship say whose gauge it places.
    const char* gaugeShip =
        panel.labelGlyph == FIVE_PANEL ? gaugeShipOf(seatShip(), seated()) : nullptr;
    const LaserRangeLook range =
        panel.labels.x >= 0 ? readLaserRange(frame, panel, toneMapped, &textLines_, gaugeShip) : LaserRangeLook();
    if (range.metres > 0) {
        rangeReadings_.emplace_back(now, range.metres);
        while (rangeReadings_.size() > 5) rangeReadings_.pop_front();
    }
    logRockLook(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - now).count(), sinceLastMs,
                waitMs, panelUp, quick, rockHold_.misses(), glance, panel, range, processCpuMs() - cpuAtStart);

    // The shape reader's looks go to the steadier, which says when the
    // figures are settled; until then the view keeps what it had
    if (panel.found && !panel.figures[0].likeness.empty()) {
        rockHold_.read();
        rockReadings_.clear();
        RockStats rock;
        const bool settled = rockSteadier_.add(panel, rock);
        rockModelFor(rock);
        // ...and settled figures that cannot be the rock's are waited past
        // the same way: the scan finishes, or the misread goes. The volume
        // the panel shows is asked too where it did not fit the mass: a mass
        // read short (ScanPanel::volumeShown)
        const std::string why = settled ? rockCheck_.notTaken(rock, panel.volumeShown) : std::string();
        rockSettling_ = !settled || !why.empty();
        if (rockSettling_) {
            logRockReading(panel, nullptr, range.metres, why);
            // A panel that will not settle for twelve seconds is not the
            // rock the view shows any more
            if (++rockUnsettled_ >= 16) {
                rockUnsettled_ = 0;
                if (rockSeen_) {
                    rockSeen_ = false;
                    std::cout << "\n[rock] gone" << std::endl;
                }
                clearRockView();
                shownRock_ = {};
                rangeReadings_.clear();
            }
            return;
        }
        rockUnsettled_ = 0;
        loadoutCheckForRock(rock.mass);
        rockToView(rock, now);
        logRockReading(panel, &shownRock_, range.metres);
        noteRockScan(panel.stats, frame.rows, panel.labels.x >= 0 ? (float)panel.labelScale : 0.0f);
        readContentsOnHud(frame, panel, rock);
        if (!rockSeen_) {
            rockSeen_ = true;
            std::cout << "\n[rock] " << (int)rock.mass << " kg, " << (int)rock.resistance
                      << " % resistance, instability " << rock.instability
                      << (rock.ore.empty() ? "" : "  - " + rock.ore) << std::endl;
        }
        return;
    }

    // The mass is the one figure nothing works without, so it is the test for
    // "this is a panel and it was read" rather than the box alone.
    // A panel that named at least three of its four figures is a panel, mass
    // or no mass on this particular look - see readScanPanel. Anything less
    // is a pair of rules somewhere in the cockpit, and taking that for a
    // panel leaves the view stuck on a rock that is no longer in front of the
    // ship.
    if (panel.found && panel.figuresRead >= 3) {
        rockHold_.read();
        // A panel the face reader read and the shapes did not see at all is
        // the one picture worth keeping: the shapes are what the app is fast
        // with, and the only way to find out why they miss the MOLE's pilot
        // seat is to look at a frame where they did. Two a session, and only
        // in a build with the rock view on.
        if (panel.labels.x < 0 && rockMissShots_ < 2) {
            rockMissShots_++;
            std::error_code ec;
            std::filesystem::create_directories(dataPath("debug"), ec);
            cv::imwrite(dataPath("debug/panel_miss_" + std::to_string(rockMissShots_) + ".png"), frame);
            std::cout << "[rock] kept a picture of the panel the shapes missed: debug/panel_miss_"
                      << rockMissShots_ << ".png" << std::endl;
        }
        // A look whose figures cannot be the rock's stays out of the five:
        // the game's first picture of a rock it has not finished scanning -
        // looked at again on the next scan, the figures follow in a moment -
        // or a misread. One that names no ore is told by the ore the looks
        // before it named. Twelve seconds of nothing else, and the rock on
        // view is not the one in front of the ship any more.
        {
            RockStats probe = panel.stats;
            if (probe.ore.empty() && !rockReadings_.empty()) probe.ore = steadyRock(rockReadings_).ore;
            rockModelFor(probe);
            const std::string why = rockCheck_.notTaken(probe);
            if (!why.empty()) {
                logRockReading(panel, nullptr, range.metres, why);
                rockSettling_ = true;
                if (++rockUnsettled_ >= 16) {
                    rockUnsettled_ = 0;
                    if (rockSeen_) {
                        rockSeen_ = false;
                        std::cout << "\n[rock] gone" << std::endl;
                    }
                    clearRockView();
                    shownRock_ = {};
                    rangeReadings_.clear();
                }
                return;
            }
            rockUnsettled_ = 0;
        }
        // A mass the view's with a numeral more, less or other - what the
        // second reader makes of the pilot seat's fringed figures now and
        // then - waits for a second look that reads it the same
        // (RockScans::MassCheck)
        if (shownRock_.mass > 0 && !massCheck_.takes(shownRock_, panel.stats)) {
            logRockReading(panel, nullptr, range.metres, "a numeral off the mass on view, once");
            return;
        }
        // Another rock's look starts the window again rather than average
        // two rocks: its mass off by more than a misread, and another figure
        // with it (RockScans::anotherRock)
        if (!rockReadings_.empty() && RockScans::anotherRock(steadyRock(rockReadings_), panel.stats)) {
            rockReadings_.clear();
        }
        rockReadings_.push_back(panel.stats);
        while (rockReadings_.size() > 5) rockReadings_.pop_front();

        RockStats rock = steadyRock(rockReadings_);
        rockModelFor(rock);
        // ...but the view needs a mass to say anything at all, so it waits
        // for one rather than showing a rock with no figures on it.
        if (rock.mass <= 0) {
            logRockReading(panel, &rock, range.metres);
            return;
        }
        // The distance is not in the panel: it comes off the LASER RANGE
        // gauge beside it, where that is read - see laserRange
        loadoutCheckForRock(rock.mass);
        rockToView(rock, now);
        logRockReading(panel, &shownRock_, range.metres);
        noteRockScan(panel.stats, frame.rows, panel.labels.x >= 0 ? (float)panel.labelScale : 0.0f);
        readContentsOnHud(frame, panel, rock);
        if (!rockSeen_) {
            rockSeen_ = true;
            std::cout << "\n[rock] " << (int)rock.mass << " kg, "
                      << (int)rock.resistance << " % resistance, instability "
                      << rock.instability
                      << (rock.ore.empty() ? "" : "  - " + rock.ore) << std::endl;
        }
        return;
    }

    // A panel seen but not read well enough to count is logged all the same:
    // those are exactly the looks where the reader is losing the rock.
    if (panel.found) logRockReading(panel, nullptr, range.metres);

    // A look that found the panel's labels and read none of its figures is
    // not a miss: the panel is still on screen. In the MOLE's turrets the
    // face reader reads the figures in one look of ten or fewer, and counted
    // as misses those looks would send the view back to the signatures
    // between two readings.
    if (panel.labels.x >= 0) {
        rockHold_.seen();
        // ...unless its mass - white on every HUD, and read here - says
        // another rock is in front of the ship than the one on view, twice
        // running. While its laser is on the Golem prints a rock's
        // resistance and instability in red over its labels, which nothing
        // reads, so the rock looked at before would otherwise stay on view
        // for the next one.
        if (rockSeen_ && shownRock_.mass > 0 && panel.figures[0].placed) {
            const std::string& text = panel.figures[0].text;
            const bool digits = !text.empty() && text.size() <= 7 &&
                                std::all_of(text.begin(), text.end(), [](char c) { return c >= '0' && c <= '9'; });
            const float mass = digits ? (float)std::atof(text.c_str()) : 0.0f;
            if (mass > 0 && RockScans::massFarOff(shownRock_.mass, mass)) {
                if (otherMass_ > 0 && std::fabs(mass - otherMass_) <= otherMass_ * 0.05f) {
                    otherLooks_++;
                } else {
                    otherMass_ = mass;
                    otherLooks_ = 1;
                }
                if (otherLooks_ >= 2) {
                    rockSeen_ = false;
                    std::cout << "\n[rock] another rock (" << (int)mass << " kg) whose figures cannot be read"
                              << std::endl;
                    rockReadings_.clear();
                    rockSteadier_.clear();
                    fiveSteadier_.clear();
                    fiveTally_.clear();
                    fiveAsMined_.clear();
                    rockUnsettled_ = 0;
                    shownRock_ = {};
                    otherMass_ = 0;
                    otherLooks_ = 0;
                    rangeReadings_.clear();
                    clearRockView();
                }
            } else {
                otherMass_ = 0;
                otherLooks_ = 0;
            }
        }
        // A look that reads the gauge and none of the figures moves the
        // range on view all the same
        if (rockSeen_ && shownRock_.mass > 0 && otherLooks_ == 0 && range.metres > 0) {
            const float metres = laserRange(now);
            if (std::fabs(metres - shownRock_.distance) >= 0.5f) {
                shownRock_.distance = metres;
                gui_->updateRock(shownRock_);
            }
        }
        // The list under the labels is the rock's on view all the same, and
        // is read on these looks too: the Golem's figures stand in red for
        // as long as its laser is on, and for three Golem rocks tested not one
        // list came in on the looks that read them. Not while the mass says
        // another rock may be there.
        if (rockSeen_ && shownRock_.mass > 0 && otherLooks_ == 0) {
            RockStats shown;
            shown.mass = shownRock_.mass;
            shown.ore = shownRock_.ore;
            shown.scu = shownRock_.scu;
            shown.v5 = shownRock_.v5;
            readContentsOnHud(frame, panel, shown);
        }
        return;
    }

    // Eight misses - twelve seconds - before the view goes back: fewer made
    // the window flick between the two layouts whenever a reading was
    // missed. Nobody scans a new rock inside twelve seconds, and a layout
    // that changes under the eye is worse than one that is late. A signature
    // read after a miss takes it back sooner - see RockViewHold.
    // Past the eighth, a look the 5.0 steadier took keeps what it summed
    // (fiveKeptOverMiss), one it took as no look where the sums hold no
    // contrary (fiveKeptOverMissAgreeing)
    if (rockHold_.missed()) {
        if (fiveKeptOverMissAgreeing(panel, fiveSteadier_, rockHold_.misses())) {
            FiveSteadier five = std::move(fiveSteadier_);
            rockGone("");
            fiveSteadier_ = std::move(five);
        } else {
            rockGone("");
        }
    }
}

// The cut is written here, on the scan's own thread, once a rock at most: a
// PNG of the panel alone. The frame is tone mapped where the desktop is HDR.
// Nothing read depends on it.
void Application::keepPanelPicture(const cv::Mat& frame, const ScanPanel& panel, bool toneMapped,
                                   std::chrono::steady_clock::time_point now) {
    const PanelKeep::Kept kept =
        panelKeep_.look(panel, frame.size(), std::chrono::duration<double>(now.time_since_epoch()).count());
    if (kept == PanelKeep::Kept::None) return;
    PanelKeep::About about;
    about.channel = library_.channel();
    about.ship = shipLabel_;
    about.seated = seated();
    about.toneMapped = toneMapped;
    std::string name;
    if (panelKeep_.write(dataPath("debug"), frame, panel, kept, about, &name)) {
        std::cout << "[rock] kept a picture of the panel" << (kept == PanelKeep::Kept::Unread ? " it could not read" : "")
                  << ": debug/" << name << ".png" << std::endl;
    }
}

// The rock is off the screen: the view goes back to the signatures, and
// what was read of the rock goes with it
void Application::rockGone(const char* why) {
    if (rockSeen_) {
        rockSeen_ = false;
        std::cout << "\n[rock] gone" << why << std::endl;
    }
    rockReadings_.clear();
    rockSteadier_.clear();
    fiveSteadier_.clear();
    rockUnsettled_ = 0;
    rangeReadings_.clear();
    clearRockView();
    shownRock_ = {};
    rockHold_.gone();
}

}  // namespace SCMiner
