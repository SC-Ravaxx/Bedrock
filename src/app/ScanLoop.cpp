// The live scan's round (processScanWithGUI): capture, find, read and show a
// signature, the second reader's looks, and logScan's line in debug/scan_log.csv.
#include "AppInternal.h"

namespace SCMiner {

namespace {

// Appends one line per live scan to debug/scan_log.csv. The image ring
// buffer only holds the last 40 captures, so this log is the durable
// record of what was read, and why it was shown or held back.
void logScan(int slot, const std::string& result, int value,
             double confidence, int agreement) {
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
    g_recResult = result;
    g_recValue = value;
#endif
    std::error_code ec;
    std::filesystem::create_directories(dataPath("debug"), ec);
    if (ec) return;

    // One line per scan adds up to megabytes a day, so the log rotates:
    // over the cap it becomes scan_log.old.csv and a fresh one starts.
    // Checked every 500 lines, not on every one.
    static int lines = 0;
    if (lines++ % 500 == 0) {
        std::error_code sec;
        const auto size = std::filesystem::file_size(dataPath("debug/scan_log.csv"), sec);
        if (!sec && size > SCAN_LOG_MAX_BYTES) {
            std::filesystem::remove(dataPath("debug/scan_log.old.csv"), sec);
            std::filesystem::rename(dataPath("debug/scan_log.csv"), dataPath("debug/scan_log.old.csv"), sec);
        }
    }

    static const char* const LOG_HEADER =
        "time,slot,result,value,confidence,agreement,scan_ms,capture_ms,record_ms,track_ms,"
        "locate_ms,pin_slid,interval_ms,found,best_pin,off_x,off_y,outside,second,second_ms,ship,font,place";
    bool writeHeader = !std::filesystem::exists(dataPath("debug/scan_log.csv"), ec);
    // A log from an older build has fewer columns. Appending to it would
    // leave both halves unreadable, so it is put aside once and started over.
    if (!writeHeader) {
        static bool headerChecked = false;
        if (!headerChecked) {
            headerChecked = true;
            std::string first;
            std::ifstream old(dataPath("debug/scan_log.csv"));
            if (old.is_open() && std::getline(old, first)) {
                if (!first.empty() && first.back() == 13) first.pop_back();
                if (first != LOG_HEADER) {
                    old.close();
                    std::error_code rec;
                    std::filesystem::remove(dataPath("debug/scan_log.old.csv"), rec);
                    std::filesystem::rename(dataPath("debug/scan_log.csv"),
                                            dataPath("debug/scan_log.old.csv"), rec);
                    writeHeader = !rec;
                }
            }
        }
    }
    std::ofstream log(dataPath("debug/scan_log.csv"), std::ios::app);
    if (!log.is_open()) return;

    if (writeHeader) {
        log << LOG_HEADER << "\n";
    }

    auto now = std::chrono::system_clock::now();
    auto time_t = std::chrono::system_clock::to_time_t(now);
    struct tm timeinfo;
    localtime_s(&timeinfo, &time_t);
    char timeStr[16];
    strftime(timeStr, sizeof(timeStr), "%H:%M:%S", &timeinfo);

    log << timeStr << "," << slot << "," << result << "," << value << ","
        << static_cast<int>(confidence) << "," << agreement << ","
        << static_cast<int>(g_scanMs) << "," << static_cast<int>(g_captureMs) << ","
        << static_cast<int>(g_recordMs) << "," << static_cast<int>(g_trackMs) << ","
        << static_cast<int>(g_locateMs) << "," << (g_pinSlid ? 1 : 0) << ","
        << static_cast<int>(g_intervalMs) << "," << g_found << "," << g_bestPin << ",";
    // Blank rather than 0 where there was no marker: a zero offset is a
    // marker dead centre, which is the opposite of not having one.
    if (g_havePos) log << g_offX << "," << g_offY << "," << g_outside;
    else log << ",,";
    log << "," << g_line << "," << static_cast<int>(g_lineMs);
    log << "," << g_ship << "," << g_font << "," << g_place;
#ifdef BEDROCK_DEV_TOOLS
    // the recording's frame on show, while one is replayed (SCMINER_REPLAY)
    if (ScreenCapture::replayFrame() >= 0) log << "," << ScreenCapture::replayFrame();
#endif
    log << "\n";

    // Anything but a blank screen counts as the player being at work,
    // and puts the scan back to full speed on the very next round.
    if (result != "no-read") g_lastFind = std::chrono::steady_clock::now();
}
}  // namespace

// Whether the second reader has already looked at this row and found no
// signature in it, lately. The HUD sways a pixel or two and the row is cut
// a little differently every scan, so "the same row" is one about the same
// place and about the same width.
bool Application::lineLookedAt(const cv::Rect& where) {
    const auto now = std::chrono::steady_clock::now();
    for (size_t i = lineLooked_.size(); i-- > 0;) {
        if (std::chrono::duration<double>(now - lineLooked_[i].when).count() > LINE_LOOK_AGAIN_S) {
            lineLooked_.erase(lineLooked_.begin() + (std::ptrdiff_t)i);
        }
    }
    for (const LineLooked& seen : lineLooked_) {
        const int slackX = (std::max)(6, where.width / 3);
        const int slackY = (std::max)(4, where.height / 2);
        if (std::abs(seen.where.x - where.x) <= slackX && std::abs(seen.where.y - where.y) <= slackY &&
            std::abs(seen.where.width - where.width) <= slackX) {
            return true;
        }
    }
    return false;
}

void Application::rememberLineLook(const cv::Rect& where) {
    lineLooked_.push_back({where, std::chrono::steady_clock::now()});
    while (lineLooked_.size() > LINE_LOOKED_MOST) lineLooked_.erase(lineLooked_.begin());
}

void Application::processScanWithGUI() {
    // Messages are pumped between the candidates below, so a click on SCAN
    // or a hotkey can arrive while a scan runs - it must not start another
    // one inside this one
    if (inScan_) return;
    struct ScanGuard { bool& flag; ~ScanGuard() { flag = false; } } scanGuard{inScan_};
    inScan_ = true;
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
    // Ctrl+Alt+R: the scan's search crop goes to the session recording once
    // the scan has read it, whichever way it returns
    struct AimToRecording {
        Application& app;
        ~AimToRecording() { app.recordAim(); }
    } aimToRecording{*this};
    aimPicture_ = SessionRecorder::Picture();
    g_recResult.clear();
    g_recValue = -1;
#endif

    lookForRock();

    // Clocked from here to the log line: a scan slower than the interval is
    // what the player experiences as a slow reading. The stages start at
    // zero because not every scan runs all of them, and carrying the last
    // scan's figure into a stage that never ran is how a log starts lying.
    const auto scanStart = std::chrono::steady_clock::now();
    g_captureMs = g_recordMs = g_trackMs = g_locateMs = 0.0;
    g_havePos = false;
    g_offX = g_offY = g_outside = 0;
    g_pinSlid = false;
    g_found = 0;
    g_bestPin = 0;
    g_font = "";
    auto msSince = [](std::chrono::steady_clock::time_point t) {
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
    };
    struct ScanClock {
        std::chrono::steady_clock::time_point start;
        ~ScanClock() {
            g_scanMs = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - start).count();
        }
    } scanClock{scanStart};

