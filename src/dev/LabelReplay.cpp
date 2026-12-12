// --labelreplay: the marker label (MarkerLabel.h) measured without any window.
//
// --labelreplay <frames...>: a recording's frames (30 a second, the game's
// whole viewport) as the app would see them. Bedrock's reader and its
// acceptance run on the app's looks (every LOOK_EVERY-th frame, a third of a
// second; their result reaches the label LOOK_DELAY frames later, as a look
// takes its time), the label's follower on every frame. Per frame: the label's
// place, the marker's (the plate the follower holds) and the follow step's ms.
// Offline only as far as it goes: no live window around the reading, the
// second reader where its model loads, and the fragment rule left out.
// Each step also matches the figures' row against the sighting's (" row
// <match>", MarkerLabel::figuresMatch) and takes the label down when they
// changed (MarkerLabel::Figures), as the window does ("figures-changed");
// SCMINER_LABEL_ROWCHECK=0 prints the match and leaves the label up.
// SCMINER_LABEL_READOTHER=1: a look that read another value than the
// label's - held back too - takes it down ("read-other"; measured, not the
// app's rule).
// SCMINER_LABEL_SHOTS / SCMINER_LABEL_VIDEO: the label as painted, laid over
// the frames (pictures at the sightings / every frame, cut to a rect).
//
// --labelreplay timing [w h n]: what one box grab at the follower's size costs
// off this screen (the scan's own Desktop Duplication, no window), and the
// scan's grab of its search area with and without the follower beside it.
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
#include <Windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <opencv2/opencv.hpp>

#include "Application.h"
#include "DevSwitch.h"
#include "GlyphReader.h"
#include "HudEvidence.h"
#include "MarkerLabel.h"
#include "ShipReadouts.h"
#include "ScreenCapture.h"
#include "SignatureAnalyzer.h"
#include "TextLineReader.h"
#include "MiningData.h"

namespace {

using Clock = std::chrono::steady_clock;
namespace ML = SCMiner::MarkerLabel;

double msSince(Clock::time_point t) {
    return std::chrono::duration<double, std::milli>(Clock::now() - t).count();
}

struct Stats {
    std::vector<double> v;
    void add(double x) { v.push_back(x); }
    std::string text() const {
        if (v.empty()) return "none";
        std::vector<double> s = v;
        std::sort(s.begin(), s.end());
        double sum = 0;
        for (double x : s) sum += x;
        std::ostringstream out;
        out << std::fixed << std::setprecision(3) << "n " << s.size() << " mean " << sum / s.size() << " median "
            << s[s.size() / 2] << " p95 " << s[std::min(s.size() - 1, static_cast<size_t>(s.size() * 0.95))]
            << " max " << s.back();
        return out.str();
    }
};

// One look of the app's: the search area's candidates read and judged as
// processScanWithGUI does, up to its acceptance
struct Look {
    bool accepted = false;
    int value = 0;
    int read = 0;      // the value read, held back or accepted (0: none)
    cv::Rect plate;    // on the screen
    cv::Mat picture;   // the plate, cut from this look's frame
    cv::Mat crop;      // the candidate's crop the reading came from...
    cv::Point cropAt;  // ...and where it stands on the screen
    cv::Rect digits;   // the row the figures were read from, on the screen
    std::string why;
};

struct RecentRead {
    int value = 0;
    double when = 0.0;
    SCMiner::SignatureVoice voice;
};

class Reader {
public:
    Reader() {
        glyphs_.loadTemplates("./glyphs");
        linesReady_ = !DEV_ENV("SCMINER_NO_TEXTLINE") && lines_.loadEmbedded();
    }
    bool linesReady() const { return linesReady_; }

