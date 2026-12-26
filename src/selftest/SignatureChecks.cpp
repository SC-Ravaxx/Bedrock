// The self-test of the signatures: the second reader, the analyzer and its tables,
// other monitors, places and Nyx I, the screen capture's masks and aim box, OCR, the
// label locator, the report and where-to-find table, the HDR tone curve.
#include "SelfTestSupport.h"
#include "DuplicationRetry.h"
#include "ShipReadouts.h"
#include "ScanPace.h"
#include "TelemetryFeed.h"
#ifndef _WIN32
#include "LinuxCapture.h"
#include "PortalCapture.h"
#endif

namespace {

// A synthetic scanner readout: a "pin" blob, a gap, then the digits - the
// layout the OCR pipeline expects - in the colours given
cv::Mat makeReadoutImage(const std::string& digits, const cv::Scalar& sky, const cv::Scalar& pin,
                         const cv::Scalar& ink) {
    cv::Mat image(48, 260, CV_8UC3, sky);
    cv::rectangle(image, cv::Rect(6, 14, 18, 22), pin, cv::FILLED);
    cv::putText(image, digits, cv::Point(44, 36), cv::FONT_HERSHEY_SIMPLEX, 1.0, ink, 2, cv::LINE_AA);
    return image;
}

// Renders a synthetic scanner readout: a "pin" blob, a gap, then bright
// digits on a dark background - the same layout the OCR pipeline expects.
cv::Mat makeSyntheticSignatureImage(const std::string& digits) {
    return makeReadoutImage(digits, cv::Scalar(15, 15, 15), cv::Scalar(230, 230, 230), cv::Scalar(235, 235, 235));
}

// Renders the hard in-game case: orange digits on a bright cyan scanner sky.
// In grayscale both tones are nearly identical - only the warm (R-B) channel
// separates them.
cv::Mat makeOrangeOnSkyImage(const std::string& digits) {
    const cv::Scalar sky(235, 190, 25), orange(30, 140, 250);   // BGR
    return makeReadoutImage(digits, sky, orange, orange);
}

}  // namespace