    // Debug: print the region once
    static bool showRegionOnce = true;
    if (showRegionOnce) {
        std::cout << "\n[Scan region: x=" << signatureRegion_.x << " y=" << signatureRegion_.y
                  << " w=" << signatureRegion_.width << " h=" << signatureRegion_.height << "]" << std::endl;
        showRegionOnce = false;
    }

    std::cout << "." << std::flush;  // scan heartbeat

    static int debugCounter = 0;
    static int unreadCounter = 0;
    // Recent readings, for the consistency window below - each with the
    // moment it was read, because six readings are not a length of time: a
    // scan that finds nothing puts nothing in the window, so through a quiet
    // stretch the six slots can span ten minutes.
    //
    // In a replayed scan log of ~3,600 readings, a confirmed reading found its
    // partner one second old half the time, and five seconds old at the 95th
    // percentile. The exceptions are the cockpit's own furniture. "111,000" is
    // the mining gauge - "0.00 SCU/S" with the gauge arc for a pin, named in
    // goodEnough above - and "10,110" is the MOLE's right-hand display, whose
    // thin tick marks read as ones and zeroes beside an icon that passes for a
    // pin at 81 %. Both are table values, so two agreeing readings are enough
    // to show them; both turn up once a minute or so, far outside the aim box,
    // at 62-81 %. One of eleven 111,000s there was confirmed by a reading 32
    // seconds older.
    //
    // 20 seconds is the bar. In that log every confirmed reading whose partner
    // was older - and which was not read again a moment later anyway - was one
    // of these phantoms, bar a 7,200 whose two readings were 19 and 16 seconds
    // apart. A real marker sits on a rock the player is looking at; it comes
    // back in the same breath, not in the next minute.
    static constexpr int RECENT_SLOTS = 6;
    static constexpr double RECENT_SECONDS = 20.0;
    // `alone` marks a value only the second reader saw. The fragment rule
    // below may not lean on such a value: where that reader takes the pin
    // for a leading figure, every correct reading afterwards looks like a
    // fragment of its mistake and is rewritten into it - a 26,800 then
    // holds the display for twenty seconds over a marker that says 6,800.
    // `voice` says which reader read it on that look (see heardEnough)
    struct RecentRead {
        int value = 0;
        std::chrono::steady_clock::time_point when{};
        bool alone = false;
        SignatureVoice voice;
    };
    static RecentRead recentReads[RECENT_SLOTS];
    static int recentPos = 0;