    Look look(const cv::Mat& frame, const cv::Rect& area, const cv::Rect& aim, double t, const cv::Rect* last) {
        Look out;
        const cv::Mat search = frame(area);
        auto labels = capture_.locateSignatureLabels(search, 12);
        if (labels.empty()) {
            out.why = "no candidate";
            return out;
        }
        const cv::Point aimAt(aim.x + aim.width / 2 - area.x, aim.y + aim.height / 2 - area.y);
        const cv::Point prev = last ? cv::Point(last->x + last->width / 2 - area.x, last->y + last->height / 2 - area.y)
                                    : aimAt;
        std::sort(labels.begin(), labels.end(), [&](const cv::Rect& a, const cv::Rect& b) {
            auto cost = [&](const cv::Rect& r) {
                const cv::Point c(r.x + r.width / 2, r.y + r.height / 2);
                return cv::norm(c - prev) * 0.7 + cv::norm(c - aimAt) * 0.3;
            };
            return cost(a) < cost(b);
        });
        auto isSignature = [this](int v) { return analyzer_.isSingleSignature(v); };
        auto isSum = [this](int v) { return analyzer_.isKnownSignature(v); };
        auto lineKnown = [this](int v) { return analyzer_.explainsExactly(v); };
        const std::vector<int> known = analyzer_.knownSignatures();
        int secondChances = 3;
        for (const cv::Rect& label : labels) {
            const cv::Mat crop = search(label).clone();
            cv::Rect row;
            if (auto r = capture_.rowOf(label)) row = cv::Rect(r->x - label.x, r->y - label.y, r->width, r->height);
            SCMiner::GlyphReader::Reading reading;
            auto value = glyphs_.read(crop, &reading, isSignature, &known, isSum, row.area() > 0 ? &row : nullptr,
                                      secondChances-- > 0);
            if (!value) continue;
            // the ship's own emission readouts are no marker (ShipReadouts.h)
            if (SCMiner::amongShipReadouts(search, reading.digitBox + label.tl())) continue;
            std::string exactName;
            int exactCount = 0;
            const bool single = analyzer_.isExactMatch(*value, exactName, exactCount);
            const bool sum = !single && analyzer_.isKnownSignature(*value);
            if (!(SCMiner::GlyphReader::goodEnough(reading) &&
                  (single || (sum && SCMiner::GlyphReader::wellPinned(reading)) ||
                   (reading.unknown && SCMiner::GlyphReader::strictlyGood(reading))) &&
                  !SCMiner::GlyphReader::ambiguousValue(
                      reading, [this](int v) { return analyzer_.isKnownSignature(v); },
                      SCMiner::GlyphReader::ambiguityLead()))) {
                continue;
            }
            int shown = *value;
            double confidence = reading.weakest;
            bool fromGlyphs = true, repaired = reading.repaired || reading.pinSlid || !analyzer_.isSingleSignature(*value);
            bool bothAgreed = false;
            SCMiner::SignatureVoice voice{true, false, false};
            if (linesReady_) {
                const auto opinion = lines_.judge(search, label.tl(), reading, *value, lineKnown);
                using Verdict = SCMiner::TextLineReader::Verdict;
                if (opinion.verdict == Verdict::Refutes || SCMiner::writtenAsUiText(opinion.line.text)) continue;
                if (opinion.verdict == Verdict::Agrees) {
                    bothAgreed = true;
                    voice.line = true;
                } else if (opinion.verdict == Verdict::Doubts) {
                    voice.contested = true;
                } else if (opinion.verdict == Verdict::Differs) {
                    shown = opinion.value;
                    confidence = opinion.line.mean * 100.0;
                    fromGlyphs = false;
                    repaired = true;
                    voice = SCMiner::SignatureVoice{false, true, true};
                }
            }
            if (shown < 1500 || shown > SCMiner::MAX_VALID_SIGNATURE + 5000) {
                out.why = "out of range";
                return out;
            }
            out.read = shown;
            const bool exact = analyzer_.isKnownSignature(shown);
            const bool cleanUnknown = reading.unknown && !reading.repaired && !reading.pinSlid &&
                                      SCMiner::GlyphReader::strictlyGood(reading) && fromGlyphs;
            // the window of recent readings, as the scan keeps it
            while (!recent_.empty() && t - recent_.front().when > 20.0) recent_.pop_front();
            int count = 1;
            std::vector<SCMiner::SignatureVoice> voices{voice};
            for (const RecentRead& r : recent_) {
                if (r.value == shown) {
                    count++;
                    voices.push_back(r.voice);
                }
            }
            recent_.push_back({shown, t, voice});
            while (recent_.size() > 6) recent_.pop_front();
            const bool singleFrame = (exact && !repaired && confidence >= 90.0 && fromGlyphs) || (exact && bothAgreed);
            const int required = exact ? (repaired ? 3 : 2) : ((!exact && cleanUnknown) ? 2 : 4);
            if (!singleFrame && count < required) {
                out.why = "held back " + std::to_string(shown);
                return out;
            }
            if (!SCMiner::heardEnough(voices)) {
                out.why = "held, one reader " + std::to_string(shown);
                return out;
            }
            cv::Rect plate = reading.plate & cv::Rect(0, 0, crop.cols, crop.rows);
            if (plate.width < 12 || plate.height < 6) {
                out.why = "accepted " + std::to_string(shown) + " without a plate";
                return out;
            }
            out.accepted = true;
            out.value = shown;
            out.plate = cv::Rect(area.x + label.x + plate.x, area.y + label.y + plate.y, plate.width, plate.height);
            out.picture = crop(plate).clone();
            out.crop = crop;
            out.cropAt = cv::Point(area.x + label.x, area.y + label.y);
            if (reading.digitBox.area() > 0) out.digits = reading.digitBox + out.cropAt;
            out.why = std::string(singleFrame ? "accepted-flash " : "accepted ") + std::to_string(shown) + " plate " +
                      std::to_string(out.plate.x) + "," + std::to_string(out.plate.y) + " " +
                      std::to_string(out.plate.width) + "x" + std::to_string(out.plate.height);
            return out;
        }
        out.why = "no reading";
        return out;
    }