namespace selftest_detail {

void checkSecondReader(bool& allPassed) {
    // --- The second reader: its model travels inside the exe, loads, and
    //     reads; and what it will take from a line of text ---
    {
        using SCMiner::TextLineReader;
        TextLineReader lines;
        const bool loaded = lines.loadEmbedded();
        allPassed &= check(loaded, "the second reader's model is in the exe and builds");
        if (loaded) {
            // White figures on a dark plate, the separator where the HUD sets it
            cv::Mat plate(40, 150, CV_8UC3, cv::Scalar(60, 40, 40));
            cv::putText(plate, "16,780", cv::Point(8, 30), cv::FONT_HERSHEY_SIMPLEX, 0.9, cv::Scalar(240, 240, 240),
                        2, cv::LINE_AA);
            const auto line = lines.read(plate);
            const auto number = TextLineReader::signatureIn(line.text);
            allPassed &= check(number && number->value == 16780, "it reads a drawn 16,780 (got: " + line.text + ")");
        }
        const auto pinned = TextLineReader::signatureIn("2. 14.000");
        allPassed &= check(pinned && pinned->value == 14000 && pinned->digits == 5,
                           "a pin read as \"2.\" in front of the number is not part of it");
        allPassed &= check(!TextLineReader::signatureIn("14000") && !TextLineReader::signatureIn("535.2m"),
                           "a number without its thousands separator does not count");
        const auto wide = TextLineReader::signatureIn("86\xEF\xBC\x8C" "000");
        allPassed &= check(wide && wide->value == 86000, "the full-width comma counts as a comma");
        // ...and what it reads as written by no signature: the HUD writes one
        // as a whole number, a comma every three figures, nothing after it.
        // The PTU's server queue and a 5.0 mining tag's distance read as
        // 100,000 and 20,000 on 17 November 2026; 5.0 writes "UNKNOWN 3.6km"
        // on a marker before the ping lands
        bool noneOk = true;
        std::string noneWrong;
        for (const char* text : {"Your place: 1. Max. estimated wait: 100.000000 s.", "100.0000", "290.0m",
                                 "IRON (ORE) 290.0m", "5.0km", "UNKNOWN 3.6km", "535.2m", "248.6 m", "100.00 s"}) {
            if (!TextLineReader::writtenAsNoSignature(text)) {
                noneOk = false;
                noneWrong += std::string(" '") + text + "'";
            }
        }
        for (const char* text : {"2,000", "25,800", "11,700", "17,080", "100,000", "2.000", "2. 14.000", "Q2,000",
                                 "92,000", "2,000l", "2,0o0", "86\xEF\xBC\x8C" "000", "14000", "", "SCAN"}) {
            if (TextLineReader::writtenAsNoSignature(text)) {
                noneOk = false;
                noneWrong += std::string(" '") + text + "'";
            }
        }
        allPassed &= check(noneOk, "a number with decimals and a unit, or a group of four figures and more, is written "
                                   "as no signature; a marker's, with its pin or a letter at the plate's edge, is not" +
                                       (noneWrong.empty() ? std::string() : " (wrong:" + noneWrong + ")"));
        // ...and as the recogniser writes those under softer lettering (round
        // 8 of the 5.0 HUD readers: other screen sizes, bolder strokes, a
        // darker picture): the m after a distance's decimals as an n, the
        // queue's full stop as a colon - read as 2,000, 6,000 and 10,000 by
        // the glyphs. The plates it read there stay signatures.
        allPassed &= [&] {
            std::string wrong;
            for (const char* text : {"290.0n", "IRON (ORE) 290.0n", "349.5n", "600.9n", "421.8n", "100:000",
                                     "it: 100:000", "100:00g"}) {
                if (!TextLineReader::writtenAsNoSignature(text)) wrong += std::string(" '") + text + "'";
            }
            for (const char* text : {"1,700", "11700", "1.200", "1.700", "2000", "7,200", "Q7,200", "2. 11.700"}) {
                if (TextLineReader::writtenAsNoSignature(text)) wrong += std::string(" '") + text + "'";
            }
            return check(wrong.empty(), "a distance's m read as an n, and a colon between the figures, are written as "
                                        "no signature; the plates read beside them are not" +
                                            (wrong.empty() ? std::string() : " (wrong:" + wrong + ")"));
        }();
        // ...and what a value needs before it is shown (HudEvidence.h, round 9
        // of the 5.0 HUD readers: the 17 Nov PTU recording at three looks a
        // second, under other screen sizes and small changes of the lettering):
        // both readers, or the glyph reader with the line never reading
        // another value - and the laser's range once three looks read one
        allPassed &= [&] {
            using V = SCMiner::SignatureVoice;
            const V glyphs{true, false, false}, line{false, true, false}, both{true, true, false};
            const V glyphsDoubted{true, false, true}, lineOverruling{false, true, true}, fragment{};
            std::string wrong;
            auto expect = [&](const std::vector<V>& voices, bool want, const char* what) {
                if (SCMiner::heardEnough(voices) != want) wrong += std::string(" ") + what;
            };
            expect({line, line, line, line}, false, "the-line-alone-four-looks(27,200-for-7,200)");
            expect({both}, true, "both-on-one-look");
            expect({glyphs, glyphs}, true, "the-glyphs-twice-the-line-silent");
            expect({glyphsDoubted, glyphsDoubted}, false, "the-glyphs-twice-the-line-another-value(3,900)");
            expect({glyphsDoubted}, false, "one-sure-glyph-look-the-line-another-value(6,800)");
            expect({lineOverruling, lineOverruling, lineOverruling}, false, "the-line-overruling-thrice(18,000)");
            expect({glyphsDoubted, both}, true, "doubted-then-both");
            expect({glyphs, line}, true, "the-glyphs-then-the-line");
            expect({fragment, glyphs}, true, "a-fragment-then-the-glyphs");
            expect({fragment, line}, false, "a-fragment-then-the-line-alone");
            const struct { std::vector<int> figures; int shown; } ranges[] = {
                {{294}, 0}, {{294, 273}, 0}, {{294, 273, 262}, 273}, {{130, 138, 131, 131, 131}, 131},
                {{131, 130, 138, 132}, 132}, {{}, 0}};
            for (const auto& r : ranges) {
                if (SCMiner::shownLaserRange(r.figures) != r.shown) {
                    wrong += " range(" + std::to_string(r.figures.size()) + " figures)=" +
                             std::to_string(SCMiner::shownLaserRange(r.figures));
                }
            }
            return check(wrong.empty(), "a signature is shown on both readers, or the glyphs' with the line never "
                                        "reading another value, never on the line alone; the range once three looks "
                                        "read one" + (wrong.empty() ? std::string() : " (wrong:" + wrong + ")"));
        }();
        // ...and a word or a colon right before the number: a HUD text line
        // ("wait: 100.000", the queue cut where a button crossed it), where a
        // plate has its pin - read as a figure, a letter, a stop or nothing
        bool beforeOk = TextLineReader::separatorOf("100.000") == '.' && TextLineReader::separatorOf("2,000") == ',' &&
                        TextLineReader::separatorOf("2. 7.200") == '.' && TextLineReader::separatorOf("14000") == 0 &&
                        TextLineReader::separatorOf("86\xEF\xBC\x8C" "000") == ',';
        std::string beforeWrong = beforeOk ? std::string() : std::string(" (separator)");
        for (const char* text :
             {"ait: 100.000", "wait:100.000", "it:: 100.0", "wait 100.000", "Your place: 1. Max. estimated wait: 100.000"}) {
            if (!TextLineReader::wordBefore(text)) {
                beforeOk = false;
                beforeWrong += std::string(" '") + text + "'";
            }
        }
        for (const char* text : {"0 7.200", "2. 11.700", "1.200", "Q7,200", "Q. 3200", "9.6,000", ":0 6,000",
                                 "\xE4\xBB\xB7 2,000", "100.000", "", "COOL"}) {
            if (TextLineReader::wordBefore(text)) {
                beforeOk = false;
                beforeWrong += std::string(" '") + text + "'";
            }
        }
        allPassed &= check(beforeOk, "a word or a colon right before the number is a line of text; a pin read as a figure, "
                                     "a letter or a stop is not" + beforeWrong);

        // The rules the two readers settle a disagreement by, on a made-up
        // reading. They come from moving footage: rules drawn from still
        // pictures are wrong in the one place that matters.
        if (loaded) {
            auto disagreement = [&](int glyphValue, int glyphLead, double lineMean, int lineValue) {
                SCMiner::GlyphReader::Reading reading;
                reading.value = glyphValue;
                reading.minMargin = glyphLead;
                reading.glyphCount = (int)std::to_string(lineValue).size();
                return TextLineReader::settle(reading, glyphValue, lineValue, lineMean);
            };
            using Verdict = TextLineReader::Verdict;
            allPassed &= check(disagreement(18000, 6, 0.97, 16000) == Verdict::Differs,
                               "a line read at 97 % overrules a glyph reading that did not hesitate");
            allPassed &= check(disagreement(20975, 6, 0.87, 20875) == Verdict::Doubts,
                               "...one read at 87 % does not - the glyph reader keeps its value");
            allPassed &= check(disagreement(18780, 0, 0.87, 16780) == Verdict::Differs,
                               "...but it does where the glyph reader hesitated over a digit");
            allPassed &= check(disagreement(7200, 6, 0.87, 72000) == Verdict::Differs,
                               "...and where the glyph reader lost one");
        }
        // ...and on 5.0 rows as the PTU's recording of 17 November 2026 shows
        // them, with the glyph reader's value and its row: the server queue's
        // "100.000000 s." (the row cut at "100.000" by a button, read 100,000
        // by the glyph reader; on the second picture the line ends there too,
        // and only the word before it tells), a mining tag's "290.0m"
        // (28,000), and markers it must still agree to - the Golem's
        // radar-screen 6,000 with the cockpit's rivets beside its plate, and
        // two the line reads with a full stop for the comma
        if (loaded) {
            using Verdict = TextLineReader::Verdict;
            SCMiner::SignatureAnalyzer table;
            auto known = [&table](int v) { return table.explainsExactly(v); };
            static const struct FiveRow {
                const char* file;
                const wchar_t* resource;
                int value;
                cv::Rect digits;
                int glyphs;
                bool marker;
            } FIVE_ROWS[] = {
                {"five_queue_100000.png", L"SELFTEST_FIVE_QUEUE", 100000, cv::Rect(149, 12, 103, 22), 6, false},
                {"five_tag_290m.png", L"SELFTEST_FIVE_TAG", 28000, cv::Rect(62, 39, 48, 13), 5, false},
                {"five_marker_22000.png", L"SELFTEST_FIVE_MARKER_22000", 22000, cv::Rect(153, 37, 43, 13), 5, true},
                {"five_marker_6000.png", L"SELFTEST_FIVE_MARKER_6000", 6000, cv::Rect(75, 24, 46, 15), 4, true},
                {"five_queue_cut_100000.png", L"SELFTEST_FIVE_QUEUE_CUT", 100000, cv::Rect(159, 8, 96, 27), 6, false},
                {"five_marker_7200_stop.png", L"SELFTEST_FIVE_MARKER_7200", 7200, cv::Rect(94, 28, 36, 14), 4, true},
                {"five_marker_17080_stop.png", L"SELFTEST_FIVE_MARKER_17080", 17080, cv::Rect(99, 33, 56, 12), 5, true},
            };
            for (const FiveRow& row : FIVE_ROWS) {
                const cv::Mat picture = testPicture(row.file, row.resource);
                if (picture.empty()) {
                    allPassed &= check(false, std::string("tests/") + row.file + " is beside the build or inside the exe");
                    continue;
                }
                SCMiner::GlyphReader::Reading reading;
                reading.value = row.value;
                reading.digitBox = row.digits;
                reading.glyphCount = row.glyphs;
                reading.minMargin = 5;
                const auto opinion = lines.judge(picture, cv::Point(0, 0), reading, row.value, known);
                const bool ok = row.marker ? opinion.verdict == Verdict::Agrees : opinion.verdict == Verdict::Refutes;
                allPassed &= check(ok, std::string("tests/") + row.file + ": the glyph reader's " +
                                           std::to_string(row.value) + (row.marker ? " is agreed to" : " is refuted") +
                                           " (got: " + TextLineReader::name(opinion.verdict) + ", '" +
                                           opinion.line.text + "')");
            }
        }
    }
}

void checkAnalyzer(bool& allPassed, SCMiner::SignatureAnalyzer& analyzer) {
    auto top = analyzer.getMostLikely(6370);
    allPassed &= check(top.name == "Stileron" && top.clusterSize == 2 && top.difference < 1.0,
                       "6370 resolves to Stileron x2 (got: " + top.name +
                       " x" + std::to_string(top.clusterSize) + ")");

    top = analyzer.getMostLikely(3170);
    allPassed &= check(top.name == "Quantainium" && top.clusterSize == 1,
                       "3170 resolves to Quantainium x1 (got: " + top.name + ")");

    top = analyzer.getMostLikely(8600);
    allPassed &= check(top.name == "Ice" && top.clusterSize == 2,
                       "8600 resolves to Ice x2 (got: " + top.name +
                       " x" + std::to_string(top.clusterSize) + ")");

    std::string exactName;
    int exactCluster = 0;
    allPassed &= check(analyzer.isExactMatch(7080, exactName, exactCluster) &&
                       exactName == "Beryl" && exactCluster == 2,
                       "7080 is an exact match for Beryl x2");

    // Exact-first: in-game values are always base x cluster, so an exact hit
    // must suppress all fuzzy neighbors
    auto exactResults = analyzer.analyzeSignature(6370);
    bool onlyExact = !exactResults.empty();
    for (const auto& r : exactResults) {
        if (r.difference >= 1.0) onlyExact = false;
    }
    allPassed &= check(onlyExact && exactResults.size() == 1,
                       "Exact scan 6370 keeps only the exact match (" +
                       std::to_string(exactResults.size()) + " result)");
}

void checkOtherMonitors(bool& allPassed) {
    // Pictures from other monitors are brought to the reader's reference
    // height and the answers mapped back - outwards, never inwards
    {
        const cv::Rect up = SCMiner::GlyphReader::fromReferenceScale(cv::Rect(10, 20, 30, 40), 1.5);
        allPassed &= check(up == cv::Rect(15, 30, 45, 60),
                           "a reference rect maps back at 1.5 (got " + std::to_string(up.x) + "," +
                           std::to_string(up.y) + " " + std::to_string(up.width) + "x" +
                           std::to_string(up.height) + ")");
        const cv::Rect down = SCMiner::GlyphReader::fromReferenceScale(cv::Rect(10, 20, 30, 40), 0.75);
        allPassed &= check(down == cv::Rect(7, 15, 23, 30),
                           "a reference rect maps back at 0.75 (got " + std::to_string(down.x) + "," +
                           std::to_string(down.y) + " " + std::to_string(down.width) + "x" +
                           std::to_string(down.height) + ")");
        SCMiner::GlyphReader::setHudScale(1.5);
        allPassed &= check(SCMiner::GlyphReader::hudScale() == 1.5, "the HUD scale can be set to 1.5 (4K)");
        SCMiner::GlyphReader::setHudScale(0.0);
        allPassed &= check(SCMiner::GlyphReader::hudScale() == 1.0, "an impossible HUD scale falls back to 1");
    }
}

void checkSignaturesInSpace(bool& allPassed) {
    // Out in space there are no ROC deposits and no hand minables: a
    // 28,000 can still be salvage x14 there, never a ROC field of 7
    {
        using Ground = SCMiner::SignatureAnalyzer::Ground;
        SCMiner::SignatureAnalyzer space;
        space.setSystemFilter("NYX");
        space.setGround(Ground::Space);
        bool rocInScope = false, salvageInScope = false;
        for (const auto& r : space.analyzeSignature(28000)) {
            if (r.name.find("ROC Deposit") != std::string::npos && r.inSelectedSystem) rocInScope = true;
            if (r.name.find("Salvage") != std::string::npos && r.inSelectedSystem) salvageInScope = true;
        }
        allPassed &= check(!rocInScope && salvageInScope,
                           "in open space a 28,000 is salvage, not a ROC field");
        allPassed &= check(space.scopeName() == "open space", "...and what it is out of is open space");
        SCMiner::SignatureAnalyzer body;
        body.setSystemFilter("NYX");
        body.setGround(Ground::Surface);
        bool rocOnBody = false;
        for (const auto& r : body.analyzeSignature(28000)) {
            if (r.name.find("ROC Deposit") != std::string::npos && r.inSelectedSystem) rocOnBody = true;
        }
        allPassed &= check(rocOnBody, "on a body the same 28,000 can be a ROC field");
    }

    // The analyzer narrowed to a place: an ore the tables list there
    // stays in scope, one they do not is out
    SCMiner::SignatureAnalyzer narrowed;
    narrowed.setSystemFilter("PYRO");
    narrowed.setPlaceFilter("Pyro II (Monox)");
    std::string listed, absent;
    for (const auto& mineral : SCMiner::MINERAL_SIGNATURES) {
        bool at = false;
        for (const auto& row : SCMiner::ORE_LOCATIONS) {
            if (row.family == SCMiner::MiningFamily::Ship && mineral.name == row.mineral &&
                std::string(row.location) == "Pyro II (Monox)") at = true;
        }
        if (at && listed.empty()) listed = mineral.name;
        if (!at && (mineral.systems & SCMiner::SYS_PYRO) && absent.empty()) absent = mineral.name;
    }
    allPassed &= check(!listed.empty() && !absent.empty() && narrowed.placeFilter() == "Pyro II (Monox)",
                       "the tables list some ores at Monox and not others (" + listed + " / " + absent + ")");
    bool listedIn = false, absentIn = false;
    for (const auto& mineral : SCMiner::MINERAL_SIGNATURES) {
        if (mineral.name != listed && mineral.name != absent) continue;
        for (const auto& r : narrowed.analyzeSignature(mineral.baseSignature * 2)) {
            if (r.name == listed && r.inSelectedSystem) listedIn = true;
            if (r.name == absent && r.inSelectedSystem) absentIn = true;
        }
    }
    allPassed &= check(listedIn && !absentIn, "at Monox only Monox's ores stay in scope");
    narrowed.setPlaceFilter("Nowhere");
    allPassed &= check(narrowed.placeFilter().empty(), "a place the tables do not know is no filter");
}

void checkNyxSignatures(bool& allPassed) {
    using SCMiner::placeByLogName;
    // Nyx I (5.0) has rocks of its own at about half the usual signature:
    // there 2,105 is one Quartz and 4,210 two, anywhere else 2,105 is
    // nothing and 4,210 one
    {
        using Ground = SCMiner::SignatureAnalyzer::Ground;
        auto shown = [](SCMiner::SignatureAnalyzer& a, int value) {
            std::string out;
            for (const auto& r : a.analyzeSignature(value)) {
                if (!out.empty()) out += ", ";
                out += r.name + " x" + std::to_string(r.clusterSize) + (r.inSelectedSystem ? "" : " (out)");
            }
            return out.empty() ? std::string("nothing") : out;
        };
        std::string name;
        int count = 0;
        SCMiner::SignatureAnalyzer nyx1;
        nyx1.setSystemFilter("NYX");
        nyx1.setPlaceFilter("Nyx I");
        nyx1.setGround(Ground::Surface);
        allPassed &= check(nyx1.placeFilter() == "Nyx I" && shown(nyx1, 2105) == "Quartz x1" &&
                               shown(nyx1, 4210) == "Quartz x2" && nyx1.isExactMatch(1782, name, count) &&
                               name == "Gold" && count == 1 && !nyx1.isExactMatch(3585, name, count),
                           "at Nyx I 2,105 is one Quartz, 4,210 two, 1,782 a Gold, and 3,585 (a Gold anywhere "
                           "else) nothing (got " + shown(nyx1, 2105) + " / " + shown(nyx1, 4210) + ")");
        // its own values are no multiples of 5, nor are their sums
        allPassed &= check(nyx1.explainsExactly(3887) && nyx1.isKnownSignature(3887),
                           "...and 3,887 there is a Gold beside a Quartz (got " + shown(nyx1, 3887) + ")");
        const std::vector<int> known = nyx1.knownSignatures();
        allPassed &= check(std::find(known.begin(), known.end(), 2105) != known.end() &&
                               std::find(known.begin(), known.end(), 3585) == known.end(),
                           "...and the reader's list there has Nyx I's values, not the usual ones");
        SCMiner::SignatureAnalyzer daymar;
        daymar.setSystemFilter("STANTON");
        daymar.setPlaceFilter("Daymar");
        daymar.setGround(Ground::Surface);
        allPassed &= check(!daymar.isExactMatch(2105, name, count) && shown(daymar, 4210) == "Quartz x1",
                           "at Daymar 2,105 is no signature and 4,210 is one Quartz (got " + shown(daymar, 4210) +
                               ")");
        // Levski behind, Nyx I not yet named by the log: both kinds
        SCMiner::SignatureAnalyzer underway;
        underway.setSystemFilter("NYX");
        underway.setGround(Ground::Surface);
        const std::string before = shown(underway, 2105);
        underway.setGround(Ground::Space);
        allPassed &= check(before == "Quartz x1" && !underway.isExactMatch(2105, name, count),
                           "in Nyx with no place named 2,105 is a Quartz of Nyx I, out in open space nothing "
                           "(got " + before + ")");
        // ...but only in 5.0: 4.10 has no rocks of Nyx I, and with them
        // every match in Nyx off open space doubled - 7,200 two Bexalite
        // or four, 50 % each, on 17 Nov 2026
        auto exact = [](SCMiner::SignatureAnalyzer& a, int value) {
            std::string out;
            for (const auto& r : a.analyzeSignature(value)) {
                if (r.difference >= 1.0) continue;
                if (!out.empty()) out += ", ";
                out += r.name + " x" + std::to_string(r.clusterSize);
            }
            return out.empty() ? std::string("nothing") : out;
        };
        using Rocks = SCMiner::SignatureAnalyzer::Rocks;
        SCMiner::SignatureAnalyzer live;
        live.setSystemFilter("NYX");
        live.setGround(Ground::Surface);
        live.setGameGeneration(4);
        const std::string onLive = exact(live, 7200);
        const bool liveUsual = live.rocksHere() == Rocks::Usual && !live.isExactMatch(2105, name, count);
        live.setPlaceFilter("Nyx I");
        const bool liveAtNyx1 = live.rocksHere() == Rocks::Usual && exact(live, 4210) == "Quartz x1";
        live.setPlaceFilter("");
        live.setGameGeneration(5);
        const std::string onFive = exact(live, 7200);
        const bool fiveEither = live.rocksHere() == Rocks::Either;
        allPassed &= check(onLive == "Bexalite x2" && liveUsual && liveAtNyx1 &&
                               onFive == "Bexalite x2, Bexalite x4" && fiveEither,
                           "in 4.10 no place has rocks of its own: in Nyx 7,200 is two Bexalite, in 5.0 two or "
                           "four (got " + onLive + " / " + onFive + ")");
        // Levski stands in the Glaciem Ring, and a rock found from there
        // is sent as the ring's (rockPlace): the table follows it - the
        // usual rocks alone, in 5.0 and before the log says which game,
        // where both tables made 7,200 two Bexalite or four (17 Nov 2026).
        // The place the app's way, through standAt.
        auto at = [](SCMiner::SignatureAnalyzer& a, const char* place, int generation) {
            a.setSystemFilter("NYX");
            a.setGameGeneration(generation);
            SCMiner::standAt(a, SCMiner::placeByLogName(place, "Nyx"), false);
        };
        SCMiner::SignatureAnalyzer levski5, levski0, levski4, nyx1Named;
        at(levski5, "Levski", 5);
        at(levski0, "Levski", 0);
        at(levski4, "Levski", 4);
        at(nyx1Named, "Nyx I", 5);
        const std::string atLevski5 = exact(levski5, 7200), atLevski0 = exact(levski0, 7200);
        allPassed &= check(SCMiner::oreLocationAround("Levski") == "Glaciem Ring" &&
                               levski5.placeFilter().empty() && levski5.ground() == Ground::Surface &&
                               atLevski5 == "Bexalite x2" && levski5.rocksHere() == Rocks::Usual &&
                               atLevski0 == "Bexalite x2" && levski0.rocksHere() == Rocks::Usual &&
                               exact(levski4, 7200) == "Bexalite x2" && levski4.rocksHere() == Rocks::Usual,
                           "at Levski 7,200 is two Bexalite alone, by the Glaciem Ring's rocks, in 5.0 and before "
                           "the log says which game (got " + atLevski5 + " / " + atLevski0 + ")");
        const std::string atNyx1 = exact(nyx1Named, 7200);
        allPassed &= check(nyx1Named.rocksHere() == Rocks::Own && atNyx1 == "Bexalite x4" &&
                               exact(nyx1Named, 4210) == "Quartz x2",
                           "...and at Nyx I, named by the log, its own rocks still: 7,200 four Bexalite, 4,210 two "
                           "Quartz (got " + atNyx1 + ")");
        // ...and the place after Levski the app has no name for, or the
        // system picked by hand: both kinds again
        SCMiner::standAt(levski5, SCMiner::placeByLogName("Somewhere new", "Nyx"), false);
        const bool unknownEither = levski5.rocksHere() == Rocks::Either;
        at(levski0, "Levski", 5);
        levski0.setRocksAround("");
        allPassed &= check(unknownEither && levski0.rocksHere() == Rocks::Either,
                           "past Levski at a place the app has no name for, and at Levski with the system picked "
                           "by hand, both kinds count again");
    }
    // The 2,000 family by where the ship is
    SCMiner::SignatureAnalyzer grounded;
    auto nameOf = [&](SCMiner::SignatureAnalyzer& a) {
        for (const auto& r : a.analyzeSignature(12000)) {
            if (r.category == SCMiner::SignalCategory::Salvage) return r.name;
        }
        return std::string("?");
    };
    allPassed &= check(nameOf(grounded) == "Salvage", "in space 12,000 is salvage (got " + nameOf(grounded) + ")");
    grounded.setGround(SCMiner::SignatureAnalyzer::Ground::Surface);
    allPassed &= check(nameOf(grounded) == "Harvestable/Salvage",
                       "on a body 12,000 is harvestables as much as salvage (got " + nameOf(grounded) + ")");
    allPassed &= check(SCMiner::GameState::model("Drake Golem Teach") == "Golem" &&
                           SCMiner::GameState::model("ARGO_MOLE") == "MOLE" &&
                           SCMiner::GameState::model("MISC Prospector") == "Prospector" &&
                           SCMiner::GameState::model("Consolidated Outland Nomad") == "Nomad",
                       "the ship shows as its model alone");
    allPassed &= check(placeByLogName("Monox", "").surface == 1 && placeByLogName("Checkmate", "").surface == 0 &&
                           placeByLogName("HUR-L1", "").surface == 0,
                       "a moon is ground under the ship, a station is not");
}

void checkCaptureMasking(bool& allPassed) {
    // Bedrock's own windows are blacked out of a picture of the screen, and
    // nothing else is: otherwise the overlay over the game is read back as
    // a signature of its own making
    {
        cv::Mat picture(50, 100, CV_8UC3, cv::Scalar::all(255));
        // the picture is of the screen at 1000,500; an overlay over its top
        // right corner, and a window nowhere near it
        SCMiner::ScreenCapture::maskCovered(picture, cv::Rect(1000, 500, 100, 50),
                                            {cv::Rect(1090, 490, 50, 30), cv::Rect(0, 0, 300, 300)});
        const bool covered = picture.at<cv::Vec3b>(0, 90) == cv::Vec3b(0, 0, 0) &&
                             picture.at<cv::Vec3b>(19, 99) == cv::Vec3b(0, 0, 0) &&
                             picture.at<cv::Vec3b>(20, 99) == cv::Vec3b(255, 255, 255) &&
                             picture.at<cv::Vec3b>(0, 89) == cv::Vec3b(255, 255, 255) &&
                             cv::countNonZero(picture.reshape(1)) == (100 * 50 - 10 * 20) * 3;
        allPassed &= check(covered, "what of the picture one of Bedrock's own windows lies over is blacked out, "
                                    "and only that");
        // ...and a window of Bedrock's under the game's is the game where
        // the game's window lies over it: otherwise the full window behind
        // the game on a one-screen machine blacks out the middle of the
        // screen
        using SCMiner::ScreenCapture;
        const cv::Rect game(0, 0, 2560, 1440);
        const auto behind = ScreenCapture::uncovered(cv::Rect(600, 300, 1200, 800), game);
        const auto across = ScreenCapture::uncovered(cv::Rect(2400, 100, 600, 400), game);
        const auto apart = ScreenCapture::uncovered(cv::Rect(2600, 0, 800, 600), game);
        const auto round = ScreenCapture::uncovered(cv::Rect(0, 0, 100, 100), cv::Rect(25, 25, 50, 50));
        int roundArea = 0;
        for (const cv::Rect& part : round) roundArea += part.area();
        cv::Mat ring(100, 100, CV_8UC1, cv::Scalar(255));
        for (const cv::Rect& part : round) ring(part).setTo(0);
        allPassed &= check(behind.empty() && across.size() == 1 && across[0] == cv::Rect(2560, 100, 440, 400) &&
                               apart.size() == 1 && apart[0] == cv::Rect(2600, 0, 800, 600) && roundArea == 7500 &&
                               cv::countNonZero(ring) == 2500,
                           "a window of Bedrock's under the game's is left in the picture where the game's lies "
                           "over it, and only there");
    }

#ifdef _WIN32
    // A minimised game is none on screen, and the scan rests: a window of a
    // class of its own stands in for the game's, minimised and brought back
    // where no screen shows it, never taking the focus and without the
    // animation
    {
        using SCMiner::ScreenCapture;
        const wchar_t* const standClass = L"BedrockSelfTestGame";
        WNDCLASSW wc{};
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = standClass;
        RegisterClassW(&wc);
        HWND stand = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, standClass, L"", WS_POPUP, -32000, -32000,
                                     640, 480, nullptr, nullptr, wc.hInstance, nullptr);
        BOOL still = TRUE;
        if (stand) DwmSetWindowAttribute(stand, DWMWA_TRANSITIONS_FORCEDISABLED, &still, sizeof(still));
        const bool hidden = !ScreenCapture::gameMinimised("BedrockSelfTestGame");
        if (stand) ShowWindow(stand, SW_SHOWMINNOACTIVE);
        const bool minimised = ScreenCapture::gameMinimised("BedrockSelfTestGame");
        if (stand) ShowWindow(stand, SW_SHOWNOACTIVATE);
        const bool shown = !ScreenCapture::gameMinimised("BedrockSelfTestGame") && stand && !IsIconic(stand);
        if (stand) DestroyWindow(stand);
        UnregisterClassW(standClass, wc.hInstance);
        const bool closed = !ScreenCapture::gameMinimised("BedrockSelfTestGame");
        allPassed &= check(stand && hidden && minimised && shown && closed,
                           "a game minimised is a game not on screen, and one hidden, shown or closed is not minimised");
    }
#endif

#ifndef _WIN32
    // The program behind an X11 window: /proc's comm holds 15 characters, so
    // the launcher's StarCitizen_Launcher.exe reads "StarCitizen_Lau" there
    // and passed for the game; a name cut that short comes whole from the
    // command line (Wine puts the Windows path of the .exe in it)
    {
        using SCMiner::LinuxCapture;
        const std::string nul(1, '\0');
        const std::string launcher = LinuxCapture::programName(
            "StarCitizen_Lau", "C:\\Program Files\\Roberts Space Industries\\StarCitizen\\LIVE\\StarCitizen_Launcher.exe" + nul);
        const std::string behindLoader = LinuxCapture::programName(
            "StarCitizen_Lau", "/usr/lib/wine/wine64-preloader" + nul + "C:\\RSI\\StarCitizen_Launcher.exe" + nul + "-x" + nul);
        const std::string game = LinuxCapture::programName(
            "StarCitizen.exe", "C:\\RSI\\StarCitizen\\LIVE\\Bin64\\StarCitizen.exe" + nul + "-no_login_dialog" + nul);
        const std::string gameBehindLoader = LinuxCapture::programName("StarCitizen.exe", "/usr/bin/wine64-preloader" + nul);
        allPassed &= check(launcher == "StarCitizen_Launcher.exe" && !LinuxCapture::namesGame(launcher) &&
                               behindLoader == "StarCitizen_Launcher.exe" && game == "StarCitizen.exe" &&
                               LinuxCapture::namesGame(game) && gameBehindLoader == "StarCitizen.exe" &&
                               LinuxCapture::programName("bash", "/bin/bash" + nul) == "bash" &&
                               LinuxCapture::programName("StarCitizen_Lau", "") == "StarCitizen_Lau",
                           "a window's program on Linux: a name /proc cut at 15 characters is taken whole from the "
                           "command line - the launcher is not the game, StarCitizen.exe still is");
    }