    // Hide the overlay before capturing (its frame would end up in the image!)
    // Only when it is actually up: in live mode it goes once and stays gone,
    // and waiting 50 ms on every scan for a window long gone costs a sixth of
    // the median scan on a 5120x1440 screen.
    if (overlayHwnd_ && IsWindowVisible(overlayHwnd_)) {
        ShowWindow(overlayHwnd_, SW_HIDE);
        Sleep(50);
    }

    // The game may have appeared, moved to another monitor or changed size
    // since the last scan: an automatic box follows it, and the reader's
    // scale follows the picture
    if (refreshAutoAim(false)) updateOverlayPosition();
    refreshHudScale();
    if (snapshotPending_) {
        snapshotPending_ = false;
        saveSnapshot();
    }

    auto labelCandidates = captureSignatureCandidates(SCAN_CANDIDATES);
    g_found = static_cast<int>(labelCandidates.size());
    g_scanMs = msSince(scanStart);
    // The capture path is only known once something was captured; the
    // settings are written out here too, so debug/ carries them from the
    // first scan on, not only from the first orderly exit
    static bool sessionNoted = false;
    if (!sessionNoted) {
        sessionNoted = true;
        saveRegionConfig();
        writeSessionInfo();
    }


    // Show the overlay again outside of live mode
    if (overlayHwnd_ && !liveModeActive_) {
        ShowWindow(overlayHwnd_, SW_SHOW);
    }

    if (labelCandidates.empty()) {
        std::cout << "[no capture]" << std::flush;
        return;
    }

    // Debug: rolling buffer of the last 40 captures. The image is saved after
    // the candidate loop so it shows the capture the reading came from, not
    // whichever candidate happened to be first.
    const int debugSlot = debugCounter % 40;
    debugCounter++;

    // Try the candidates in order and keep the first one that reads as a real
    // table value. This is what makes tracking self-correcting: locking onto
    // some other warm HUD element simply yields no valid signature, so the
    // scan moves on to the next candidate.
    std::optional<int> recognizedValue;
    double confidence = 0.0;
    int agreement = 0;
    cv::Rect takenFrom = labelCandidates.front().screenRect;
    bool exactValue = false;
    bool fromGlyphs = false;
    bool repairedRead = false;
    // The template reader read a value the table does not know, and read it
    // cleanly: no hesitant glyph resolved, no pin slid into place. See the
    // read count below - this is what lets such a value be shown at all.
    bool cleanUnknown = false;
    double winningPin = 0.0;        // the pin beside the winning row, 0..1
    bool winningSeparator = false;  // its thousands comma was seen
    cv::Rect winningPlate;   // where the plate sat inside the winning crop
    int ocrTries = 0;
    cv::Mat winningImage = labelCandidates.front().image;