    SCMiner::SignatureAnalyzer& analyzer() { return analyzer_; }

private:
    SCMiner::GlyphReader glyphs_;
    SCMiner::ScreenCapture capture_;
    SCMiner::SignatureAnalyzer analyzer_;
    SCMiner::TextLineReader lines_;
    bool linesReady_ = false;
    std::deque<RecentRead> recent_;
};

// The label as MarkerLabel::paint draws it, laid over the frame where the
// window would stand (premultiplied: out = label + frame * (1 - alpha)), and
// where it stands; nothing where paint gives no picture. The shots and the
// video's frames (SCMINER_LABEL_VIDEO) both come from here.
std::optional<std::pair<cv::Mat, cv::Rect>> withLabel(const cv::Mat& frame, const cv::Rect& marker,
                                                       const ML::Words& words, bool rim) {
    ML::Paint how;   // 100 %: 18 px, the overlay's 92 %
    const auto colour = SCMiner::MINERAL_COLORS.find(words.mineral);
    how.dot = colour != SCMiner::MINERAL_COLORS.end() ? (colour->second & 0xFFFFFF) : 0xC8C8C8;
    how.rim = rim;
    const ML::Picture picture = ML::paint(words, how);
    if (picture.width <= 0) return std::nullopt;
    const cv::Rect viewport(0, 0, frame.cols, frame.rows);
    const cv::Rect at = ML::placeFor(marker, cv::Size(picture.width, picture.height), viewport);
    cv::Mat out = frame.clone();
    for (int y = 0; y < picture.height; y++) {
        for (int x = 0; x < picture.width; x++) {
            const cv::Point p(at.x + x, at.y + y);
            if (!viewport.contains(p)) continue;
            const std::uint32_t px = picture.pixels[static_cast<size_t>(y) * picture.width + x];
            const double a = (px >> 24) / 255.0;
            cv::Vec3b& d = out.at<cv::Vec3b>(p);
            d[0] = cv::saturate_cast<uchar>((px & 0xFF) + d[0] * (1.0 - a));
            d[1] = cv::saturate_cast<uchar>(((px >> 8) & 0xFF) + d[1] * (1.0 - a));
            d[2] = cv::saturate_cast<uchar>(((px >> 16) & 0xFF) + d[2] * (1.0 - a));
        }
    }
    return std::make_pair(out, at);
}

// The label laid over the frame (withLabel), the marker and the label cut out
// with room about them and enlarged 2.5 times like the owner's look_approved
// pictures
void saveShot(const std::string& path, const cv::Mat& frame, const cv::Rect& marker, const ML::Words& words,
              bool rim) {
    const auto laid = withLabel(frame, marker, words, rim);
    if (!laid) return;
    const cv::Mat& out = laid->first;
    const cv::Rect& at = laid->second;
    const cv::Rect viewport(0, 0, frame.cols, frame.rows);
    const cv::Rect both = (marker | at);
    const cv::Rect cut = cv::Rect(both.x - 100, both.y - 60, both.width + 200, both.height + 120) & viewport;
    cv::Mat big;
    cv::resize(out(cut), big, cv::Size(), 2.5, 2.5, cv::INTER_CUBIC);
    cv::imwrite(path, big);
}

std::string rect(const cv::Rect& r) {
    return std::to_string(r.x) + "," + std::to_string(r.y) + " " + std::to_string(r.width) + "x" +
           std::to_string(r.height);
}

int replay(const std::vector<std::string>& files) {
    const int lookEvery = DEV_ENV("SCMINER_LABEL_LOOK") ? std::max(1, std::atoi(DEV_ENV("SCMINER_LABEL_LOOK"))) : 9;
    const int lookDelay = DEV_ENV("SCMINER_LABEL_DELAY") ? std::max(0, std::atoi(DEV_ENV("SCMINER_LABEL_DELAY"))) : 4;
    Reader reader;
    // SCMINER_LABEL_SHOTS=<folder>: the label as painted, over the frame, at
    // each sighting's first frame followed (and once with the red rim)
    const char* shots = DEV_ENV("SCMINER_LABEL_SHOTS");
    // SCMINER_LABEL_VIDEO=<folder> with SCMINER_LABEL_VIDEO_RECT=x,y,w,h: every
    // frame again, cut to the rect and under its own name - with the label
    // laid over it as the shots have it (withLabel, no rim) on every frame the
    // label is up, the frame as it is otherwise. Nothing printed for it: the
    // lines stay as they are (a frame not written is said on stderr).
    const char* video = DEV_ENV("SCMINER_LABEL_VIDEO");
    cv::Rect videoRect;
    if (video) {
        const char* r = DEV_ENV("SCMINER_LABEL_VIDEO_RECT");
        int x = 0, y = 0, w = 0, h = 0;
        if (r && std::sscanf(r, "%d,%d,%d,%d", &x, &y, &w, &h) == 4 && w > 0 && h > 0) {
            videoRect = cv::Rect(x, y, w, h);
        } else {
            std::cerr << "SCMINER_LABEL_VIDEO without SCMINER_LABEL_VIDEO_RECT=x,y,w,h: no video frames" << std::endl;
            video = nullptr;
        }
    }
    ULONG_PTR gdiplus = 0;
    if (shots || video) {
        Gdiplus::GdiplusStartupInput input;
        if (Gdiplus::GdiplusStartup(&gdiplus, &input, nullptr) != Gdiplus::Ok) {
            if (video) std::cerr << "GDI+ did not start: no video frames" << std::endl;
            shots = nullptr;
            video = nullptr;
        }
    }
    bool shotDue = false, rimShot = false;
    std::cout << "labelreplay: " << files.size() << " frames, a look every " << lookEvery << " frames, its result "
              << lookDelay << " frames later; second reader " << (reader.linesReady() ? "ready" : "off") << std::endl;
    const cv::Size labelSize(120, 28);   // "Savrilium" at 100 %: only its width centres it

    cv::Rect viewport, area, aim;
    // the follower's state, as MarkerLabelWindow keeps it
    ML::Follower follower;
    int value = 0;
    ML::Pictures pictures;   // the sighting's picture and the one followed now, as MarkerLabelWindow keeps them
    cv::Rect ink;   // the marker as seen inside the plate's picture (MarkerLabel::inkBox)
    cv::Rect row;   // the figures' row in the plate's picture (MarkerLabel::figuresMatch)
    ML::Figures figures;   // ...and whether they changed since the sighting (MarkerLabel::Figures)
    int changedValue = 0;  // the value taken down last because its figures changed
    const bool rowCheck = !(DEV_ENV("SCMINER_LABEL_ROWCHECK") && std::atoi(DEV_ENV("SCMINER_LABEL_ROWCHECK")) == 0);
    const bool readOther = DEV_ENV("SCMINER_LABEL_READOTHER") && std::atoi(DEV_ENV("SCMINER_LABEL_READOTHER")) == 1;
    std::deque<std::pair<int, Look>> pending;   // a look's result and the frame it reaches the label
    Stats stepMs;
    int frames = 0, up = 0, followed = 0, looks = 0, accepted = 0, sightings = 0;
    for (size_t i = 0; i < files.size(); i++) {
        const cv::Mat frame = cv::imread(files[i], cv::IMREAD_COLOR);
        const std::string name = std::filesystem::path(files[i]).stem().string();
        if (frame.empty()) {
            std::cout << name << " unreadable" << std::endl;
            continue;
        }
        if (viewport.empty()) {
            viewport = cv::Rect(0, 0, frame.cols, frame.rows);
            int margin = 0;
            const SCMiner::CaptureRegion box = SCMiner::Application::defaultAimBox(viewport, &margin);
            aim = cv::Rect(box.x, box.y, box.width, box.height);
            area = cv::Rect(aim.x - margin, aim.y - margin, aim.width + 2 * margin, aim.height + 2 * margin) & viewport;
            SCMiner::GlyphReader::setHudScale(static_cast<double>(frame.rows) /
                                              SCMiner::GlyphReader::REFERENCE_VIEWPORT_HEIGHT);
            std::cout << "viewport " << rect(viewport) << ", aim " << rect(aim) << ", search area " << rect(area)
                      << std::endl;
        }
        frames++;
        const double t = static_cast<double>(i) / 30.0;
        std::string event;
        // a look's result arriving: up at its plate, or its picture renewed
        while (!pending.empty() && pending.front().first <= static_cast<int>(i)) {
            const Look got = pending.front().second;
            pending.pop_front();
            if (!got.accepted) {
                if (readOther && got.read != 0 && got.read != value && follower.up()) {
                    follower.takeDown();
                    event += " read-other " + std::to_string(got.read);
                }
                continue;
            }
            const auto words = ML::wordsFor(reader.analyzer().analyzeSignature(got.value), false);
            if (!words) {
                follower.takeDown();
                event += " no-words";
                continue;
            }
            if (!follower.up() || got.value != value) {
                follower.sighted(got.plate, t);   // the reading's place is as old as the look: wide first
                sightings++;
                shotDue = shots != nullptr;
                event += " sighting " + std::to_string(got.value);
            } else {
                // as MarkerLabelWindow::sighted: the picture renewed at the
                // sighting's size where it stands in the reading's crop
                const bool lately = follower.sinceSeen(t) < 0.2;
                std::optional<cv::Rect> renewedAt;
                if (const auto at = pictures.renew(got.crop)) {
                    if (!lately) renewedAt = cv::Rect(at->tl() + got.cropAt, at->size());
                    event += " renewed";
                } else {
                    event += " renewed-not";
                }
                follower.renewed(renewedAt);
                value = got.value;
                continue;
            }
            value = got.value;
            pictures.begin(got.picture);
            figures.begin(got.value == changedValue);
            changedValue = 0;
            row = got.digits.area() > 0
                      ? (got.digits - got.plate.tl()) & cv::Rect(0, 0, got.plate.width, got.plate.height)
                      : cv::Rect();
            ink = ML::inkAbout(got.crop, got.plate - got.cropAt,
                               got.digits.area() > 0 ? got.digits - got.cropAt : cv::Rect());
            // the label's gap: the marker's ink to the card at 100 % (28 px tall)
            const cv::Rect seen = ink + got.plate.tl();
            const cv::Rect card = ML::placeFor(seen, cv::Size(120, 28), viewport);
            // ...the row the figures were read from, and the ink as the
            // plate's picture alone gave it before round 3
            event += " digits " + (got.digits.area() > 0 ? rect(got.digits) : std::string("none")) +
                     " plate-alone ink " + rect(ML::inkBox(got.picture) + got.plate.tl());
            event += " ink " + rect(seen) + " (plate bottom " +
                     std::to_string(got.plate.y + got.plate.height - (seen.y + seen.height)) + " px lower), gap " +
                     std::to_string(card.y - (seen.y + seen.height));
        }
        // the follower's step on this frame - only while the label is up
        const bool wasUp = follower.up();
        std::string state = "down";
        double ms = -1.0;
        if (const auto box = follower.searchNow(t, viewport)) {
            const auto t0 = Clock::now();
            const ML::Step step = ML::followStep(frame(*box), box->tl(), pictures.now(), follower.plate());
            const double match =
                step.found ? ML::figuresMatch(frame(*box), step.place.tl() - box->tl(), pictures.now(), row) : 1.0;
            ms = msSince(t0);
            stepMs.add(ms);
            follower.stepped(step, t);
            // as the window: the figures changed under the marker - down, until the next accepted reading
            const bool changed = step.found ? figures.found(match) : figures.missed();
            if (changed && rowCheck) {
                follower.takeDown();
                changedValue = value;
            }
            if (step.found) {
                state = changed && rowCheck ? "changed" : step.held ? "held" : "found";
                followed++;
                std::ostringstream score;
                score << std::fixed << std::setprecision(3) << match;
                event += " row " + score.str() + (changed ? " figures-changed" : "");
                if (shotDue && !(changed && rowCheck)) {
                    shotDue = false;
                    if (const auto words = ML::wordsFor(reader.analyzer().analyzeSignature(value), false)) {
                        const std::string base = std::string(shots) + "/label_" + name + "_" + std::to_string(value);
                        saveShot(base + ".png", frame, ink + follower.plate().tl(), *words, false);
                        if (!rimShot) {
                            rimShot = true;
                            saveShot(base + "_rim.png", frame, ink + follower.plate().tl(), *words, true);
                        }
                        event += " shot";
                    }
                }
            } else {
                state = changed && rowCheck ? "changed" : "missed";
                if (changed) event += " figures-changed";
            }
        } else if (wasUp) {
            state = "lost";
        }
        const bool armed = follower.up();
        // the app's look on this frame
        if (static_cast<int>(i) % lookEvery == 0) {
            looks++;
            Look got = reader.look(frame, area, aim, t, armed ? &follower.plate() : nullptr);
            if (got.accepted) accepted++;
            event += " look: " + got.why;
            pending.push_back({static_cast<int>(i) + lookDelay, std::move(got)});
        }
        std::cout << name << " t " << std::fixed << std::setprecision(2) << t;
        if (armed) {
            up++;
            const cv::Rect label = ML::placeFor(ink + follower.plate().tl(), labelSize, viewport);
            std::cout << " value " << value << " marker " << rect(follower.plate()) << " label " << rect(label);
        }
        std::cout << " " << state;
        if (ms >= 0) std::cout << " step " << std::setprecision(3) << ms << " ms";
        std::cout << event << std::endl;
        if (video) {
            // the label where the line above says it is up: its words, laid
            // under the marker as the shots lay it
            cv::Mat out = frame;
            if (armed) {
                if (const auto words = ML::wordsFor(reader.analyzer().analyzeSignature(value), false)) {
                    if (const auto laid = withLabel(frame, ink + follower.plate().tl(), *words, false)) {
                        out = laid->first;
                    }
                }
            }
            const cv::Rect cut = videoRect & viewport;
            const std::filesystem::path to =
                std::filesystem::path(video) / std::filesystem::path(files[i]).filename();
            std::error_code same;
            if (std::filesystem::equivalent(to, files[i], same)) {
                std::cerr << to.string() << " is the frame itself: not written" << std::endl;
            } else if (cut.empty() || !cv::imwrite(to.string(), out(cut))) {
                std::cerr << to.string() << " not written" << std::endl;
            }
        }
    }
    if (gdiplus) Gdiplus::GdiplusShutdown(gdiplus);
    std::cout << "\nframes " << frames << ", looks " << looks << " (accepted " << accepted << "), sightings "
              << sightings << ", frames with the label up " << up << ", followed " << followed << "\nfollow step ms: "
              << stepMs.text() << std::endl;
    return 0;
}

// ---- timing: the box grab off this screen, and the scan's grab beside it ----

// Waits like the label's thread does: a high-resolution timer, which the
// system timer's 15.6 ms steps do not stretch
class TickTimer {
public:
    TickTimer() {
        timer_ = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002 /* HIGH_RESOLUTION */, TIMER_ALL_ACCESS);
        if (!timer_) timer_ = CreateWaitableTimerW(nullptr, FALSE, nullptr);
    }
    ~TickTimer() {
        if (timer_) CloseHandle(timer_);
    }
    void waitUntil(Clock::time_point t) {
        const auto left = std::chrono::duration_cast<std::chrono::microseconds>(t - Clock::now()).count();
        if (left <= 0) return;
        LARGE_INTEGER due;
        due.QuadPart = -left * 10;
        if (timer_ && SetWaitableTimer(timer_, &due, 0, nullptr, nullptr, FALSE)) {
            WaitForSingleObject(timer_, 1000);
        } else {
            std::this_thread::sleep_until(t);
        }
    }

private:
    HANDLE timer_ = nullptr;
};