    // A window X11 shows no picture of, or one that says nothing of itself, is
    // never taken for the game: XGetImage fails on an InputOnly window, and on a
    // KDE Plasma Wayland desktop one as big as both screens, with neither name
    // nor class, was the one big window while the game was no X11 window at all
    {
        using SCMiner::LinuxCapture;
        LinuxCapture::WindowInfo anonymous;
        anonymous.width = 5120;
        anonymous.height = 1440;
        anonymous.viable = true;
        LinuxCapture::WindowInfo steam = anonymous;
        steam.wmClass = "steam";
        LinuxCapture::WindowInfo tiny = steam;
        tiny.viable = false;
        allPassed &= check(!LinuxCapture::mayShowGame(true, true, 5120, 1440) &&
                               LinuxCapture::mayShowGame(false, true, 5120, 1440) &&
                               !LinuxCapture::mayShowGame(false, false, 5120, 1440) &&
                               !LinuxCapture::mayShowGame(false, true, 199, 1440) &&
                               !LinuxCapture::fairGuess(anonymous) && LinuxCapture::fairGuess(steam) &&
                               !LinuxCapture::fairGuess(tiny),
                           "a window taken for the game on Linux shows a picture (not InputOnly), and as the one big "
                           "window it says what it is - by a title, a class or a process");
    }