    // A hinted read that comes back weak gets one pass with the hint dropped
    // - but only for the candidates nearest the aim, where the marker is.
    // See GlyphReader::read; the pass costs as much as the first one.
    int secondChancesLeft = SECOND_CHANCE_CANDIDATES;
    // The second reader: how many candidates it may still read on its own
    // this scan, and what it said (for the scan log).
    // A line costs it 110-180 ms of processor time (one thread to six), and
    // away from the rocks the HUD offers pinned rows that are no marker on
    // most scans - "UNKNOWN", "TARGET", "70m/s" - which it would read twice
    // a scan, three scans a second: a core of the game's, for nothing. So
    // once nothing at all has been found for a while, the rows it has looked
    // at lately rest on every scan, and it reads one row a scan at most, a
    // new one: a marker just come into view is still read at once, and
    // another new row waits a scan.
    // From its first reading on - which counts as a find - it reads on
    // every scan again, as many rows as before.
    const bool linesIdle =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - g_lastFind).count() > LINE_IDLE_AFTER_S;
    int linesLeft = linesIdle ? LINE_IDLE_ROWS : TextLineReader::FALLBACK_CANDIDATES;
    auto lineKnown = [this](int v) { return analyzer_.explainsExactly(v); };
    g_line = "";
    g_lineMs = 0.0;
    // Both readers read this value off the same row: evidence enough for
    // a single frame, even where the glyph reader alone would have had to
    // repeat itself (172 of 172 such values right on the labelled frames)
    bool bothAgreed = false;
    // ...and who read the value this look settles on, for the window
    SignatureVoice voiceNow;
    // The marker-like candidates the glyph reader could not read, for the
    // second reader to try once the glyph reader has tried them all - not
    // before, or a row it gives up on would take the place of a later one
    // it reads cleanly
    struct LineTry {
        const LabelCandidate* candidate;
        GlyphReader::Reading reading;
    };
    std::vector<LineTry> lineTries;
    for (const auto& candidate : labelCandidates) {
        // Keep the window alive. A scan with twelve candidates and a
        // Tesseract pass or two held this thread for seconds, and every
        // message in that time - a drag of the title bar above all - waited
        // for it. The callbacks this can fire are deferred or harmless: SCAN
        // only sets a flag, a region edit takes effect with the next capture.
        if (gui_) gui_->processMessages();

        // Template reader first: no OCR involved, and exact whenever the
        // plate and its white digits are intact. Tesseract only gets what
        // the template reader cannot segment.
        // Accepted when every glyph is a fair match and the row as a whole a
        // good one; the live consistency check still demands a second frame
        // unless the weakest glyph is strong.
        // The reader resolves its own hesitations against the signature
        // table, which is narrower than repairing the finished number: it
        // only ever swaps in the digit the classifier nearly chose.
        SCMiner::GlyphReader::Reading glyphReading;
        struct PinNote {   // the best pin of the scan, read or not
            const SCMiner::GlyphReader::Reading& r;
            ~PinNote() { g_bestPin = (std::max)(g_bestPin, static_cast<int>(r.pinScore * 100)); }
        } pinNote{glyphReading};
        auto isSignature = [this](int v) { return analyzer_.isSingleSignature(v); };
        auto isSum = [this](int v) { return analyzer_.isKnownSignature(v); };
        // where the ship is: Nyx I's own rocks read other values
        const std::vector<int> known = analyzer_.knownSignatures();
        if (auto glyphValue = glyphReader_.read(candidate.image, &glyphReading, isSignature, &known, isSum,
                                                candidate.row.area() > 0 ? &candidate.row : nullptr,
                                                secondChancesLeft-- > 0)) {
            std::string glyphName;
            int glyphCluster = 0;
            // A reading that needed a hesitant glyph resolved has to be
            // cleaner than one read outright: in sun glare the digits bloat
            // into lumps that fit several templates, and letting those be
            // repaired turns a blur into a confident wrong number.
            // ...or read cleanly and known to no table (Reading::unknown): a
            // value the table lacks, shown as read once four scans agree,
            // with the nearest table entries beside it - never a repaired
            // neighbour of it.
            // One ore or one field, base times count, on the reader's own
            // bar; anything the table only reaches by adding two things - or
            // not at all - on the strict one (see strictlyGood)
            std::string exactName; int exactCount = 0;
            const bool single = analyzer_.isExactMatch(*glyphValue, exactName, exactCount);
            const bool sum = !single && analyzer_.isKnownSignature(*glyphValue);
            if (GlyphReader::goodEnough(glyphReading) &&
                (single || (sum && GlyphReader::wellPinned(glyphReading)) ||
                 (glyphReading.unknown && GlyphReader::strictlyGood(glyphReading))) &&
                !GlyphReader::ambiguousValue(glyphReading, [this](int v) { return analyzer_.isKnownSignature(v); },
                                             GlyphReader::ambiguityLead())) {
                // The second reader reads the same row. On 230 labelled frames,
                // where both read, they agreed 172 times and were right every
                // time - so an agreed value stands on one frame. Where they
                // differ, TextLineReader::judge says who is heard: the second
                // reader overrules a glyph reader that hesitated over a digit or
                // lost one (Differs) - every wrong value the glyph reader showed
                // was of that kind - and its value is then held to what a repair
                // is held to: shown once later scans repeat it. Against a glyph
                // reader that was sure it is only noted (Doubts): in all four
                // such labelled cases the glyph reader was right.
                // Not asked again while the value it last agreed to stands
                // where it stood.
                const bool agreedHere = *glyphValue == agreedValue_ &&
                                        (candidate.screenRect & agreedRect_).area() > 0;
                std::optional<TextLineReader::Opinion> opinion;
                if (textLines_.ready() && !agreedHere && !candidate.source.empty()) {
                    opinion = textLines_.judge(candidate.source, candidate.origin, glyphReading, *glyphValue,
                                               lineKnown);
                    g_lineMs += opinion->line.ms;
                    g_line = TextLineReader::name(opinion->verdict);
                }
                // ...and where it reads the row written as no signature is -
                // decimals, a longer group (Refutes) - the row is no marker's,
                // and the next candidate has its turn
                if (opinion && opinion->verdict == TextLineReader::Verdict::Refutes) continue;
                recognizedValue = *glyphValue;
                confidence = glyphReading.weakest;
                // A two-ore sum is rarer than a single signature and is only
                // ever accepted as read, so it earns the slower path a
                // repaired reading takes: three agreeing scans, never one.
                // A pin that only matched once the comparison was allowed to
                // slide counts as weak evidence, the same as a repaired
                // glyph: shown only after the reading repeats itself.
                repairedRead = glyphReading.repaired || glyphReading.pinSlid ||
                               !analyzer_.isSingleSignature(*glyphValue);
                cleanUnknown = glyphReading.unknown && !glyphReading.repaired &&
                               !glyphReading.pinSlid && GlyphReader::strictlyGood(glyphReading);
                g_pinSlid = glyphReading.pinSlid;
                g_font = glyphReading.mfd ? "panel" : "canopy";
                // The ship from the log says which font to expect - the Drake's panel
                // face, everyone else's canopy face. The picture decides (the comma
                // gap, see GlyphReader); a disagreement is worth a line in the console
                // because it is either a new hull or a misread.
                if (!g_ship.empty() && (GameState::maker(g_ship) == "Drake") != glyphReading.mfd) {
                    std::cout << "\nnote: Game.log says " << g_shipLabel << ", the row was read in the "
                              << (glyphReading.mfd ? "panel" : "canopy") << " font" << std::endl;
                }
                agreement = 4;
                takenFrom = candidate.screenRect;
                winningImage = candidate.image;
                exactValue = analyzer_.isKnownSignature(*glyphValue);
                fromGlyphs = true;
                winningPlate = glyphReading.plate;
                winningPin = glyphReading.pinScore;
                winningSeparator = glyphReading.separator;
                voiceNow = SignatureVoice{true, false, false};

                if (opinion) {
                    if (opinion->verdict == TextLineReader::Verdict::Agrees) {
                        agreedValue_ = *glyphValue;
                        agreedRect_ = candidate.screenRect;
                        bothAgreed = true;
                        voiceNow.line = true;
                    } else if (opinion->verdict == TextLineReader::Verdict::Doubts) {
                        agreedValue_ = 0;
                        voiceNow.contested = true;   // the line read another value here
                    } else if (opinion->verdict == TextLineReader::Verdict::Differs) {
                        std::cout << "\n[second reader: " << opinion->value << " where the glyphs read "
                                  << *glyphValue << "]" << std::flush;
                        recognizedValue = opinion->value;
                        confidence = opinion->line.mean * 100.0;
                        agreement = 1;
                        exactValue = analyzer_.isKnownSignature(opinion->value);
                        fromGlyphs = false;
                        repairedRead = true;
                        cleanUnknown = false;
                        agreedValue_ = 0;
                        // the line's value, which the glyphs read otherwise
                        voiceNow = SignatureVoice{false, true, true};
                    }
                } else if (agreedHere) {
                    g_line = "agreed before";
                    bothAgreed = true;
                    voiceNow.line = true;
                    // ...and "where it stood" moves with it. Kept at the spot where
                    // the second reader first agreed, it would ask again as soon as
                    // the marker slid off it - every other scan while a rock is read
                    // from a moving ship, 40 ms each - only to hear the same value.
                    agreedRect_ = candidate.screenRect;
                }
                break;
            }
        }

        // No row of digits with the pin beside it means this is not a
        // signature marker at all - the OCR would only hallucinate a value
        // out of whatever text or instrument the tracker is looking at
        // Tesseract only gets a marker the pin vouches for; it turned a
        // "CPLD" button into 4,210 when asked on weaker evidence
        if (!glyphReading.markerLikely || glyphReading.pinScore < GlyphReader::OCR_MIN_PIN) continue;

        // A marker the glyph reader could not read: kept for the second
        // reader, which tries the first few of them once every candidate
        // has had its turn with the glyph reader (below)
        if (textLines_.ready() && linesLeft > 0 && glyphReading.digitBox.area() > 0 &&
            !candidate.source.empty()) {
            // Resting is per ROW, not per scan. A row already looked
            // at and found empty gives the same answer again and is
            // left alone; a row not seen before is read at once,
            // resting or not - that is a marker just come into view.
            // With per-scan resting a new marker once went unread for
            // 55 scans (18 s), 22 of them spent resting.
            if (linesIdle && lineLookedAt(candidate.screenRect)) {
                if (g_line.empty()) g_line = "resting";
            } else {
                linesLeft--;
                lineTries.push_back({&candidate, glyphReading});
            }
        }

        // Tesseract on twelve candidates would blow the scan interval, and
        // the ones past the first few are the least likely anyway - they sit
        // furthest from both the previous marker and the aim point.
        // Tesseract may only CONFIRM the cutter (see below). When the
        // cutter's own value is no signature there is nothing to confirm, and
        // the scan's most expensive step is skipped where it could not help
        if (!analyzer_.isKnownSignature(glyphReading.value)) continue;

        if (++ocrTries > OCR_FALLBACK_CANDIDATES) continue;
        // Tesseract is opt-in (SCMINER_OCR=1): measured on 924 live frames
        // it confirmed none of the 68 readings, and one attempt held the
        // scan for up to 1.5 s.
        static const bool useOcr = DEV_ENV("SCMINER_OCR") != nullptr;
        if (!useOcr || !ocrAvailable_) continue;

        auto renderings = screenCapture_.preprocessCandidates(candidate.image);

        auto value = ocrEngine_.recognizeBest(renderings, readingPolicy());
        if (!value) continue;
        // The fallback only ever sees verified markers, so a reading this
        // uncertain is not a hard marker - it is glare the OCR guessed at,
        // and guesses that happen to land on a table value are the worst kind
        if (ocrEngine_.getLastConfidence() < MIN_OCR_CONFIDENCE) continue;
        // Tesseract may only CONFIRM what the cutter nearly read. Left to
        // its own devices over a rejected row it turned a "CPLD" button into
        // 4,210 and a chat line into 39,000 - both table values, both
        // shown with confidence. Two readers agreeing is evidence.
        if (*value != glyphReading.value) continue;

        std::string exactName;
        int exactCluster = 0;
        const bool exact = analyzer_.isKnownSignature(*value);

        if (exact || !recognizedValue) {
            recognizedValue = value;
            confidence = ocrEngine_.getLastConfidence();
            agreement = ocrEngine_.getLastAgreement();
            takenFrom = candidate.screenRect;
            winningImage = candidate.image;
            exactValue = exact;
            fromGlyphs = false;
            voiceNow = SignatureVoice{true, false, false};   // Tesseract confirms the cutter's own value
        }
        if (exact) break;   // a table hit settles it
    }

    // Nothing the glyph reader would stand behind on any candidate: the
    // second reader reads the marker-like rows it kept. On the labelled
    // frames that found 25 values the glyph reader missed, 2 of them wrong
    // (a 6 read as 8, a 3 as 2) - so what it reads alone is held to what a
    // repair is held to: shown only once later scans repeat it.
    if (!recognizedValue) {
        for (const auto& tried : lineTries) {
            const LabelCandidate& candidate = *tried.candidate;
            const auto opinion = textLines_.judge(candidate.source, candidate.origin, tried.reading, std::nullopt,
                                                  lineKnown);
            g_lineMs += opinion.line.ms;
            if (g_line.empty() || g_line == "none") g_line = TextLineReader::name(opinion.verdict);
            if (opinion.verdict != TextLineReader::Verdict::Reads) {
                rememberLineLook(candidate.screenRect);
                continue;
            }
            recognizedValue = opinion.value;
            confidence = opinion.line.mean * 100.0;
            agreement = 1;
            takenFrom = candidate.screenRect;
            winningImage = candidate.image;
            exactValue = analyzer_.isKnownSignature(opinion.value);
            fromGlyphs = false;
            repairedRead = true;
            cleanUnknown = false;
            winningPlate = tried.reading.plate;
            winningPin = tried.reading.pinScore;
            winningSeparator = tried.reading.separator;
            // the line alone - with the glyph reader's own figures where they
            // spell the same value but missed its bars
            voiceNow = SignatureVoice{tried.reading.value == opinion.value, true, false};
            break;
        }
    }

    saveDebugCapture("region_" + std::to_string(debugSlot) + ".png", winningImage);

    // Remember where the winning label sits so the next scan starts there
    if (recognizedValue && lastScanTracked_) {
        lastLabelRect_ = takenFrom;
        hasLastLabel_ = true;
        lockMisses_ = 0;
        followOnly_ = 0;
        followMissed_ = false;
        lockLost_ = 0;
        // Track the PLATE, not the crop it was cut from. The crop carries a
        // margin of terrain and sky around the marker, and that margin is
        // exactly the part that changes when the view turns - matching it
        // dragged the correlation down to 0.3-0.6 and the lock fell off after
        // a couple of frames. The plate itself is the same pixels every time.
        cv::Rect plate = winningPlate & cv::Rect(0, 0, winningImage.cols, winningImage.rows);
        if (plate.width < 12 || plate.height < 6) plate = cv::Rect();
        if (!winningImage.empty()) {
            lockPatch_ = plate.area() > 0 ? winningImage(plate).clone() : winningImage.clone();
        }

    }

    // Where that marker sat against the box the player marked. Taken
    // once the winning candidate is settled, so it describes the reading
    // that is about to be logged and not whichever candidate came first.
    if (recognizedValue && takenFrom.area() > 0) {
        const cv::Rect aim(signatureRegion_.x, signatureRegion_.y,
                           signatureRegion_.width, signatureRegion_.height);
        g_offX = (takenFrom.x + takenFrom.width / 2) - (aim.x + aim.width / 2);
        g_offY = (takenFrom.y + takenFrom.height / 2) - (aim.y + aim.height / 2);
        g_outside = (std::max)({0,
                                aim.x - takenFrom.x,
                                takenFrom.x + takenFrom.width - (aim.x + aim.width),
                                aim.y - takenFrom.y,
                                takenFrom.y + takenFrom.height - (aim.y + aim.height)});
        g_havePos = true;
    }

    // Report where the label currently sits so the GUI can show it
    if (gui_) {
        gui_->setTrackingStatus(autoTrack_, lastScanTracked_ && recognizedValue.has_value(),
                                takenFrom.x, takenFrom.y);
    }

    if (!recognizedValue) {
        std::cout << "x" << std::flush;  // OCR failed
        g_scanMs = msSince(scanStart);
        logScan(debugSlot, "no-read", 0, 0.0, 0);
        // Keep failures in their own ring: the normal buffer is overwritten
        // within seconds of scanning, so the frames worth investigating would
        // be gone by the time anyone looks at them
        saveDebugCapture("unread_" + std::to_string(unreadCounter % 20) + ".png",
                         labelCandidates.front().image);
        unreadCounter++;
        return;
    }

    int scannedValue = *recognizedValue;   // already repaired by the reading policy

    // Valid signature range. Nothing above MAX_VALID_SIGNATURE exists in the
    // published data, but keep a margin so the GUI can show and explain an
    // out-of-range reading instead of dropping it silently.
    if (scannedValue < 1500 || scannedValue > MAX_VALID_SIGNATURE + 5000) {
        std::cout << "." << std::flush;  // out of range
        g_scanMs = msSince(scanStart);
        logScan(debugSlot, "out-of-range", scannedValue, confidence, agreement);
        return;
    }

    // "Moments ago" is what the window means: a reading older than
    // RECENT_SECONDS is not in it.
    const auto readAt = std::chrono::steady_clock::now();
    auto stillCounts = [&](const RecentRead& recent) {
        return recent.value != 0 &&
               std::chrono::duration<double>(readAt - recent.when).count() <= RECENT_SECONDS;
    };

    // A digit fallen off a value read moments ago is not a new value:
    // "17,080" with its thin 1 lost reads 7,080 (Beryl x2), "63,000" reads
    // 3000, "39,000" 3900. Each is what a recent reading becomes with its
    // first or last digit gone, and the table cannot object: every multiple
    // of 3000 or 4000 is a signature. So a reading that is such a fragment
    // of a value in the window counts FOR that value - the marker is still
    // there and still says the whole number - and never as a value of its
    // own.
    {
        auto fragmentOf = [](int part, int whole) {
            if (part <= 0 || whole <= part) return false;
            if (whole == part * 10) return true;                    // last digit gone
            for (int p = 10; p <= 100000 && p <= whole; p *= 10) {
                if (p > part && whole % p == part) return true;     // leading digit(s) gone
            }
            return false;
        };
        for (const RecentRead& recent : recentReads) {
            if (!stillCounts(recent) || recent.alone) continue;
            const int value = recent.value;
            if (fragmentOf(scannedValue, value)) {
                std::cout << "f" << std::flush;
                g_scanMs = msSince(scanStart);
                logScan(debugSlot, "fragment-of-" + std::to_string(value), scannedValue, confidence, agreement);
                scannedValue = value;
                exactValue = analyzer_.isKnownSignature(value);
                repairedRead = true;   // a fragment is never single-frame proof
                cleanUnknown = false;  // ...nor is it what the glyphs actually said
                bothAgreed = false;    // ...nor what the two readers agreed on
                voiceNow = SignatureVoice{};   // ...nor either reader's reading of the value
                break;
            }
        }
    }

    // Consistency check: how often this exact value appears among the recent
    // readings. Misreads scatter across different wrong values, so seeing the
    // identical number more than once is what separates them.
    //
    // This counts over a WINDOW rather than consecutive frames: the marker is
    // anchored to the rock, so with head tracking a good frame is routinely
    // followed by one that caught terrain. Demanding two reads in a row threw
    // away values that had already been read correctly.
    int consistentCount = 1;
    std::vector<SignatureVoice> voices{voiceNow};
    for (const RecentRead& recent : recentReads) {
        if (stillCounts(recent) && recent.value == scannedValue) {
            consistentCount++;
            voices.push_back(recent.voice);
        }
    }
    recentReads[recentPos % RECENT_SLOTS] = {scannedValue, readAt, !fromGlyphs && !bothAgreed, voiceNow};
    recentPos++;

    // In-game values are always exact base x cluster multiples (exactValue was
    // determined while picking the label). A read that hits a real table value
    // only needs one confirmation; anything else (leftover misreads, aggregated
    // multi-cluster blips) must hold still for longer before it is shown.
    //
    // Signatures sometimes flash up for a single frame (in-game bug), so a
    // second frame to confirm may never come. Accept immediately when this one
    // frame is already strong evidence: every reading comes from a capture
    // whose pin was matched, so it IS a signature marker rather than some text
    // the tracker drifted onto. An exact table value on such a capture - read
    // either by the template reader or by several agreeing OCR renderings -
    // needs no repetition.
    // A reading whose ambiguous glyph had to be resolved against the table
    // is NOT single-frame proof. Two table values can fit the same picture -
    // at 13 px a 6 and an 8 score alike - and showing whichever won this
    // frame makes the display flip between them. Let the window decide which
    // one keeps coming back.
    // A reading that matches nothing in the table is normally noise. But the
    // signature data is not guaranteed complete - 39,350 was read identically
    // by twenty independent renderings at 87 %, and no entry explains it - so
    // a reading that strong is shown as an unknown signature rather than
    // swallowed. The GUI lists the nearest known values beside it.
    // What makes an unknown strong is HOW its glyphs matched (cleanUnknown),
    // not a count of agreeing renderings: the template reader hands back one
    // reading, and asking an unknown for four agreeing scans is more than
    // flying past a rock gives.
    const bool strongUnknown = !exactValue && cleanUnknown;

    // A single frame may settle it only when the reading is not merely valid
    // but CLEAN.
    //
    // With the locator's wide reach, markers beside the sun are found in 9 of
    // 21 recorded frames, and two of those nine read wrong: a 10,000 as 7080,
    // an 8,390 as 8360. Both are real values in the signature table, so
    // nothing downstream can tell them from a correct reading - and a wrong
    // number sends the player to the wrong rock, which is worse than no number.
    //
    // What separates them is how well the glyphs actually matched. A marker
    // stays on screen for many scans, so demanding a second frame for anything
    // less than clean costs a third of a second and no readings at all, while
    // a misread rarely repeats itself the same way twice.
    //
    // The bar is 90, not 95: some real markers stand in the picture for
    // exactly one scan (64,000 and 21,200 on live footage), and 95 with pin
    // and comma would hide them.
    //
    // An unknown value never settles on one frame, though: two readers can
    // agree once on HUD text such as "2074".
    constexpr double SINGLE_FRAME_CONFIDENCE = 90.0;
    // ...or when both readers read it: two readers that fail in different
    // ways agreeing on a table value is stronger than any glyph score (see
    // bothAgreed above)
    const bool singleFrameProof = (exactValue && !repairedRead &&
                                   confidence >= SINGLE_FRAME_CONFIDENCE &&
                                   (fromGlyphs || agreement >= 3)) ||
                                  (exactValue && bothAgreed);
    (void)winningPin;
    (void)winningSeparator;

    // A repaired reading repeats itself: the same plate in the same light
    // is read the same wrong way again ("16,960" repaired to 18,000 twice in
    // ten seconds), so a repair needs three matching reads, not two.
    // A value no table knows is still never shown off one frame - two
    // readers can agree once on HUD text such as "2074" - but a clean one
    // asks for two scans rather than four.
    const int requiredReads = exactValue ? (repairedRead ? 3 : 2)
                                         : (strongUnknown ? 2 : 4);

    if (!singleFrameProof && consistentCount < requiredReads) {
        std::cout << "?" << std::flush;  // uncertain, wait for confirmation
        g_scanMs = msSince(scanStart);
        logScan(debugSlot, "held-back", scannedValue, confidence, agreement);
        return;
    }
    // ...and the readings must come from both readers, or from the glyph
    // reader with the second reader never reading another value for it: the
    // same reader repeating itself over the same plate is one voice, and the
    // line alone takes a plate's pin for a figure (see heardEnough). Held so,
    // the display keeps what it showed.
    if (!heardEnough(voices)) {
        std::cout << "?" << std::flush;
        g_scanMs = msSince(scanStart);
        logScan(debugSlot, "held-one-reader", scannedValue, confidence, agreement);
        return;
    }

    std::cout << "\n[OCR: " << scannedValue << " (" << (int)confidence << "%)]" << std::flush;
    g_scanMs = msSince(scanStart);
    logScan(debugSlot, singleFrameProof ? "accepted-flash" : "accepted",
            scannedValue, confidence, agreement);

    // A signature read while the window shows a rock whose panel the last
    // look did not find: the player is scanning again
    if (gui_ && rockSeen_ && rockHold_.signatureRead()) rockGone(" - a signature was read");

    // Has the lock settled on something that never moves? Then it is cockpit
    // furniture wearing a marker's clothes, and holding on to it costs every
    // real marker on screen - the search never looks anywhere else again.
    if (scannedValue == stuckValue_ &&
        std::abs(takenFrom.x - stuckRect_.x) <= STUCK_DRIFT_PX &&
        std::abs(takenFrom.y - stuckRect_.y) <= STUCK_DRIFT_PX) {
        stuckCount_++;
    } else {
        stuckValue_ = scannedValue;
        stuckRect_ = takenFrom;
        stuckCount_ = 1;
    }
    if (stuckCount_ >= STUCK_LIMIT) {
        std::cout << "\n[stuck on " << scannedValue << " at " << takenFrom.x << ","
                  << takenFrom.y << " - cockpit, not a rock; ignoring it for a while]"
                  << std::endl;
        blacklistRect_ = takenFrom;
        blacklistLeft_ = BLACKLIST_SCANS;
        hasLastLabel_ = false;
        lockPatch_.release();
        lockMisses_ = 0;
        stuckCount_ = 0;
        stuckValue_ = 0;
        lastRecognizedSignature_ = 0;
    }

    // Only update on change
    if (scannedValue == lastRecognizedSignature_) {
        return;
    }

    lastRecognizedSignature_ = scannedValue;

    auto results = analyzer_.analyzeSignature(scannedValue);

    // Update the GUI
    if (gui_) {
        gui_->updateResults(scannedValue, results, confidence, analyzer_.outOfPlace());
    }

    displayResultsCompact(results, scannedValue);
}

}  // namespace SCMiner