double threadCpuMs() {
    FILETIME c{}, e{}, k{}, u{};
    GetThreadTimes(GetCurrentThread(), &c, &e, &k, &u);
    auto hundredNs = [](const FILETIME& f) {
        return (static_cast<unsigned long long>(f.dwHighDateTime) << 32) | f.dwLowDateTime;
    };
    return (hundredNs(k) + hundredNs(u)) / 10000.0;
}

// parts: b the box alone at the follower's pace; s the scan's grab by turns
// alone and beside the follower; d a label whose marker is gone - the
// follower's grabs, searches and CPU while it is up and after it went down;
// g without duplication: the box by GDI, and a GDI grab of the scan's area
// alone and beside a follower on GDI
int timing(const std::vector<std::string>& args) {
    const int w = args.size() > 1 ? std::atoi(args[1].c_str()) : 114;
    const int h = args.size() > 2 ? std::atoi(args[2].c_str()) : 75;
    const int n = args.size() > 3 ? std::atoi(args[3].c_str()) : 600;
    const std::string parts = args.size() > 4 ? args[4] : "bsd";
    // how far apart the scan's grabs are (the app's looks: about 300 ms)
    const int apartMs = args.size() > 5 ? std::max(50, std::atoi(args[5].c_str())) : 300;
    const auto tick = std::chrono::microseconds(16667);
    SCMiner::ScreenCapture capture;
    cv::Rect screen(0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
    if (auto viewport = SCMiner::ScreenCapture::gameViewport()) screen = *viewport;
    const cv::Rect box(screen.x + (screen.width - w) / 2, screen.y + screen.height / 3, w, h);
    const cv::Rect plateAt(box.x + w / 2 - 32, box.y + h / 2 - 12, 64, 25);
    std::uint64_t frame = 0;
    cv::Mat first = capture.grabBox(box, &frame, tick);
    if (first.empty()) {
        // the first grab builds the duplication and may come back before a frame
        Sleep(200);
        first = capture.grabBox(box, &frame, tick);
        if (first.empty()) {
            std::cout << "no Desktop Duplication here - nothing to measure" << std::endl;
            return 1;
        }
    }
    const cv::Mat plate = first(plateAt - box.tl()).clone();
    std::cout << "screen " << rect(screen) << ", box " << rect(box) << ", parts " << parts << std::endl;

    if (parts.find('b') != std::string::npos) {
        // 1. the box alone, at the follower's pace
        Stats fresh, same, step;
        std::uint64_t last = frame;
        TickTimer timer;
        const double cpu0 = threadCpuMs();
        const auto began = Clock::now();
        auto next = began;
        for (int k = 0; k < n; k++) {
            next += tick;
            const auto t0 = Clock::now();
            const cv::Mat view = capture.grabBox(box, &frame, tick);
            const double ms = msSince(t0);
            (frame != last ? fresh : same).add(ms);
            last = frame;
            if (!view.empty()) {
                const auto t1 = Clock::now();
                ML::followStep(view, box.tl(), plate, plateAt);
                step.add(msSince(t1));
            }
            timer.waitUntil(next);
        }
        const double seconds = msSince(began) / 1000.0;
        std::cout << "box grab, a new frame:  " << fresh.text() << " ms\nbox grab, nothing new:  " << same.text()
                  << " ms\nfollow step on it:      " << step.text() << " ms\nbox alone: " << n << " grabs in "
                  << std::setprecision(3) << seconds << " s, the screen new " << std::setprecision(3)
                  << fresh.v.size() / seconds << " times a second, CPU " << (threadCpuMs() - cpu0) / seconds
                  << " ms a second" << std::endl;
    }

    if (parts.find('s') != std::string::npos) {
        // 2. the scan's grab of its area every apartMs, by turns alone (the
        //    follower paused, as with no label up) and with the follower
        //    taking its box at 60 a second beside it - in the order
        //    alone, beside, beside, alone, so that a drift hits both alike
        int margin = 0;
        const SCMiner::CaptureRegion aim = SCMiner::Application::defaultAimBox(screen, &margin);
        const cv::Rect areaRect =
            cv::Rect(aim.x - margin, aim.y - margin, aim.width + 2 * margin, aim.height + 2 * margin) & screen;
        SCMiner::CaptureRegion area;
        area.x = areaRect.x;
        area.y = areaRect.y;
        area.width = areaRect.width;
        area.height = areaRect.height;
        const int looks = std::max(10, n / 20);
        std::atomic<bool> stop{false}, following{false};
        std::atomic<long long> grabs{0}, fresh{0};
        std::atomic<double> cpuMs{0.0};
        std::thread follower([&] {
            TickTimer timer;
            std::uint64_t f = 0, lastF = 0;
            auto next = Clock::now();
            while (!stop) {
                if (!following) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(5));
                    next = Clock::now();
                    continue;
                }
                next += tick;
                const cv::Mat view = capture.grabBox(box, &f, tick);
                grabs++;
                if (!view.empty() && f != lastF) {
                    lastF = f;
                    fresh++;
                    ML::followStep(view, box.tl(), plate, plateAt);
                }
                timer.waitUntil(next);
            }
            cpuMs = threadCpuMs();
        });
        Stats alone, beside;
        int aloneWaited = 0, besideWaited = 0;
        double besideSeconds = 0.0;
        for (int k = 0; k < 2 * looks; k++) {
            const bool with = (k % 4) == 1 || (k % 4) == 2;
            following = with;
            const auto t = Clock::now();
            std::this_thread::sleep_for(std::chrono::milliseconds(apartMs));
            const auto t0 = Clock::now();
            capture.captureRegion(area);
            const double ms = msSince(t0);
            if (with) besideSeconds += std::chrono::duration<double>(Clock::now() - t).count();
            (with ? beside : alone).add(ms);
            if (ms >= 12.0) (with ? besideWaited : aloneWaited)++;
        }
        following = false;
        stop = true;
        follower.join();
        std::cout << "scan grab " << rect(areaRect) << ", by turns " << apartMs << " ms apart:\n  alone:           "
                  << alone.text() << " ms, " << aloneWaited << " waited (12 ms and more)\n  beside follower: "
                  << beside.text() << " ms, " << besideWaited << " waited\n  follower: " << grabs.load()
                  << " grabs in " << std::setprecision(3) << besideSeconds << " s, the screen new "
                  << fresh.load() / std::max(0.001, besideSeconds) << " times a second, CPU "
                  << cpuMs.load() / std::max(0.001, besideSeconds) << " ms a second ("
                  << cpuMs.load() / std::max(0.001, besideSeconds) / 10.0 << " % of one core)" << std::endl;
    }

    if (parts.find('g') != std::string::npos) {
        // 4. GDI, as where Desktop Duplication is not to be had
        int margin = 0;
        const SCMiner::CaptureRegion aim = SCMiner::Application::defaultAimBox(screen, &margin);
        const cv::Rect areaRect =
            cv::Rect(aim.x - margin, aim.y - margin, aim.width + 2 * margin, aim.height + 2 * margin) & screen;
        Stats gdiBox, gdiStep;
        {
            TickTimer timer;
            const double cpu0 = threadCpuMs();
            const auto began = Clock::now();
            auto next = began;
            const int count = std::max(60, n / 2);
            for (int k = 0; k < count; k++) {
                next += tick;
                const auto t0 = Clock::now();
                const cv::Mat view = SCMiner::ScreenCapture::grabBoxGdi(box);
                gdiBox.add(msSince(t0));
                if (!view.empty()) {
                    const auto t1 = Clock::now();
                    ML::followStep(view, box.tl(), plate, plateAt);
                    gdiStep.add(msSince(t1));
                }
                timer.waitUntil(next);
            }
            const double seconds = msSince(began) / 1000.0;
            std::cout << "GDI box grab:           " << gdiBox.text() << " ms\nfollow step on it:      "
                      << gdiStep.text() << " ms\nGDI follower: " << count << " grabs in " << std::setprecision(3)
                      << seconds << " s, CPU " << (threadCpuMs() - cpu0) / seconds << " ms a second ("
                      << (threadCpuMs() - cpu0) / seconds / 10.0 << " % of one core)" << std::endl;
        }
        const int looks = std::max(10, n / 20);
        std::atomic<bool> stop{false}, following{false};
        std::thread follower([&] {
            TickTimer timer;
            auto next = Clock::now();
            while (!stop) {
                if (!following) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(5));
                    next = Clock::now();
                    continue;
                }
                next += tick;
                const cv::Mat view = SCMiner::ScreenCapture::grabBoxGdi(box);
                if (!view.empty()) ML::followStep(view, box.tl(), plate, plateAt);
                timer.waitUntil(next);
            }
        });
        Stats alone, beside;
        for (int k = 0; k < 2 * looks; k++) {
            const bool with = (k % 4) == 1 || (k % 4) == 2;
            following = with;
            std::this_thread::sleep_for(std::chrono::milliseconds(apartMs));
            const auto t0 = Clock::now();
            SCMiner::ScreenCapture::grabBoxGdi(areaRect);
            (with ? beside : alone).add(msSince(t0));
        }
        stop = true;
        follower.join();
        std::cout << "GDI grab of the scan's area " << rect(areaRect) << ":\n  alone:               " << alone.text()
                  << " ms\n  beside GDI follower: " << beside.text() << " ms" << std::endl;
    }

    if (parts.find('d') != std::string::npos) {
        // 3. a label whose marker is not on the screen (a picture of noise):
        //    the follower's own loop - wide searches for half a second, then
        //    down, and while down only what the label's thread does then
        //    (wake every IDLE 100 ms, nothing to do)
        cv::Mat absent(plate.size(), plate.type());
        cv::randu(absent, cv::Scalar::all(0), cv::Scalar::all(256));
        long long upGrabs = 0, upSearches = 0, downGrabs = 0, downSearches = 0;
        double upSeconds = 0.0, downSeconds = 0.0, upCpu = 0.0, downCpu = 0.0;
        std::thread follower([&] {
            TickTimer timer;
            ML::Follower f;
            const auto began = Clock::now();
            auto secondsNow = [&] { return std::chrono::duration<double>(Clock::now() - began).count(); };
            const double cpu0 = threadCpuMs();
            f.sighted(plateAt, secondsNow());
            std::uint64_t fr = 0;
            double downAt = -1.0, cpuDown = 0.0;
            auto next = Clock::now();
            while (secondsNow() < 4.0) {
                next += tick;
                const double now = secondsNow();
                if (const auto b = f.searchNow(now, screen)) {
                    const cv::Mat view = capture.grabBox(*b, &fr, tick);
                    (downAt < 0 ? upGrabs : downGrabs)++;
                    if (!view.empty() && view.size() == b->size()) {
                        (downAt < 0 ? upSearches : downSearches)++;
                        f.stepped(ML::followStep(view, b->tl(), absent, f.plate()), secondsNow());
                    }
                    timer.waitUntil(next);
                } else {
                    if (downAt < 0) {
                        downAt = now;
                        cpuDown = threadCpuMs();
                    }
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));   // as the label's thread idles
                    next = Clock::now();
                }
            }
            const double end = secondsNow(), cpuEnd = threadCpuMs();
            upSeconds = downAt < 0 ? end : downAt;
            downSeconds = downAt < 0 ? 0.0 : end - downAt;
            upCpu = (downAt < 0 ? cpuEnd : cpuDown) - cpu0;
            downCpu = downAt < 0 ? 0.0 : cpuEnd - cpuDown;
        });
        follower.join();
        std::cout << "label up, marker gone: " << upGrabs << " grabs, " << upSearches << " searches in "
                  << std::setprecision(3) << upSeconds << " s, CPU " << upCpu << " ms\nlabel down: " << downGrabs
                  << " grabs, " << downSearches << " searches in " << downSeconds << " s, CPU " << downCpu
                  << " ms (" << (downSeconds > 0 ? downCpu / downSeconds / 10.0 : 0.0) << " % of one core)"
                  << std::endl;
    }
    return 0;
}

}  // namespace

int runLabelReplay(const std::vector<std::string>& args) {
    if (args.empty()) {
        std::cout << "--labelreplay <frames...> | --labelreplay timing [w h n [parts [apart-ms]]]" << std::endl;
        return 2;
    }
    if (args[0] == "timing") return timing(args);
    return replay(args);
}

#endif