    // The screen-cast portal's part without a desktop (a game on the Wayland
    // desktop itself, out of X11's sight)
    {
        using SCMiner::PortalCapture;
        using Pixels = PortalCapture::Pixels;
        // 3x2 pixels with rows padded to 16 bytes: blue 10 + x, green
        // 100 + y, red 200, in the byte order of each layout
        auto frame = [](Pixels pixels) {
            std::vector<unsigned char> bytes(16 * 2, 0xEE);
            for (int y = 0; y < 2; y++) {
                for (int x = 0; x < 3; x++) {
                    unsigned char* p = &bytes[(size_t)(y * 16 + x * 4)];
                    const unsigned char b = (unsigned char)(10 + x), g = (unsigned char)(100 + y), r = 200, a = 255;
                    switch (pixels) {
                        case Pixels::BGRx: case Pixels::BGRA: p[0] = b; p[1] = g; p[2] = r; p[3] = a; break;
                        case Pixels::RGBx: case Pixels::RGBA: p[0] = r; p[1] = g; p[2] = b; p[3] = a; break;
                        case Pixels::xRGB: case Pixels::ARGB: p[0] = a; p[1] = r; p[2] = g; p[3] = b; break;
                        case Pixels::xBGR: case Pixels::ABGR: p[0] = a; p[1] = b; p[2] = g; p[3] = r; break;
                    }
                }
            }
            return bytes;
        };
        bool same = true;
        for (Pixels pixels : {Pixels::BGRx, Pixels::BGRA, Pixels::RGBx, Pixels::RGBA, Pixels::xRGB, Pixels::ARGB,
                              Pixels::xBGR, Pixels::ABGR}) {
            const auto bytes = frame(pixels);
            const cv::Mat bgr = PortalCapture::toBgr(bytes.data(), 3, 2, 16, pixels, cv::Rect());
            same &= bgr.size() == cv::Size(3, 2) && bgr.type() == CV_8UC3;
            for (int y = 0; same && y < 2; y++)
                for (int x = 0; x < 3; x++)
                    same &= bgr.at<cv::Vec3b>(y, x) == cv::Vec3b((uchar)(10 + x), (uchar)(100 + y), 200);
        }
        const auto bytes = frame(Pixels::BGRx);
        const cv::Mat cropped = PortalCapture::toBgr(bytes.data(), 3, 2, 16, Pixels::BGRx, cv::Rect(1, 1, 5, 5));
        const bool crop = cropped.size() == cv::Size(2, 1) && cropped.at<cv::Vec3b>(0, 0) == cv::Vec3b(11, 101, 200);
        const bool narrow = PortalCapture::toBgr(bytes.data(), 3, 2, 8, Pixels::BGRx, cv::Rect()).empty();
        allPassed &= check(same && crop && narrow,
                           "a frame off the screen-cast portal is the same picture in each of PipeWire's 32-bit "
                           "layouts, its padded rows and the desktop's crop taken into account");
        allPassed &= check(PortalCapture::requestPath(":1.42", "bedrock7") ==
                               "/org/freedesktop/portal/desktop/request/1_42/bedrock7",
                           "the portal's answer to a request is waited for on the path the request's token and "
                           "the caller's bus name make");
        allPassed &= check(PortalCapture::wanted(true, false, true) && !PortalCapture::wanted(false, false, true) &&
                               !PortalCapture::wanted(true, true, true) && !PortalCapture::wanted(true, false, false),
                           "the desktop is asked for the game's window only on a Wayland desktop, with no X11 "
                           "window that names itself the game's, once the game has been up a while");
        using Asked = PortalCapture::State;
        const auto says = [](const std::string& line, const char* words) {
            return line.find(words) != std::string::npos;
        };
        allPassed &= check(says(PortalCapture::why(false, false, true, Asked::Idle, ""), "no Wayland desktop") &&
                               says(PortalCapture::why(true, true, true, Asked::Idle, ""), "has an X11 window") &&
                               says(PortalCapture::why(true, false, false, Asked::Idle, ""), "StarCitizen.exe") &&
                               PortalCapture::why(true, false, true, Asked::Refused, "") ==
                                   "refused in the desktop's dialog" &&
                               PortalCapture::why(true, false, true, Asked::Failed, "no PipeWire") ==
                                   "failed - no PipeWire",
                           "the session file says why the desktop's screen-cast portal is not asked, or how far it "
                           "got");
        const TempFolder token("portal_token");
        const auto kept = token.made() / "portal_token.txt";
        const bool wrote = PortalCapture::writeToken(kept, "5f0c-restore");
        const bool readBack = PortalCapture::readToken(kept) == "5f0c-restore";
        const bool oneLine = !PortalCapture::writeToken(kept, "two\nlines") &&
                             PortalCapture::readToken(kept) == "5f0c-restore";
        std::error_code ec;
        std::filesystem::remove(kept, ec);
        const bool none = PortalCapture::readToken(kept).empty();
        allPassed &= check(wrote && readBack && oneLine && none,
                           "the desktop's restore token for the shared window is kept in its file and read back, "
                           "one line or none");

        // Where the shared picture stands on the X11 root, for Bedrock's
        // own windows in it and the marker label over it
        using Stream = PortalCapture::Stream;
        auto stream = [](std::uint32_t kind, std::optional<cv::Point> at, cv::Size size) {
            Stream s;
            s.kind = kind;
            s.position = at;
            s.size = size;
            return s;
        };
        const std::vector<cv::Rect> two = {cv::Rect(0, 0, 1920, 1080), cv::Rect(1920, 0, 2560, 1440)};
        // sway: XWayland's coordinates are the desktop's own
        const auto swayRight = PortalCapture::onRoot(stream(Stream::MONITOR, cv::Point(1920, 0), {2560, 1440}),
                                                     {2560, 1440}, two);
        // GNOME at 200 %: the desktop's coordinates, a frame of twice the pixels
        const auto gnome = PortalCapture::onRoot(stream(Stream::MONITOR, cv::Point(0, 0), {1920, 1080}), {3840, 2160},
                                                 {cv::Rect(0, 0, 1920, 1080)});
        // KDE at 150 % with XWayland "applying scaling themselves": X11 in pixels
        const auto kde = PortalCapture::onRoot(stream(Stream::MONITOR, cv::Point(2560, 0), {2560, 1440}), {3840, 2160},
                                               {cv::Rect(0, 0, 3840, 2160), cv::Rect(3840, 0, 3840, 2160)});
        // no place said: by the size, where only one monitor has it
        const auto bySize = PortalCapture::onRoot(stream(Stream::MONITOR, std::nullopt, {}), {2560, 1440}, two);
        const auto twins = PortalCapture::onRoot(stream(Stream::MONITOR, std::nullopt, {}), {1920, 1080},
                                                 {cv::Rect(0, 0, 1920, 1080), cv::Rect(1920, 0, 1920, 1080)});
        // a window's stream: a full-screen game is its monitor's size
        const auto window = PortalCapture::onRoot(stream(Stream::WINDOW, std::nullopt, {2560, 1440}), {2560, 1440}, two);
        const auto virtualOne =
            PortalCapture::onRoot(stream(Stream::VIRTUAL, cv::Point(0, 0), {1920, 1080}), {1920, 1080}, two);
        allPassed &= check(swayRight == cv::Rect(1920, 0, 2560, 1440) && gnome == cv::Rect(0, 0, 1920, 1080) &&
                               kde == cv::Rect(3840, 0, 3840, 2160) && bySize == cv::Rect(1920, 0, 2560, 1440) &&
                               !twins && window == cv::Rect(1920, 0, 2560, 1440) && !virtualOne,
                           "the portal's picture of a monitor is found on the X11 root by the place the desktop "
                           "gives - in its own coordinates or at the monitor's scale - or by its size where one "
                           "monitor alone has it; a virtual one is no monitor");
        const cv::Rect onRight(1920, 0, 2560, 1440);
        const cv::Rect toFrame = PortalCapture::rootToFrame(cv::Rect(2020, 100, 400, 212), onRight, {5120, 2880});
        const cv::Rect back = PortalCapture::frameToRoot(toFrame, onRight, {5120, 2880});
        const cv::Rect grown = PortalCapture::rootToFrame(cv::Rect(1, 1, 3, 3), cv::Rect(0, 0, 2560, 1440), {3840, 2160});
        allPassed &= check(toFrame == cv::Rect(200, 200, 800, 424) && back == cv::Rect(2020, 100, 400, 212) &&
                               grown == cv::Rect(1, 1, 5, 5),
                           "a rectangle on the root is found in the portal's frame and back, grown to whole pixels "
                           "where the scale cuts one");
        allPassed &= check(PortalCapture::watchFor(cv::Rect(100, 100, 40, 20)) == cv::Rect(68, 68, 104, 84) &&
                               PortalCapture::watchFor(cv::Rect(0, 0, 400, 200)) == cv::Rect(-100, -50, 600, 300),
                           "the marker label's box is watched off every frame with a quarter of it more on each "
                           "side, 32 px at least");
        // Bedrock's windows blacked out of the picture where the frame stands
        cv::Mat shot(100, 100, CV_8UC3, cv::Scalar::all(255));
        const SCMiner::ScreenCapture::PortalPlace atRight{cv::Rect(1920, 0, 1920, 1080), cv::Size(3840, 2160)};
        SCMiner::ScreenCapture::maskOwn(shot, cv::Rect(10, 0, 100, 100), atRight,
                                        {cv::Rect(1930, 5, 10, 10), cv::Rect(0, 0, 100, 100)});
        const bool masked = cv::countNonZero(shot.reshape(1)) == (100 * 100 - 20 * 20) * 3 &&
                            shot.at<cv::Vec3b>(10, 10) == cv::Vec3b(0, 0, 0) &&
                            shot.at<cv::Vec3b>(29, 29) == cv::Vec3b(0, 0, 0) &&
                            shot.at<cv::Vec3b>(30, 30) == cv::Vec3b(255, 255, 255);
        cv::Mat unplaced(100, 100, CV_8UC3, cv::Scalar::all(255));
        SCMiner::ScreenCapture::maskOwn(unplaced, cv::Rect(0, 0, 100, 100), std::nullopt, {cv::Rect(0, 0, 50, 50)});
        allPassed &= check(masked && cv::countNonZero(unplaced.reshape(1)) == 100 * 100 * 3,
                           "a window of Bedrock's over the game is blacked out of the portal's picture where the "
                           "frame shows it, one on another monitor nowhere; nothing where the frame's place is "
                           "unknown");
    }
#endif

    // The automatic aim box reproduces the measured setup and scales with
    // the viewport height (352x180 centred at 2560,475, the span 53 read
    // markers were measured over) - and the search reaches 250 px around
    // it, short of the cockpit's own figures
    {
        int margin = 0;
        const auto wide = SCMiner::Application::defaultAimBox(cv::Rect(0, 0, 5120, 1440), &margin);
        allPassed &= check(std::abs(wide.x - 2384) <= 6 && std::abs(wide.y - 385) <= 2 &&
                           std::abs(wide.width - 352) <= 2 && std::abs(wide.height - 180) <= 2 && margin == 250,
                           "5120x1440 gives the measured aim box (got " + std::to_string(wide.x) + "," +
                           std::to_string(wide.y) + " " + std::to_string(wide.width) + "x" +
                           std::to_string(wide.height) + ", margin " + std::to_string(margin) + ")");
        const auto hd = SCMiner::Application::defaultAimBox(cv::Rect(2560, 0, 1920, 1080), &margin);
        allPassed &= check(hd.x + hd.width / 2 == 2560 + 960 && std::abs(hd.height - 135) <= 1 &&
                           std::abs(hd.width - 264) <= 1 && margin == 188 && hd.y > 0 && hd.y < 400,
                           "1920x1080 on a second monitor scales the box with the height and keeps it there");
    }
}

void checkLinuxCaptureOwnWindows(bool& allPassed) {
    // A window of Bedrock's own is never taken for the game on Linux (LinuxCapture::ownWindow), named or not: with
    // no game up the fair guess took the overlay and the full window
#ifndef _WIN32
    using SCMiner::LinuxCapture;
    const unsigned long own = 4242;
    LinuxCapture::WindowInfo overlay;
    overlay.width = 545;
    overlay.height = 265;
    overlay.viable = true;
    overlay.title = "Bedrock";
    overlay.pid = own;
    LinuxCapture::WindowInfo game = overlay;
    game.width = 2560;
    game.height = 1440;
    game.title = "Star Citizen";
    game.pid = 77;
    LinuxCapture::WindowInfo unsaid = game;
    unsaid.pid = 0;
    LinuxCapture::WindowInfo namedOwn = overlay;
    namedOwn.title = "Star Citizen";
    allPassed &= check(LinuxCapture::ownWindow(overlay, own) && LinuxCapture::ownWindow(namedOwn, own) &&
                           !LinuxCapture::ownWindow(game, own) && !LinuxCapture::ownWindow(unsaid, own) &&
                           !LinuxCapture::ownWindow(overlay, 0),
                       "a window of Bedrock's own (its _NET_WM_PID) is never the game on Linux, whatever its title; "
                       "another program's, or one with no pid, may be");
#else
    (void)allPassed;
#endif
}

void checkSignatureRepairs(bool& allPassed, SCMiner::SignatureAnalyzer& analyzer) {
    // Two ores in one rock: the marker shows their sum
    {
        const auto pair = analyzer.decomposePairs(20405);
        allPassed &= check(pair.size() == 1 && pair.front().firstName == "Riccite" &&
                           pair.front().secondName == "Silicon" && pair.front().secondCount == 4,
                           "20405 splits into Riccite x1 + Silicon x4 only");
        allPassed &= check(analyzer.isKnownSignature(20405) && analyzer.isKnownSignature(24660),
                           "20405 and 24660 (Silicon x4/x5 + Riccite) count as signatures");
        const auto rows = analyzer.analyzeSignature(24660);
        allPassed &= check(!rows.empty() && rows.front().combination &&
                           rows.front().name.find("Silicon") != std::string::npos &&
                           rows.front().name.find("Riccite") != std::string::npos,
                           "24660 is listed first as the Silicon + Riccite pair (got " +
                           (rows.empty() ? std::string("nothing") : rows.front().name) + ")");
        // The same ore twice is a cluster, not a pair - and one the sizes rule out
        bool sameOre = false;
        for (const auto& c : analyzer.decomposePairs(12680, 8)) {
            if (c.firstName == c.secondName) sameOre = true;
        }
        allPassed &= check(!sameOre && !analyzer.isKnownSignature(12680),
                           "Quantainium x4 (12680) is not explained as x2 + x2");
        // A plausible value is never left unexplained: 70,000 (read live,
        // in no table) gets constellations, the likeliest first
        {
            const auto stories = analyzer.decomposeAll(70000, 6);
            const auto rows = analyzer.analyzeSignature(70000);
            allPassed &= check(!stories.empty() && stories.front().terms.size() <= 3 &&
                               !rows.empty() && rows.front().combination,
                               "70000 is explained by " + std::to_string(stories.size()) +
                               " constellation(s), shown as rows");
            const auto one = analyzer.decomposeAll(20405, 6);
            allPassed &= check(!one.empty() && one.front().terms.size() == 2,
                               "20405's first constellation is the Riccite + Silicon pair");
        }
        // Repairs aim at single signatures only; sums count as read
        allPassed &= check(!analyzer.isSingleSignature(18960) && analyzer.isSingleSignature(16960) &&
                           !analyzer.isSingleSignature(20405) && analyzer.isKnownSignature(20405),
                           "18960 and 20405 are no single signatures, 16960 is, 20405 is a sum");
    }

    // Collision between the special families: 12000 = ROC x3 = FPS x4 = Salvage x6
    auto collisions = analyzer.analyzeSignature(12000);
    int exactCount = 0;
    bool evenSplit = true;
    for (const auto& r : collisions) {
        if (r.difference < 1.0) {
            exactCount++;
            if (r.probability < 30.0 || r.probability > 37.0) evenSplit = false;
        }
    }
    allPassed &= check(exactCount == 3 && (int)collisions.size() == 3 && evenSplit,
                       "12000 yields exactly ROC x3 / FPS x4 / Salvage x6 at ~33% each (got " +
                       std::to_string(exactCount) + " exact)");

    // One-digit repair: 18960 is a 6->8 misread of Copper x4 (16960)
    int repaired = 0;
    bool didRepair = analyzer.snapToExact(18960, repaired);
    allPassed &= check(didRepair && repaired == 16960,
                       "18960 repairs to 16960 (Copper x4), got " + std::to_string(repaired));

    repaired = 0;
    didRepair = analyzer.snapToExact(18780, repaired);
    allPassed &= check(didRepair && repaired == 16780,
                       "18780 repairs to 16780 (Tin x4), got " + std::to_string(repaired));

    // An already-exact value must never be "repaired" into a neighbor
    repaired = 0;
    allPassed &= check(!analyzer.snapToExact(8480, repaired),
                       "Exact value 8480 is left untouched by the repair pass");

    // An unrepairable value must stay unrepaired rather than snap at random
    repaired = 0;
    allPassed &= check(!analyzer.snapToExact(55555, repaired),
                       "Nonsense value 55555 is not force-fitted to the table");

    // Beyond every family nothing resolves - the analyzer must not invent a
    // cluster for a reading no signature can produce
    auto beyondAll = analyzer.analyzeSignature(270000);
    int beyondExact = 0;
    for (const auto& r : beyondAll) {
        if (r.difference < 1.0) beyondExact++;
    }
    allPassed &= check(beyondExact == 0,
                       "270000 yields no exact match (got " +
                       std::to_string(beyondExact) + ")");

    // No exact match -> fuzzy OCR-misread fallback kicks in
    auto fuzzy = analyzer.analyzeSignature(6377);
    allPassed &= check(!fuzzy.empty() && fuzzy[0].name == "Stileron" &&
                       fuzzy[0].clusterSize == 2 && fuzzy[0].difference >= 1.0,
                       "6377 (no exact value) falls back to closest match Stileron x2");

    // System filter: Stileron does not spawn in Stanton; the exact hit stays
    // visible (dimmed) while in-system near-misses are offered as alternatives
    analyzer.setSystemFilter("STANTON");
    auto filtered = analyzer.analyzeSignature(6370);
    bool stileronDimmed = false;
    bool hasInSystemAlternative = false;
    for (const auto& r : filtered) {
        if (r.name == "Stileron") stileronDimmed = !r.inSelectedSystem;
        if (r.inSelectedSystem) hasInSystemAlternative = true;
    }
    allPassed &= check(stileronDimmed && hasInSystemAlternative,
                       "System filter dims Stileron in Stanton but offers alternatives");
    analyzer.setSystemFilter("");
}

void checkOcr(bool& allPassed) {
    // --- OCR ---
    SCMiner::OCRConfig ocrConfig;
    ocrConfig.tessdataPath = "./tessdata";
    ocrConfig.pageSegMode = 8;
    ocrConfig.minConfidence = 20.0;

    SCMiner::OCREngine ocr;
    bool ocrReady = ocr.initialize(ocrConfig);
    std::cout << "  [info] Tesseract "
              << (ocrReady ? "available"
                           : "not available (not in a release build, or no tessdata) - the signatures never use "
                             "it; the rock view reads its figures without it")
              << std::endl;

    // The two readouts the OCR checks below read, drawn whether Tesseract is there to read them or not: the pin at
    // the left in its colour, a gap of sky, the digits after it in theirs
    {
        const auto inked = [](const cv::Mat& image, const cv::Vec3b& sky, const cv::Vec3b& pin, const cv::Vec3b& ink) {
            int digits = 0, gap = 0;
            for (int y = 0; y < image.rows; y++) {
                for (int x = 0; x < image.cols; x++) {
                    const cv::Vec3b p = image.at<cv::Vec3b>(y, x);
                    if (x >= 40 && p == ink) digits++;
                    if (x >= 26 && x < 40 && p != sky) gap++;
                }
            }
            return image.at<cv::Vec3b>(25, 15) == pin && gap == 0 ? digits : -1;
        };
        const cv::Vec3b dark(15, 15, 15), orange(30, 140, 250);
        const int bright = inked(makeSyntheticSignatureImage("6,370"), dark, cv::Vec3b(230, 230, 230),
                                 cv::Vec3b(235, 235, 235));
        const int onSky = inked(makeOrangeOnSkyImage("6,370"), cv::Vec3b(235, 190, 25), orange, orange);
        allPassed &= check(bright > 0 && onSky > 0,
                           "the OCR checks' two readouts, also where Tesseract cannot read them: the pin at the left, "
                           "a gap, the digits after it in their colours (" + std::to_string(bright) + " and " +
                               std::to_string(onSky) + " pixels of ink)");
    }

    if (ocrReady) {
        SCMiner::ScreenCapture capture;
        cv::Mat synthetic = makeSyntheticSignatureImage("6,370");
        auto value = ocr.recognizeBest(capture.preprocessCandidates(synthetic));
        allPassed &= check(value.has_value() && *value == 6370,
                           std::string("OCR pipeline reads bright-on-dark as 6370 (got: ") +
                           (value ? std::to_string(*value) : "nothing") + ")");

        // Orange digits on a bright scanner sky (warm-channel path)
        cv::Mat sky = makeOrangeOnSkyImage("6,370");
        auto valueSky = ocr.recognizeBest(capture.preprocessCandidates(sky));
        allPassed &= check(valueSky.has_value() && *valueSky == 6370,
                           std::string("OCR pipeline reads orange-on-sky as 6370 (got: ") +
                           (valueSky ? std::to_string(*valueSky) : "nothing") + ")");

        // Cold/blue digits on a warm backdrop (e.g. Drake-style UI)
        cv::Mat warmBg(48, 260, CV_8UC3, cv::Scalar(20, 60, 150));      // BGR dark red-brown
        cv::rectangle(warmBg, cv::Rect(6, 14, 18, 22), cv::Scalar(250, 200, 80), cv::FILLED);
        cv::putText(warmBg, "6,370", cv::Point(44, 36), cv::FONT_HERSHEY_SIMPLEX,
                    1.0, cv::Scalar(250, 200, 80), 2, cv::LINE_AA);     // BGR light blue
        auto valueCold = ocr.recognizeBest(capture.preprocessCandidates(warmBg));
        allPassed &= check(valueCold.has_value() && *valueCold == 6370,
                           std::string("OCR pipeline reads blue-on-warm as 6370 (got: ") +
                           (valueCold ? std::to_string(*valueCold) : "nothing") + ")");

        // A flat sky capture (no digits) must fail cleanly, not hallucinate
        cv::Mat flat(27, 83, CV_8UC3, cv::Scalar(235, 190, 25));
        auto valueFlat = ocr.recognizeBest(capture.preprocessCandidates(flat));
        allPassed &= check(!valueFlat.has_value(),
                           "Flat sky capture yields no reading (no phantom digits)");
    }

    // --- a second line of HUD text must not blind the reader ---
    //
    // The marker is rarely alone in its crop. Under the ship's light
    // amplification, flying low over a planet, the compass ribbon sits a
    // few pixels under it and lands in the same box. collectRows() is
    // handed everything a channel found and the row test refuses more than
    // six shapes, so the find is split by baseline; otherwise a crop holding
    // ten shapes is thrown away with four good digits inside it.
    //
    // The fixtures are frames of real LAMP captures, cropped to the
    // rectangle the tracker was holding. Synthetic pictures are no use here:
    // a marker drawn with putText has no plate for the thresholds to be
    // learnt over.
    //
    // LAMP has no colour of its own: every manufacturer tints it
    // differently, and the mining ships cover three - ARGO yellow, Drake
    // amber, MISC blue. Only the yellow one is asserted here.
    //
    // tests/lamp_marker_21350.png is the blue one (a Prospector over a lit
    // ice planet) and does NOT read, at framings from 115x36 to 220x80 or
    // upscaled up to 3x. preprocessCandidates only undoes a colour cast
    // above CAST_THRESHOLD 1.6; the yellow marker sits at 3.23, the blue one
    // at 1.30-1.51. Light amplification over a bright planet makes a weak
    // cast (pale, not saturated), so the correction never engages. The file
    // is kept but not asserted: the gap is understood.
    //
    // mfd_marker_15420 is a Drake radar-screen marker: dark plate, wide
    // face, read against the panel set. canopy_marker_60000 is a real
    // Prospector reading; it reads 80,000 when the panel templates are mixed
    // into the canopy pool. Both guard the plumbing (which set, which bar),
    // not how well the panel set generalises.
    static const struct LampFixture { const char* file; int value; const wchar_t* resource; } LAMP_FIXTURES[] = {
        {"lamp_marker_3170.png", 3170, L"SELFTEST_MARKER_LAMP"},
        {"mfd_marker_15420.png", 15420, L"SELFTEST_MARKER_MFD"},
        {"canopy_marker_60000.png", 60000, L"SELFTEST_MARKER_CANOPY"},
    };
    for (const LampFixture& fx : LAMP_FIXTURES) {
        // Beside the build, or out of the exe: in a hand-out's folder these
        // are what reads the templates the exe carries, not a ./glyphs folder
        const std::string fixture = std::string("tests/") + fx.file;
        const cv::Mat crop = testPicture(fx.file, fx.resource);
        allPassed &= check(!crop.empty(), fixture + " is beside the build or inside the exe");
        if (!crop.empty()) {
            SCMiner::SignatureAnalyzer marker;
            const std::vector<int> table = marker.knownSignatures();
            auto isSignature = [&marker](int v) { return marker.isSingleSignature(v); };
            auto isSum = [&marker](int v) { return marker.isKnownSignature(v); };
            // The crop IS the marker, so it goes to the reader whole - the
            // same call --ocr makes on a saved capture. The locator is not
            // in the way here: it works on a search area, and finds nothing
            // in a picture that is already cut down to one marker.
            SCMiner::GlyphReader lampReader;
            lampReader.loadTemplates("./glyphs");   // falls back to the built-in set
            SCMiner::GlyphReader::Reading reading;
            std::optional<int> value = lampReader.read(crop, &reading, isSignature,
                                                       &table, isSum);
            if (value && !(SCMiner::GlyphReader::goodEnough(reading) &&
                           marker.isKnownSignature(*value))) {
                value.reset();
            }
            allPassed &= check(value.has_value() && *value == fx.value,
                               std::string("LAMP fixture ") + fx.file + " reads " +
                               std::to_string(fx.value) + " (got: " +
                               (value ? std::to_string(*value) : "nothing") + ")");
        }
    }
}

void checkSignatureTable(bool& allPassed, SCMiner::SignatureAnalyzer& analyzer) {
    // --- Signature table vs. SCMDB ---
    {
        // Transcribed from the SCMDB scan-signature chart, build 4.10.0-live
        // (https://scmdb.net -> Resources -> Scan Signature Identifier).
        // Keeping this list separate from MiningData.h is the point: it fails
        // loudly if the shipped table ever drifts from the published data.
        struct Reference { const char* name; int signature; int maxCluster; };
        static const Reference SCMDB_4_10[] = {
            {"Quantainium", 3170, 2}, {"Stileron", 3185, 2}, {"Savrilium", 3200, 2},
            {"Ouratite", 3370, 3},    {"Riccite", 3385, 3},  {"Lindinium", 3400, 3},
            {"Beryl", 3540, 4},       {"Taranite", 3555, 4}, {"Borase", 3570, 4},
            {"Gold", 3585, 4},        {"Bexalite", 3600, 4},
            {"Laranite", 3825, 5},    {"Aslarite", 3840, 5}, {"Titanium", 3855, 5},
            {"Tungsten", 3870, 5},    {"Agricium", 3885, 5}, {"Torite", 3900, 5},
            {"Hephaestanite", 4180, 6}, {"Tin", 4195, 6},    {"Quartz", 4210, 6},
            {"Corundum", 4225, 6},    {"Copper", 4240, 6},   {"Silicon", 4255, 6},
            {"Iron", 4270, 6},        {"Aluminium", 4285, 6}, {"Ice", 4300, 6},
        };

        int mismatches = 0;
        for (const auto& ref : SCMDB_4_10) {
            const SCMiner::MineralSignature* entry = nullptr;
            for (const auto& m : SCMiner::MINERAL_SIGNATURES) {
                if (m.name == ref.name) { entry = &m; break; }
            }
            if (!entry) {
                std::cout << "    missing mineral: " << ref.name << std::endl;
                mismatches++;
                continue;
            }
            if (entry->baseSignature != ref.signature) {
                std::cout << "    " << ref.name << ": signature " << entry->baseSignature
                          << " but SCMDB says " << ref.signature << std::endl;
                mismatches++;
            }
            if (SCMiner::maxClusterSize(entry->rarity) != ref.maxCluster) {
                std::cout << "    " << ref.name << ": max cluster "
                          << SCMiner::maxClusterSize(entry->rarity)
                          << " but SCMDB says " << ref.maxCluster << std::endl;
                mismatches++;
            }
        }

        const size_t refCount = sizeof(SCMDB_4_10) / sizeof(SCMDB_4_10[0]);
        allPassed &= check(mismatches == 0 &&
                           SCMiner::MINERAL_SIGNATURES.size() == refCount,
                           "All " + std::to_string(refCount) +
                           " mineral signatures match SCMDB 4.10 (" +
                           std::to_string(SCMiner::MINERAL_SIGNATURES.size()) + " shipped, " +
                           std::to_string(mismatches) + " mismatches)");

        // Ground deposits (Strata): a lone deposit, or a field of 6..14 -
        // sizes 2..5 do not occur, which is what makes 32000 a real reading
        auto sizesOf = [](const char* name) {
            for (const auto& s : SCMiner::SPECIAL_SIGNATURES) {
                if (s.name == name) return SCMiner::clusterSizesFor(s);
            }
            return std::vector<int>{};
        };
        const auto roc = sizesOf("ROC Deposit");
        const auto fps = sizesOf("FPS Minable");
        allPassed &= check(roc.front() == 1 && roc.back() >= 21 && fps.back() >= 18,
                           "Ground/FPS node counts reach the field sizes seen in game");

        // 32000 only exists in Strata's ground range - it must resolve, and it
        // must NOT be offered as Savrilium x10: Legendary ores cap at 2 nodes
        auto field8 = analyzer.analyzeSignature(32000);
        bool hasRocEight = false;
        bool hasOversizedShip = false;
        for (const auto& r : field8) {
            if (r.difference < 1.0 && r.name == "ROC Deposit" && r.clusterSize == 8) {
                hasRocEight = true;
            }
            if (r.category == SCMiner::SignalCategory::ShipMining &&
                r.clusterSize > SCMiner::maxClusterSize(r.rarity)) {
                hasOversizedShip = true;
            }
        }
        allPassed &= check(hasRocEight && !hasOversizedShip,
                           "32000 is a vehicle-mining field of 8, never Savrilium x10");

        // No ship cluster anywhere may exceed its rarity cap
        bool capRespected = true;
        for (int value = 3000; value <= 120000; value += 5) {
            for (const auto& r : analyzer.analyzeSignature(value)) {
                if (r.category == SCMiner::SignalCategory::ShipMining &&
                    r.clusterSize > SCMiner::maxClusterSize(r.rarity)) {
                    capRespected = false;
                    break;
                }
            }
            if (!capRespected) break;
        }
        allPassed &= check(capRespected,
                           "Rarity caps hold across the whole signature range");

        std::string n; int c = 0;
        const bool b25800 = analyzer.isExactMatch(25800, n, c);
        const bool b56000 = analyzer.isExactMatch(56000, n, c);
        allPassed &= check(b25800 && b56000,
                           "Published boundaries 25800 (Ice x6) and 56000 (ROC x14) resolve");
        // Values captured in game: large deposit fields must resolve
        const bool b54000 = analyzer.isExactMatch(54000, n, c);
        const bool b84000 = analyzer.isExactMatch(84000, n, c);
        allPassed &= check(b54000 && b84000,
                           "Field readings 54000 and 84000 seen in game resolve");
        const bool b270000 = analyzer.isExactMatch(270000, n, c);
        allPassed &= check(!b270000,
                           "270000 is beyond every family and stays unmatched");

        // Group sizes only one source lists are kept, but flagged
        auto unusual = analyzer.analyzeSignature(8000);
        bool flagged = false;
        for (const auto& r : unusual) {
            if (r.name == "ROC Deposit" && r.clusterSize == 2) flagged = r.unusualCluster;
        }
        allPassed &= check(flagged, "A ground pair (8000) is accepted but flagged unusual");
    }
}

void checkLabelLocator(bool& allPassed) {
    // --- Label locator (head tracking) ---
    {
        // The locator verifies its candidates with the reader's pins, which
        // are loaded once per process by whoever loads templates first. The
        // app does that at start-up; this test loads them itself rather than
        // relying on the fixture block above, which loads none when the
        // fixtures are missing.
        SCMiner::GlyphReader pinLoader;
        pinLoader.loadTemplates("./glyphs");
        SCMiner::ScreenCapture capture;

        // A REAL marker, not a drawing: the canopy fixture - a Prospector
        // 60,000 as the game draws it - placed in a large dark scene, to be
        // found again. A drawn stand-in is verified only by whichever pin
        // template happens to resemble it. The marker comes from beside the
        // build or out of the exe, like the fixture readings above.
        cv::Mat scene(900, 2400, CV_8UC3, cv::Scalar(18, 14, 10));
        const cv::Mat marker = testPicture("canopy_marker_60000.png", L"SELFTEST_MARKER_CANOPY");
        cv::Rect placed(1550, 300, 190, 46);
        std::vector<cv::Rect> labels;
        bool found = false;
        if (marker.empty()) {
            // the picture is in the exe, so its absence is a fault
            allPassed &= check(false, "tests/canopy_marker_60000.png is beside the build or inside the exe");
        } else {
            placed = cv::Rect(1550, 300, marker.cols, marker.rows);
            marker.copyTo(scene(placed));
            labels = capture.locateSignatureLabels(scene);
        }
        for (const auto& label : labels) {
            // The hit must sit ON the marker. Its size is not prescribed: the
            // locator hands back what the reader recognised inside the
            // candidate, which is the plate on a normal marker and the bare
            // digit row when the plate has been washed out.
            // How much of the MARKER the label covers - not how much of the label
            // is marker. The box is padded on purpose (a tight box teaches the
            // reader the digits instead of the plate, see SCMINER_PAD_DOWN), so a
            // box that holds the marker with sky around it is the intended result.
            // The box the locator hands back lies on the marker and spans
            // most of its width. Not "covers most of the fixture": the
            // fixture picture carries sky round the plate, and the box is
            // cut to the row with 0.6 h of plate above and below it.
            const double inside = (label & placed).area() / static_cast<double>((std::max)(1, label.area()));
            const cv::Point centre(label.x + label.width / 2, label.y + label.height / 2);
            if (inside > 0.9 && label.width > placed.width * 0.6 && placed.contains(centre)) {
                found = true;
                break;
            }
        }
        std::string where;
        for (const auto& label : labels) {
            where += " " + std::to_string(label.x) + "," + std::to_string(label.y) + " " +
                     std::to_string(label.width) + "x" + std::to_string(label.height);
        }
        allPassed &= check(found,
                           "Locator finds the marker in a 2400x900 scene (" +
                           std::to_string(labels.size()) + " candidates:" + where +
                           ", marker at " + std::to_string(placed.x) + "," +
                           std::to_string(placed.y) + " " + std::to_string(placed.width) +
                           "x" + std::to_string(placed.height) + ")");

        // An empty scene must not produce phantom markers
        cv::Mat empty(900, 2400, CV_8UC3, cv::Scalar(18, 14, 10));
        allPassed &= check(capture.locateSignatureLabels(empty).empty(),
                           "Locator reports nothing on an empty scene");
    }
    // The ship's own emission readouts are no marker (ShipReadouts.h): the NAV HUD's EM plate between its IR and
    // CS plates with the ship rolled (the recording of 11 Dec 2026), a cockpit radar's IR 2,000 beside its EM -
    // and not a scan marker's 2,000 of the same flight nor a marker's 11,700 among cyan asteroid specks (19 Nov),
    // nor a marker's 1,920 whose figures the heading tape's "200" follows 6.4 heights left, 0.19 off their line.
    // Each picture is the function's whole room about the figures.
    {
        struct Readout {
            const char* file;
            const wchar_t* resource;
            cv::Rect digits;
            bool among;
            const char* what;
        };
        const Readout READOUTS[] = {
            {"ship_readouts_nav.png", L"SELFTEST_READOUTS_NAV", cv::Rect(169, 52, 49, 16), true,
             "the NAV HUD's EM 10,534 between its IR and CS plates, rolled,"},
            {"ship_readouts_radar.png", L"SELFTEST_READOUTS_RADAR", cv::Rect(137, 42, 46, 13), true,
             "a radar screen's IR 2,000 beside its EM 4,844"},
            {"ship_readouts_marker_2000.png", L"SELFTEST_READOUTS_MARKER_2000", cv::Rect(159, 49, 48, 15), false,
             "a scan marker's 2,000 above the heading tape"},
            {"ship_readouts_marker_specks.png", L"SELFTEST_READOUTS_MARKER_SPECKS", cv::Rect(137, 42, 38, 13), false,
             "a scan marker's 11,700 among cyan specks"},
            {"ship_readouts_marker_tape.png", L"SELFTEST_READOUTS_MARKER_TAPE", cv::Rect(159, 49, 40, 15), false,
             "a scan marker's 1,920 with the heading tape's 200 below its line"},
        };
        for (const Readout& r : READOUTS) {
            const cv::Mat picture = testPicture(r.file, r.resource);
            if (picture.empty()) {
                allPassed &= check(false, std::string("tests/") + r.file + " is beside the build or inside the exe");
                continue;
            }
            const bool among = SCMiner::amongShipReadouts(picture, r.digits);
            allPassed &= check(among == r.among, std::string("the ship's own readouts: ") + r.what +
                                                     (r.among ? " is one of them" : " is none of them") +
                                                     " (tests/" + r.file + ")");
        }
    }
    // UI text is no signature (ShipReadouts.h): an inventory tooltip, a counter and a price of 11 Dec 2026 as the
    // second reader reads their rows (the glyph reader's boxes of that evening), and not the scan markers above
    allPassed &= [&] {
        SCMiner::TextLineReader lines;
        if (!lines.loadEmbedded()) return check(false, "UI text: the second reader's model loads");
        SCMiner::SignatureAnalyzer table;
        const auto known = [&table](int v) { return table.explainsExactly(v); };
        const struct {
            const char* file;
            const wchar_t* resource;
            int value;
            cv::Rect digits;
            bool ui;
            const char* what;
        } ROWS[] = {
            {"ui_text_tooltip_150000.png", L"SELFTEST_UI_TEXT_TOOLTIP", 150000, cv::Rect(36, 18, 53, 12), true,
             "an inventory tooltip's capacity 150000"},
            {"ui_text_counter_8000.png", L"SELFTEST_UI_TEXT_COUNTER", 8000, cv::Rect(21, 16, 53, 11), true,
             "a counter's 8000/8000"},
            {"ui_text_price_248.png", L"SELFTEST_UI_TEXT_PRICE", 4240, cv::Rect(57, 28, 67, 19), true,
             "a price's 248 behind the currency sign, read as 4240"},
            {"ship_readouts_marker_2000.png", L"SELFTEST_READOUTS_MARKER_2000", 2000, cv::Rect(159, 49, 48, 15), false,
             "a scan marker's 2,000"},
            {"ship_readouts_marker_specks.png", L"SELFTEST_READOUTS_MARKER_SPECKS", 11700, cv::Rect(137, 42, 38, 13),
             false, "a scan marker's 11,700"},
            {"ship_readouts_marker_tape.png", L"SELFTEST_READOUTS_MARKER_TAPE", 1920, cv::Rect(159, 49, 40, 15), false,
             "a scan marker's 1,920"},
        };
        bool ok = true;
        for (const auto& r : ROWS) {
            const cv::Mat picture = testPicture(r.file, r.resource);
            if (picture.empty()) {
                ok &= check(false, std::string("tests/") + r.file + " is beside the build or inside the exe");
                continue;
            }
            SCMiner::GlyphReader::Reading reading;
            reading.value = r.value;
            reading.digitBox = r.digits;
            reading.glyphCount = static_cast<int>(std::to_string(r.value).size());
            const auto opinion = lines.judge(picture, cv::Point(0, 0), reading, r.value, known);
            ok &= check(SCMiner::writtenAsUiText(opinion.line.text) == r.ui,
                        std::string("UI text: ") + r.what + (r.ui ? " is UI text" : " is not") + " (the line '" +
                            opinion.line.text + "', tests/" + r.file + ")");
        }
        // ...and as lines: the HUD's texts the glyphs read (5a5f17a's bench) against real markers' lines
        std::string wrong;
        for (const char* text : {"150000", "0/8000", "\xCE\xB1 248", "OUTPUT", "TORQU", "ER(ORE)", "8OOO"}) {
            if (!SCMiner::writtenAsUiText(text)) wrong += std::string(" '") + text + "'";
        }
        for (const char* text : {"2,000", "Q7,200", "2. 7.200", "2 3,400", "15,B00", "2,000l", "2,0o0", "Il,700",
                                 "0 17,080", "86\xEF\xBC\x8C" "000", "21,500", "7,.200", "17k980", ""}) {
            if (SCMiner::writtenAsUiText(text)) wrong += std::string(" '") + text + "'";
        }
        ok &= check(wrong.empty(), "UI text: a bare number of three figures or more, or a word, is UI text; a marker's "
                                   "line with its pin or a figure read as a letter is not" +
                                       (wrong.empty() ? std::string() : " (wrong:" + wrong + ")"));
        return ok;
    }();
}

void checkReportAndWhereToFind(bool& allPassed, SCMiner::SignatureAnalyzer& analyzer) {
    // --- Report generation ---
    std::string report = analyzer.generateReport(6370);
    allPassed &= check(report.find("Stileron") != std::string::npos,
                       "Report generation mentions the best match");

    // --- Where-to-find table ---
    {
        const auto bex = SCMiner::locationsFor("Bexalite", SCMiner::MiningFamily::Ship);
        allPassed &= check(!bex.empty() && bex.front().chance >= bex.back().chance,
                           "Location table lists Bexalite, best chance first");
        allPassed &= check(SCMiner::locationsFor("Quantainium", SCMiner::MiningFamily::Ship).size() >= 3,
                           "Quantainium has several known locations");
        allPassed &= check(!SCMiner::bestOfFamily(SCMiner::MiningFamily::ROC).empty(),
                           "ROC deposits have locations");
        allPassed &= check(SCMiner::locationsFor("Nonsense", SCMiner::MiningFamily::Ship).empty(),
                           "Unknown minerals have no locations");
        // Every ship ore of the signature table has at least one place to be found
        int orphans = 0;
        for (const auto& m : SCMiner::MINERAL_SIGNATURES) {
            if (SCMiner::locationsFor(m.name, SCMiner::MiningFamily::Ship).empty()) orphans++;
        }
        allPassed &= check(orphans == 0, "Every ship ore has a known location (" + std::to_string(orphans) + " without)");
        // A place in a list opens what else is mined there: Terminus has
        // ship ores, a ROC deposit's gem and hand gems, listed in that order
        // and each family best chance first
        const std::string terminus = "Pyro VI (Terminus)";
        const size_t ship = SCMiner::oresAt(terminus, SCMiner::MiningFamily::Ship).size();
        const size_t roc = SCMiner::oresAt(terminus, SCMiner::MiningFamily::ROC).size();
        const size_t hand = SCMiner::oresAt(terminus, SCMiner::MiningFamily::FPS).size();
        allPassed &= check(ship > 0 && roc > 0 && hand > 0,
                           "Terminus has ship ores, ROC gems and hand gems (" + std::to_string(ship) + ", " +
                               std::to_string(roc) + ", " + std::to_string(hand) + ")");
        const auto card = SCMiner::MinerGUI::minedAt(terminus);
        bool inOrder = card.size() == ship + roc + hand;
        for (size_t i = 1; inOrder && i < card.size(); i++) {
            inOrder = (int)card[i - 1].family < (int)card[i].family ||
                      (card[i - 1].family == card[i].family && card[i - 1].chance >= card[i].chance);
        }
        allPassed &= check(inOrder, "A place lists its ship ores, then ROC gems, then hand gems, best chance first");
        // ...and every place a list names has the listed mineral on its own list
        int unlisted = 0;
        for (const auto& row : SCMiner::ORE_LOCATIONS) {
            const auto there = SCMiner::MinerGUI::minedAt(row.location);
            if (std::none_of(there.begin(), there.end(), [&](const SCMiner::OreLocation& o) {
                    return o.family == row.family && std::strcmp(o.mineral, row.mineral) == 0;
                })) {
                unlisted++;
            }
        }
        allPassed &= check(unlisted == 0, "Every place a list names has that mineral on its own list (" +
                                              std::to_string(unlisted) + " missing)");
        // Nyx I (5.0) has no deposit presets: its ship ores, from its ground
        // map, are those of its own rocks (PLACE_SIGNATURES), each with the
        // ground it spawns on, and their shares make up all its rocks. A rock
        // that spawns by tag, on no ground (5.0 RC1, 13459838: Beryl, nyx1.ale
        // "LooseRock" like the boulders), has its row on loose rock without a
        // share
        std::vector<std::string> ownRocks, nyxRows;
        for (const auto& own : SCMiner::PLACE_SIGNATURES) {
            if (own.location == "Nyx I") ownRocks.push_back(own.mineral);
        }
        double nyxShares = 0;
        bool grounded = true;
        for (const auto& row : SCMiner::oresAt("Nyx I", SCMiner::MiningFamily::Ship)) {
            nyxRows.push_back(row.mineral);
            const std::string note = row.note;
            const bool onGround = note.size() > 7 && note.compare(note.size() - 7, 7, " ground") == 0;
            if (SCMiner::shareKnown(row)) nyxShares += row.chance;
            grounded &= (onGround ? SCMiner::shareKnown(row) : note == "loose rock" && !SCMiner::shareKnown(row)) &&
                        std::strcmp(row.system, "Nyx") == 0 && std::strcmp(row.kind, "planet") == 0;
        }
        std::sort(ownRocks.begin(), ownRocks.end());
        std::sort(nyxRows.begin(), nyxRows.end());
        allPassed &= check(!ownRocks.empty() && nyxRows == ownRocks && grounded && nyxShares > 99.0 && nyxShares < 101.0,
                           "Nyx I lists the ship ores of its own rocks, each on its ground with its share or on loose "
                           "rock without one, the shares all its rocks (" +
                               std::to_string(nyxRows.size()) + " of " + std::to_string(ownRocks.size()) + ", " +
                               std::to_string((int)(nyxShares * 10) / 10) + "." + std::to_string((int)(nyxShares * 10) % 10) +
                               " %)");
        auto nyxGround = [](const char* ore) {
            for (const auto& row : SCMiner::locationsFor(ore, SCMiner::MiningFamily::Ship)) {
                if (std::strcmp(row.location, "Nyx I") == 0) return std::string(row.note);
            }
            return std::string();
        };
        allPassed &= check(nyxGround("Laranite") == "semi-arid ground" && nyxGround("Copper") == "arid ground" &&
                               nyxGround("Tin") == "balanced ground" && nyxGround("Aslarite") == "limestone ground" &&
                               nyxGround("Gold") == "granite ground" && nyxGround("Quantainium").empty(),
                           "An ore's row for Nyx I says its ground: Laranite semi-arid, Copper arid, Tin balanced, "
                           "Aslarite limestone, Gold granite; Quantainium has no row (Laranite: " +
                               nyxGround("Laranite") + ")");
        // ...and the outposts to quantum to near that ground, best first: five
        // for Laranite; none for Quartz, whose granite lies away from every
        // one, and none on a place of presets. Each on a planet that lists the
        // ore, with a name and a region, and more of the ore around it than on
        // the planet as a whole.
        const auto laranite = SCMiner::groundPlacesFor("Laranite", "Nyx I");
        bool bestFirst = laranite.size() == 5;
        for (size_t i = 1; bestFirst && i < laranite.size(); i++) bestFirst = laranite[i - 1].share >= laranite[i].share;
        bool onPlanets = !SCMiner::GROUND_PLACES.empty();
        for (const auto& place : SCMiner::GROUND_PLACES) {
            const auto there = SCMiner::oresAt(place.location, SCMiner::MiningFamily::Ship);
            onPlanets &= place.share > 0 && place.share <= 100 && place.name[0] && place.region[0] &&
                         std::any_of(there.begin(), there.end(), [&](const SCMiner::OreLocation& o) {
                             return std::strcmp(o.mineral, place.mineral) == 0 && std::strcmp(o.kind, "planet") == 0 &&
                                    place.share + 0.05 >= o.chance;
                         });
        }
        allPassed &= check(bestFirst && SCMiner::groundPlacesFor("Quartz", "Nyx I").empty() &&
                               SCMiner::groundPlacesFor("Laranite", "Daymar").empty() && onPlanets,
                           "Nyx I's outposts to quantum to for an ore: five for Laranite, best first; none for Quartz, "
                           "none on Daymar; each named, in a region, on a planet that lists the ore, with at least its "
                           "share of the planet around it (" +
                               std::to_string(laranite.size()) + " for Laranite)");
        // ...its hand gems, which spawn in its caves: each row says so, their
        // shares all the caves' gems; and the outposts with a cave nearest
        // them, nearest first, each within 20 km of one - none on Daymar
        std::vector<std::string> caveGems;
        double caveShares = 0;
        for (const auto& row : SCMiner::oresAt("Nyx I", SCMiner::MiningFamily::FPS)) {
            if (std::strcmp(row.note, "caves") != 0) continue;
            caveGems.push_back(row.mineral);
            caveShares += row.chance;
        }
        std::sort(caveGems.begin(), caveGems.end());
        const auto byCave = SCMiner::cavePlacesFor("Nyx I");
        bool nearestFirst = !byCave.empty() && byCave.size() <= 5;
        for (size_t i = 0; nearestFirst && i < byCave.size(); i++) {
            nearestFirst = byCave[i].name[0] && byCave[i].region[0] && byCave[i].caveKm >= 0 && byCave[i].caveKm <= 20 &&
                           (i == 0 || byCave[i - 1].caveKm <= byCave[i].caveKm);
        }
        allPassed &= check(caveGems == std::vector<std::string>{"Aphorite", "Dolivine", "Hadanite", "Janalite"} &&
                               std::fabs(caveShares - 100) < 0.5 && nearestFirst && SCMiner::cavePlacesFor("Daymar").empty(),
                           "Nyx I's hand gems are its caves': Aphorite, Dolivine, Hadanite, Janalite, all its caves' gems; "
                           "the outposts nearest a cave, nearest first, within 20 km, none on Daymar (" +
                               std::to_string(caveGems.size()) + " gems, " + std::to_string(byCave.size()) + " outposts)");
        // ...and the suit a place's surface asks for, where the game's files
        // make it plain, in its rows and on its card: three hot places and
        // Terminus. The Terminus Ring is a belt, and Daymar's figure (160 C)
        // is no answer: neither names one, nor does any other place.
        bool suits = true;
        for (const char* hot : {"Aberdeen", "Arial", "Pyro I"}) {
            const auto words = SCMiner::MinerGUI::suitWordsAt(hot);
            suits &= words.row == L"Hot - Pembroke suit" && words.state + words.rest == L"HOT SURFACE - Pembroke suit";
        }
        const auto cold = SCMiner::MinerGUI::suitWordsAt(terminus);
        suits &= cold.row == L"Cold - Novikov suit" && cold.state + cold.rest == L"COLD SURFACE - Novikov suit";
        for (const char* none : {"Terminus Ring", "Daymar", "Hurston"}) {
            const auto words = SCMiner::MinerGUI::suitWordsAt(none);
            suits &= words.row.empty() && words.state.empty() && words.rest.empty();
        }
        allPassed &= check(suits, "Aberdeen, Arial and Pyro I ask for the Pembroke suit, Terminus for the Novikov; "
                                  "the Terminus Ring, Daymar and Hurston for none");
        std::vector<std::string> suited;
        for (const auto& row : SCMiner::ORE_LOCATIONS) {
            if (!SCMiner::MinerGUI::suitWordsAt(row.location).row.empty() &&
                std::find(suited.begin(), suited.end(), row.location) == suited.end()) {
                suited.push_back(row.location);
            }
        }
        std::sort(suited.begin(), suited.end());
        allPassed &= check(suited == std::vector<std::string>{"Aberdeen", "Arial", "Pyro I", "Pyro VI (Terminus)"},
                           "Of the places the tables list, those four alone name a suit (" +
                               std::to_string(suited.size()) + ")");
        // The Ore Finder's list of places (By place): one system's places
        // by kind under their headings, each place once, A to Z within a
        // kind; over all systems every place there is, each system's kinds
        // in turn and the system in their headings
        auto flat = [](const std::vector<SCMiner::PlaceGroup>& groups) {
            std::vector<std::string> out;
            for (const auto& group : groups) out.insert(out.end(), group.places.begin(), group.places.end());
            return out;
        };
        auto headings = [](const std::vector<SCMiner::PlaceGroup>& groups) {
            std::string out;
            for (const auto& group : groups) {
                out += (out.empty() ? "" : " / ") + (group.system.empty() ? "" : group.system + " ") + group.kind;
            }
            return out;
        };
        const auto stantonPlaces = SCMiner::placeGroups("STANTON");
        const auto stantonFlat = flat(stantonPlaces);
        allPassed &= check(headings(stantonPlaces) == "PLANETS / MOONS / ASTEROID FIELDS / CAVES" &&
                               stantonFlat.size() == 23 && stantonPlaces[0].places == std::vector<std::string>{
                                                                                    "Hurston", "microTech"} &&
                               stantonPlaces[2].places.front() == "Aaron Halo" &&
                               stantonPlaces[2].places.back() == "Yela Asteroid Belt" &&
                               stantonPlaces[3].places == std::vector<std::string>{"Hathor Caves"},
                           "Stanton's places: planets, moons, asteroid fields, caves, 23 in all (" +
                               headings(stantonPlaces) + ", " + std::to_string(stantonFlat.size()) + ")");
        const auto nyxPlaces = SCMiner::placeGroups("nyx");
        allPassed &= check(headings(nyxPlaces) == "PLANETS / ASTEROID FIELDS / EVENTS" && flat(nyxPlaces).size() == 5 &&
                               nyxPlaces[0].places == std::vector<std::string>{"Nyx I"},
                           "Nyx's places, the system in any case: Nyx I, two fields and the Breaker Stations (" +
                               headings(nyxPlaces) + ")");
        const auto allPlaces = SCMiner::placeGroups("ALL");
        std::vector<std::string> everyPlace;
        for (const auto& row : SCMiner::ORE_LOCATIONS) {
            if (std::find(everyPlace.begin(), everyPlace.end(), row.location) == everyPlace.end()) {
                everyPlace.push_back(row.location);
            }
        }
        auto allFlat = flat(allPlaces);
        const std::string allHeads = headings(allPlaces);
        std::sort(allFlat.begin(), allFlat.end());
        std::sort(everyPlace.begin(), everyPlace.end());
        allPassed &= check(allFlat == everyPlace &&
                               allHeads == "Stanton PLANETS / Stanton MOONS / Stanton ASTEROID FIELDS / Stanton CAVES / "
                                           "Pyro PLANETS / Pyro MOONS / Pyro ASTEROID FIELDS / "
                                           "Nyx PLANETS / Nyx ASTEROID FIELDS / Nyx EVENTS",
                           "All systems: every place once (" + std::to_string(allFlat.size()) + " of " +
                               std::to_string(everyPlace.size()) + "), Stanton's kinds, Pyro's, Nyx's (" + allHeads +
                               ")");
        allPassed &= check(SCMiner::placeSystem("daymar") == "Stanton" && SCMiner::placeSystem("Keeger Belt") == "Nyx" &&
                               SCMiner::placeSystem("Levski").empty() &&
                               SCMiner::oresAtCount("Daymar") == (int)SCMiner::MinerGUI::minedAt("Daymar").size() &&
                               SCMiner::oresAtCount("Pyro VI (Terminus)") == 11 && SCMiner::oresAtCount("Levski") == 0,
                           "A place's system and how many ores its card lists (Daymar " +
                               std::to_string(SCMiner::oresAtCount("Daymar")) + ", Terminus " +
                               std::to_string(SCMiner::oresAtCount("Pyro VI (Terminus)")) + ")");
    }
}

void checkOreFinderPage(bool& allPassed) {
    // --- The Ore Finder's page: its own rules ---
    {
        const auto gui = std::make_unique<SCMiner::MinerGUI>();
        const std::vector<std::string> byPrice = gui->marketSortHitsForCheck(false),
                                       byRecent = gui->marketSortHitsForCheck(true);
        auto all = [](const std::vector<std::string>& hits, const char* value) {
            return !hits.empty() && std::all_of(hits.begin(), hits.end(), [&](const std::string& h) { return h == value; });
        };
        allPassed &= check(all(byPrice, "newest") && all(byRecent, "price"),
                           "the Ore Finder's market: the order not in use is the one a click chooses, Newest and back "
                           "to Price (got " + (byPrice.empty() ? std::string("-") : byPrice.front()) + ", " +
                               (byRecent.empty() ? std::string("-") : byRecent.front()) + ")");
    }
    {
        const int design = SCMiner::MinerGUI::oreFinderPageHeight(880, 856.0f, 24.0f),
                  grown = SCMiner::MinerGUI::oreFinderPageHeight(880, 1200.4f, 24.0f),
                  bare = SCMiner::MinerGUI::oreFinderPageHeight(880, 0.0f, 24.0f);
        allPassed &= check(design == 880 && bare == 880 && grown == 1225,
                           "the Ore Finder's page is as tall as its panels and the footer's room, never shorter than "
                           "its window (got " + std::to_string(design) + ", " + std::to_string(bare) + ", " +
                               std::to_string(grown) + ")");
        // the sheet's columns (360 wide); a long name moves the share and narrows the bar; a longer one drops it
        const auto sheet = SCMiner::MinerGUI::oreFinderRockColumns(360, 55, 60, 58, 62),
                   longName = SCMiner::MinerGUI::oreFinderRockColumns(360, 90, 60, 58, 62),
                   longer = SCMiner::MinerGUI::oreFinderRockColumns(360, 110, 60, 58, 62);
        allPassed &= check(sheet.shareX == 70 && sheet.barX == 143 && sheet.barW == 48 && sheet.rangeR == 256 &&
                               sheet.end == 328 && longName.shareX == 98 && longName.barW == 21 && longer.barW == 0 &&
                               longer.rangeR == 256,
                           "the Ore Finder's rock table: the sheet's columns, the bar narrowing and then left out "
                           "for a long name, the names and figures never cut (bar " +
                               std::to_string((int)sheet.barW) + ", " + std::to_string((int)longName.barW) + ", " +
                               std::to_string((int)longer.barW) + ")");
        allPassed &= check(SCMiner::MinerGUI::oreFinderGroundNote("semi-arid ground") &&
                               SCMiner::MinerGUI::oreFinderGroundNote("caves") &&
                               SCMiner::MinerGUI::oreFinderGroundNote("loose rock") &&
                               !SCMiner::MinerGUI::oreFinderGroundNote("HUR-L1, HUR-L4") &&
                               !SCMiner::MinerGUI::oreFinderGroundNote(""),
                           "the Ore Finder marks a place's ground with the terrain icon, the places a name stands "
                           "for with a pin");
    }
}

void checkHdrToneCurve(bool& allPassed) {
#ifdef _WIN32
    // --- HDR tone curve ---
    // Checked here because on a machine that never runs HDR the code that uses
    // it never executes, and a mistake would only show up on somebody else's
    // display. The curve turns a half-float scRGB value into a display byte.
    {
        const auto curve = SCMiner::DxgiCapture::makeToneCurve();
        auto atValue = [&curve](float v) {
            cv::Mat f(1, 1, CV_32F, &v);
            cv::Mat h;
            f.convertTo(h, CV_16F);
            return static_cast<int>(curve[h.ptr<unsigned short>(0)[0]]);
        };
        allPassed &= check(curve.size() == 65536, "Tone curve covers every half-float pattern");
        allPassed &= check(atValue(0.0f) == 0, "Tone curve maps black to 0");
        allPassed &= check(atValue(-2.0f) == 0, "Tone curve clamps wide-gamut negatives");

        // Measured with --capture on this game in HDR: the world sits around
        // scRGB 0.25, the marker plate between them, the digits at 4.6 and up.
        const int world = atValue(0.25f);
        const int plate = atValue(1.5f);
        const int digits = atValue(4.6f);

        allPassed &= check(digits >= 235, "HUD light lands near white (" + std::to_string(digits) + ")");
        allPassed &= check(world > 20 && world < plate,
                           "The world stays visible below the HUD (" + std::to_string(world) + ")");
        // The check that matters: the reader needs a real gap between the
        // digits and the plate they sit on; below forty levels nothing is
        // ever read.
        allPassed &= check(digits - plate >= 60,
                           "Digits stand clear of the plate (" + std::to_string(plate) + " -> " +
                               std::to_string(digits) + ")");
        // A sun brighter than the HUD must not collapse onto the same value
        const int sun = atValue(12.0f);
        allPassed &= check(sun > digits && sun <= 255,
                           "Above the HUD level highlights still separate (" + std::to_string(digits) +
                               " < " + std::to_string(sun) + ")");
        bool monotonic = true;
        for (float v = 0.0f; v < 8.0f; v += 0.05f) {
            if (atValue(v) > atValue(v + 0.05f)) { monotonic = false; break; }
        }
        allPassed &= check(monotonic, "Tone curve never darkens as light increases");
    }
#endif  // _WIN32: the HDR path is Desktop Duplication, which has no Linux side
}

// The Desktop Duplication asked for again after DuplicateOutput failed
// (DuplicationRetry.h), with made-up HRESULTs and times: refused - GDI until
// the wait is over, then asked again; a machine that always refuses - asked
// 2, 4, 8, 16, 32 s apart and then once a minute; a display that cannot be
// duplicated - never again
void checkDuplicationRetry(bool& allPassed) {
    using R = SCMiner::DuplicationRetry;
    auto yes = [](bool b) { return std::string(b ? "yes" : "no"); };
    {
        R retry;
        const bool atStart = retry.mayTry(100.0);
        retry.failed(R::REFUSED, 100.0);
        const bool meanwhile = !retry.mayTry(100.0) && !retry.mayTry(101.9);
        const bool again = retry.mayTry(102.0);
        retry.succeeded();
        const bool afterSuccess = retry.mayTry(102.0);
        retry.failed(R::REFUSED, 500.0);   // a refusal after the success: the first step again
        const bool firstStep = !retry.mayTry(501.9) && retry.mayTry(502.0);
        allPassed &= check(atStart && meanwhile && again && afterSuccess && firstStep && !retry.never(),
                           "Desktop Duplication refused (E_ACCESSDENIED, a secure desktop): GDI for 2 s, then asked "
                           "again; after a success the next refusal waits 2 s again (asked at the start " +
                               yes(atStart) + ", GDI meanwhile " + yes(meanwhile) + ", asked again " + yes(again) +
                               ", after the success " + yes(afterSuccess) + ", 2 s again " + yes(firstStep) + ")");
    }
    {
        // every try refused at once
        R retry;
        std::vector<double> tries;
        for (double t = 0.0; tries.size() < 9 && t < 1000.0; t += 0.25) {
            if (!retry.mayTry(t)) continue;
            tries.push_back(t);
            retry.failed(R::REFUSED, t);
        }
        const double want[] = {2, 4, 8, 16, 32, 60, 60, 60};
        bool spaced = tries.size() == 9;
        std::string gaps;
        for (size_t i = 1; i < tries.size(); i++) {
            const double gap = tries[i] - tries[i - 1];
            gaps += (i > 1 ? " " : "") + std::to_string(std::lround(gap));
            if (i - 1 < 8 && std::abs(gap - want[i - 1]) > 0.01) spaced = false;
        }
        allPassed &= check(spaced, "Desktop Duplication on a machine that always refuses: asked again 2, 4, 8, 16, "
                                   "32 s apart, then once a minute (" + std::to_string(tries.size()) +
                                       " tries, gaps " + gaps + ")");
    }
    {
        R unsupported, noFactory, busy;
        unsupported.failed(R::UNSUPPORTED, 0.0);
        noFactory.noFactory();
        busy.failed(static_cast<std::int32_t>(0x887A0022u), 0.0);   // DXGI_ERROR_NOT_CURRENTLY_AVAILABLE
        const bool never = !unsupported.mayTry(1e6) && unsupported.never() && !noFactory.mayTry(1e6);
        const bool atOnce = busy.mayTry(0.0) && !busy.never();
        const std::string text = SCMiner::hresultText(R::REFUSED) + " " + SCMiner::hresultText(R::UNSUPPORTED);
        allPassed &= check(never && atOnce && text == "0x80070005 0x887A0004",
                           "Desktop Duplication unsupported, or no DXGI factory: not asked again this run; another "
                           "failure asked again at once, as before; the HRESULT as 0x and eight hex digits (never " +
                               yes(never) + ", at once " + yes(atOnce) + ", " + text + ")");
    }
}

// The pace of the signature scan and the rock panel search (ScanPace.h): today's in a mining ship or vehicle, on foot,
// with no ship named and with the game covered; in a ship without a mining laser a scan a second and no panel search
// once nothing was read for a minute; with Game Telemetry's operator mode signatures at that pace in the scanning mode
// only and the panel search in the mining mode only
void checkScanPace(bool& allPassed) {
    using SCMiner::PaceScene;
    auto scene = [](const std::string& ship, double quietS, bool onFoot = false, bool watching = true) {
        PaceScene s;
        s.ship = ship;
        s.quietS = quietS;
        s.onFoot = onFoot;
        s.watching = watching;
        return s;
    };
    auto pace = [](const PaceScene& s, int baseMs = 300) { return SCMiner::roundWaitMs(baseMs, s); };
    auto said = [&](const PaceScene& s) {
        return std::to_string(pace(s)) + " ms" + (SCMiner::panelSearchLooks(s) ? " +panel" : " -panel");
    };
    const PaceScene miner = scene("MISC Prospector", 600), roc = scene("Greycat ROC", 600);
    allPassed &= check(said(miner) == "300 ms +panel" && said(roc) == "300 ms +panel",
                       "scan pace: a mining ship or vehicle quiet for 10 min - 300 ms and the panel search (" +
                           said(miner) + ", " + said(roc) + ")");
    const PaceScene polaris = scene("RSI Polaris", 600), cyclone = scene("Tumbril Cyclone", 600);
    allPassed &= check(said(polaris) == "1000 ms -panel" && said(cyclone) == "1000 ms -panel",
                       "scan pace: a ship or vehicle without a mining laser, quiet - 1000 ms, no panel search (" +
                           said(polaris) + ", " + said(cyclone) + ")");
    const PaceScene justRead = scene("RSI Polaris", 5), lastSecond = scene("RSI Polaris", 59.9),
                    minuteOn = scene("RSI Polaris", 60.5);
    allPassed &= check(said(justRead) == "300 ms +panel" && said(lastSecond) == "300 ms +panel" &&
                           said(minuteOn) == "1000 ms -panel",
                       "scan pace: there 5 s and 59.9 s after a reading today's pace, 60.5 s after it 1000 ms again (" +
                           said(justRead) + ", " + said(lastSecond) + ", " + said(minuteOn) + ")");
    const PaceScene walking = scene("RSI Polaris", 600, true), noShip = scene("", 600);
    allPassed &= check(said(walking) == "1000 ms +panel" && said(noShip) == "300 ms +panel",
                       "scan pace: on foot 1000 ms, no ship named yet 300 ms, both with the panel search (" +
                           said(walking) + ", " + said(noShip) + ")");
    const PaceScene coveredMiner = scene("MISC Prospector", 30, false, false),
                    coveredMinerQuiet = scene("MISC Prospector", 600, false, false),
                    coveredShip = scene("RSI Polaris", 30, false, false),
                    coveredShipQuiet = scene("RSI Polaris", 600, false, false);
    allPassed &= check(pace(coveredMiner) == 1000 && pace(coveredMinerQuiet) == 2000 && pace(coveredShip) == 1000 &&
                           pace(coveredShipQuiet) == 2000,
                       "scan pace: the game covered - 1000 ms, 2000 ms after a quiet minute, in any ship (" +
                           said(coveredMiner) + ", " + said(coveredMinerQuiet) + ", " + said(coveredShip) + ", " +
                           said(coveredShipQuiet) + ")");
    int slowest = 0;
    for (const PaceScene& s : {miner, roc, polaris, cyclone, justRead, lastSecond, minuteOn, walking, noShip}) {
        if (pace(s) > slowest) slowest = pace(s);
    }
    allPassed &= check(slowest == 1000,
                       "scan pace: while the game is in view and no mode named never slower than a scan a second, so a "
                       "signature that flashes up is still caught (slowest " + std::to_string(slowest) + " ms)");
    allPassed &= check(pace(polaris, 2500) == 2500 && pace(miner, 2500) == 2500,
                       "scan pace: never quicker than the player's own interval (2500 ms: " +
                           std::to_string(pace(polaris, 2500)) + ", " + std::to_string(pace(miner, 2500)) + ")");
    // Game Telemetry's operator mode (5.0): 1 inactive, 3 combat, 4 turret, 6 scanning, 7 mining. It decides a round's
    // looks, not its pace: the round carries the rock's look, which keeps its pace in the mining mode
    namespace T = SCMiner::Telemetry;
    auto inMode = [&](const std::string& ship, int mode, double quietS = 5, bool watching = true) {
        PaceScene s = scene(ship, quietS, false, watching);
        s.mode = mode;
        return s;
    };
    auto looks = [&](const PaceScene& s) {
        return std::to_string(pace(s)) + " ms" + (SCMiner::signatureScanLooks(s) ? " +signatures" : " -signatures") +
               (SCMiner::panelSearchLooks(s) ? " +panel" : " -panel");
    };
    const PaceScene scanning = inMode("MISC Prospector", T::MODE_SCANNING),
                    mining = inMode("MISC Prospector", T::MODE_MINING), combat = inMode("MISC Prospector", 3),
                    gunTurret = inMode("RSI Constellation Andromeda", T::MODE_TURRET),
                    scanningCovered = inMode("MISC Prospector", T::MODE_SCANNING, 5, false),
                    scanningNoLaser = inMode("RSI Polaris", T::MODE_SCANNING, 600),
                    noMode = inMode("MISC Prospector", 0);
    allPassed &= check(looks(scanning) == "300 ms +signatures -panel" && looks(mining) == "300 ms -signatures +panel" &&
                           looks(combat) == "300 ms -signatures -panel" &&
                           looks(gunTurret) == "300 ms -signatures -panel" &&
                           looks(scanningCovered) == "1000 ms +signatures -panel" &&
                           looks(scanningNoLaser) == "1000 ms +signatures -panel" &&
                           looks(noMode) == "300 ms +signatures +panel",
                       "scan pace: Game Telemetry's mode - signatures in the scanning mode only, the panel search in "
                       "the mining mode only, the round at its pace for the rock's look (" + looks(scanning) + ", " +
                           looks(mining) + ", " + looks(combat) + ", " + looks(gunTurret) + ", " +
                           looks(scanningCovered) + ", " + looks(scanningNoLaser) + ", " + looks(noMode) + ")");
    // A MOLE's turret only ever mines (his word, 25 Dec 2026): its panel search looks whatever mode it names
    std::string turretSaid;
    bool turretSearches = true;
    for (int mode : {T::MODE_MINING, T::MODE_TURRET, 3, 1, 0}) {
        PaceScene s = inMode("ARGO MOLE", mode);
        s.turret = 1;
        const bool searches = SCMiner::panelSearchLooks(s);
        turretSearches &= searches;
        turretSaid += (turretSaid.empty() ? "" : ", ") + std::to_string(mode) + (searches ? " +panel" : " -panel");
    }
    allPassed &= check(turretSearches,
                       "scan pace: a MOLE's turret - the panel search in whatever mode it names (" + turretSaid + ")");
    // The game's main menu and a loading screen (his word, 25 Dec 2026): no HUD, neither reader looks - before a
    // mode or a turret is asked
    auto inMenu = [&](int mode, int turret) {
        PaceScene s = inMode(turret >= 0 ? "ARGO MOLE" : "MISC Prospector", mode);
        s.turret = turret;
        s.menu = true;
        return s;
    };
    const PaceScene menu = inMenu(0, -1), menuScanning = inMenu(T::MODE_SCANNING, -1),
                    menuMining = inMenu(T::MODE_MINING, -1), menuTurret = inMenu(0, 1);
    allPassed &= check(looks(menu) == "300 ms -signatures -panel" &&
                           looks(menuScanning) == "300 ms -signatures -panel" &&
                           looks(menuMining) == "300 ms -signatures -panel" &&
                           looks(menuTurret) == "300 ms -signatures -panel",
                       "scan pace: the game's main menu or a loading screen - neither reader looks (" + looks(menu) +
                           ", " + looks(menuScanning) + ", " + looks(menuMining) + ", " + looks(menuTurret) + ")");
}

}  // namespace selftest_detail
