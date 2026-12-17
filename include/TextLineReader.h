#pragma once

#include <opencv2/core.hpp>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "GlyphReader.h"

namespace SCMiner {

// The second reader: a small neural text recogniser run on the row of
// digits the glyph reader cut, as a second opinion on its value and as a
// reader of its own where the glyph reader gives up.
//
// The model is the recognition half of PaddleOCR - PP-OCRv4, 10.8 MB,
// Apache-2.0 - run through OpenCV's dnn module, so nothing is added beside
// the OpenCV Bedrock already carries. It reads one line of text, whatever
// the font, the glow or the colour of the plate; it does not find lines.
// Finding is what the glyph reader's locator and pin check do well, so the
// two are put together that way round: the glyph reader says WHERE the
// digits are (Reading::digitBox), this one says what they read.
//
// Measured on 230 labelled frames (MOLE, Prospector, Golem, every
// light): the glyph reader alone 176 right, 5 wrong, 49 not read. Every
// one of its 5 wrong values the recogniser read correctly, and on 23 of
// the frames it could not read the recogniser could. Its own mistakes are
// of two kinds - a lost leading digit (4,000 for 44,000), which the digit
// count below catches, and 6/8 or 3/2 in a hard light - and it is the
// second kind that the scan's repetition rule is there for: a value only
// this reader saw is never shown off a single frame.
class TextLineReader {
public:
    // How many candidates of one scan it reads where the glyph reader
    // accepted nothing. A line costs 50-60 ms on six threads, 75-95 with the
    // game running beside it; on the labelled frames every value it found
    // came from the first or second marker-like candidate.
    static constexpr int FALLBACK_CANDIDATES = 2;

    TextLineReader();
    ~TextLineReader();
    TextLineReader(const TextLineReader&) = delete;
    TextLineReader& operator=(const TextLineReader&) = delete;

    // The model and its alphabet (one character per line, PaddleOCR's
    // ppocr_keys_v1.txt). False when OpenCV could not build the net - the
    // scan then simply goes on with the glyph reader alone.
    bool load(const void* model, size_t modelBytes, const std::string& keys);
    // The exe carries two models of the same net, and the reader's owner
    // says which it runs. Shipped (resources/textline.onnx) reads every line
    // as it has since 2.6.5. Five (resources/textline_five.onnx) has its
    // weights fine-tuned on 5.0's HUD lettering: on five 5.0 bench sets it
    // reads 85 rocks right where Shipped reads 74, but on LIVE 4.10 the
    // first such model read nothing by line on the MOLE pilot seat's HDR
    // panel and a 5022 kg as 522. So the 5.0 panel and its composition list
    // are read with Five, everything else - 4.10's panels, the signatures,
    // the loadout, the terminals - with Shipped.
    enum class Model { Shipped, Five };
    // The model the exe carries (resources TEXTLINE_MODEL or
    // TEXTLINE_MODEL_FIVE) with its alphabet (TEXTLINE_KEYS). Dev builds:
    // SCMINER_TEXTLINE_MODEL and SCMINER_TEXTLINE_MODEL_FIVE name a file to
    // run instead.
    bool loadEmbedded(Model model = Model::Shipped);
    bool ready() const;
    // Which model it loaded, its size and its bytes' FNV-1a hash (0 for
    // bytes handed to load(), which it does not keep) - what the self-test
    // checks each owner by. The hash is worked out when asked.
    Model model() const;
    size_t modelBytes() const;
    std::uint64_t modelHash() const;

    struct Line {
        std::string text;     // what it read, UTF-8
        double mean = 0.0;    // mean certainty of the characters kept, 0..1
        double least = 0.0;   // the least certain of them
        double ms = 0.0;      // the net's own time
    };
    // The whole picture read as one line of text
    Line read(const cv::Mat& bgr);

    // What read() decides from: for each step of the net's output a
    // probability over its classes (0 is CTC's blank, k the alphabet's k-th
    // character), steps x classes in CV_32F, the picture prepared as read()
    // prepares it. Empty when the reader is not ready.
    cv::Mat probabilities(const cv::Mat& bgr);
    // ...of several pictures, as many out as in, in order: side by side on up to `nets` nets - the reader's own and
    // the copies of the model reading ahead loads (expectRows), each picture the very same as read alone
    std::vector<cv::Mat> probabilities(const std::vector<cv::Mat>& pictures, size_t nets = 1);
    // Several pictures each read as one line of text, side by side as probabilities() reads them (a line's ms: its
    // share of their time)
    std::vector<Line> readSideBySide(const std::vector<cv::Mat>& pictures, size_t nets);
    // What read() makes of probabilities: the likeliest class at every step,
    // repeats merged, blanks dropped (its text, mean and least certainty)
    Line decode(const cv::Mat& probabilities) const;
    // A text as classes of the alphabet, one a character; false where a
    // character is not in it - such a text cannot be weighed
    bool classesOf(const std::string& utf8, std::vector<int>& classes) const;
    // ln P(text) on a line's probabilities: the sum over every run of steps
    // that comes to the text once repeats are merged and blanks dropped (CTC's
    // forward pass, in logs). -infinity where the text cannot be laid on the
    // steps (a doubled letter needs a blank between).
    static double logLikelihood(const cv::Mat& probabilities, const std::vector<int>& classes);

    // A signature in a line of text: "68,000" or "68.000". The HUD always
    // sets the thousands separator, so a bare run of digits - a distance,
    // a clock, a pin read as "2" in front of the number - does not count.
    struct Number {
        int value = 0;
        int digits = 0;   // the figures it is written with
    };
    static std::optional<Number> signatureIn(const std::string& text);

    // Whether a line writes its number as no signature is written: a group
    // of four figures or more after the separator ("100.000000 s." - the
    // PTU's server queue, also read "100:0000"), or a decimal or two with a
    // unit after them ("290.0m", "5.0km" - the distance under a 5.0 mining
    // tag, a LAMP label). The HUD writes a signature as a whole number with
    // a comma every three figures and nothing after it. The first number
    // written with a separator decides: the pin in front of the row, read as
    // "2." or a figure, writes none. Letters the recogniser makes of a figure
    // count as the figure only for 'o'; one it adds at the plate's edge
    // ("2,000l") is not taken for a fourth figure.
    // Under softer lettering - other screen sizes, bolder or thinner strokes,
    // a darker or dimmer picture (round 8 of the 5.0 HUD readers, frames made
    // from 17 November 2026's) - the recogniser writes a distance's m as an n
    // ("290.0n" under the mining tag, which the glyphs read as 2,000 on 14 of
    // them; "600.9n" and "421.8n" under 4.10's LAMP labels, 6,000 and 4,210 on
    // the frames of its recordings) and the queue's full stop as a colon
    // ("100:000", 10,000 by the glyphs on 4). The HUD writes neither in a
    // signature: an n after the decimals counts as the unit, and a colon as
    // the separator says no signature - of the 240 values with a line on
    // rounds 2 and 3's benches (2,598 frames), only those two LAMP labels'.
    static bool writtenAsNoSignature(const std::string& text) {
        std::string t = text;
        for (const auto& [wide, plain] : {std::pair<const char*, char>{"\xEF\xBC\x8C", ','},
                                          std::pair<const char*, char>{"\xEF\xBC\x8E", '.'}}) {
            for (size_t at; (at = t.find(wide)) != std::string::npos;) t.replace(at, std::string(wide).size(), 1, plain);
        }
        for (char& c : t) {
            if (c == 'o' || c == 'O') c = '0';
        }
        auto digit = [&](size_t i) { return i < t.size() && t[i] >= '0' && t[i] <= '9'; };
        auto unit = [&](size_t i) {
            return i < t.size() && (t[i] == 'm' || t[i] == 'k' || t[i] == 's' || t[i] == 'n');
        };
        for (size_t i = 0; i < t.size(); i++) {
            if (!digit(i) || (i > 0 && digit(i - 1))) continue;
            size_t j = i;
            while (digit(j)) j++;
            bool separated = false;
            while (j < t.size() && (t[j] == ',' || t[j] == '.' || t[j] == ':') && digit(j + 1)) {
                if (t[j] == ':') return true;
                size_t k = j + 1;
                while (digit(k)) k++;
                const size_t group = k - j - 1;
                if (group > 3) return true;
                if (group < 3 && (unit(k) || (k < t.size() && t[k] == ' ' && unit(k + 1)))) return true;
                separated = true;
                j = k;
            }
            if (separated) return false;
            i = j;
        }
        return false;
    }

    // The separator of the first number a line writes with one - ',' '.' or
    // ':' - or 0 where it writes none (a pin read as "2." writes none).
    static char separatorOf(const std::string& text) {
        auto digit = [&](size_t i) { return i < text.size() && text[i] >= '0' && text[i] <= '9'; };
        for (size_t i = 0; i + 1 < text.size(); i++) {
            if (!digit(i)) continue;
            const unsigned char c = (unsigned char)text[i + 1];
            if ((c == ',' || c == '.' || c == ':') && digit(i + 2)) return (char)c;
            // the full-width comma and full stop of the recogniser's alphabet
            if (c == 0xEF && i + 3 < text.size() && (unsigned char)text[i + 2] == 0xBC && digit(i + 4)) {
                if ((unsigned char)text[i + 3] == 0x8C) return ',';
                if ((unsigned char)text[i + 3] == 0x8E) return '.';
            }
        }
        return 0;
    }

    // Whether a word or a colon stands right before the first number a line
    // writes with a separator: "wait: 100.000", "wait 100.000". A marker's
    // plate has its pin there and nothing else. Read so on every line of
    // round 2's frames (PTU 17 November 2026 and 4.10, 1598), the recogniser
    // made a figure, a letter, a stop or nothing of the pin on all 141 rows
    // it read a signature from ("Q7,200", "2. 11.700", "0 17,080"); a word or
    // a colon came only before the queue's number.
    static bool wordBefore(const std::string& text) {
        auto digit = [&](size_t i) { return i < text.size() && text[i] >= '0' && text[i] <= '9'; };
        auto letter = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
        for (size_t i = 0; i + 2 < text.size(); i++) {
            if (!digit(i) || (i > 0 && digit(i - 1))) continue;
            size_t j = i;
            while (digit(j)) j++;
            const unsigned char c = j < text.size() ? (unsigned char)text[j] : 0;
            const bool separated = ((c == ',' || c == '.' || c == ':') && digit(j + 1)) ||
                                   (c == 0xEF && j + 3 < text.size() && digit(j + 3));
            if (!separated) {
                i = j;
                continue;
            }
            size_t k = i;
            while (k > 0 && text[k - 1] == ' ') k--;
            if (k == 0) return false;
            if (text[k - 1] == ':') return true;
            return k >= 2 && letter(text[k - 1]) && letter(text[k - 2]);
        }
        return false;
    }

    // Where to read inside the candidate crop: the glyph reader's row with a
    // little room around it - less on the left, where the pin is, which the
    // recogniser otherwise reads as a "2" in front of the number.
    static cv::Rect lineAround(const cv::Rect& digitBox, const cv::Size& crop);

    // What it makes of one candidate, in the terms the scan decides by
    enum class Verdict {
        None,      // nothing it would stand behind
        Agrees,    // it read the glyph reader's value
        Differs,   // it read another table value, where the glyph reader hesitated: it overrules
        Doubts,    // it read another table value, where the glyph reader was sure: it does not
        Reads,     // it read a table value where the glyph reader accepted none
        // the line writes its number as no signature is written
        // (writtenAsNoSignature): the row the glyph reader read is no marker's
        Refutes,
    };
    struct Opinion {
        Verdict verdict = Verdict::None;
        int value = 0;
        Line line;
        // the row read again with the pin's room on its left, where the line
        // wrote its number with a full stop (see judge)
        Line left;
    };
    // `source` is the picture the candidate was cut from and `origin` where
    // the candidate's top-left corner sat in it. The line is cut from the
    // source, so the room around the digits does not depend on how tightly
    // the locator cut the candidate: two to five pixels lost at a crop's
    // edge can turn 16,780 into 18,780.
    // `accepted` is the glyph reader's value when it accepted one; `known`
    // says what the tables know. A number is only taken when it is a table
    // value and has no digit fewer than the row the glyph reader cut, less
    // one for a stray the cutter counted in (the pin's tip, a comma blob).
    //
    // Where the two differ, the glyph reader's own certainty decides who
    // is heard. Of fourteen disagreements on file the neural reader was
    // right in all eight where the glyph reader had hesitated - a digit
    // whose best and second-best template scored within a point
    // (Reading::minMargin), the 6-or-8 and 3-or-9 its own mistakes come
    // from - or had a digit fewer (7,200 for 72,000), and wrong in all four
    // where the glyph reader had been sure: 9s read as 8 or 0 on a plate
    // washed out to white, a 6 as 8. So it overrules the first kind
    // (Differs) and only casts doubt on the second (Doubts).
    Opinion judge(const cv::Mat& source, const cv::Point& origin, const GlyphReader::Reading& reading,
                  std::optional<int> accepted, const std::function<bool(int)>& known);

    // How a disagreement is settled, without a picture in it: one copy of
    // the rule, which judge() uses and the self-test can put figures into.
    // The second reader overrules a glyph reading when it is sure of its own
    // line, when the glyph reader hesitated over a digit, or when the two
    // do not even agree on how many digits there are; otherwise it is noted
    // and the glyph reader keeps its value.
    static Verdict settle(const GlyphReader::Reading& reading, int accepted, int lineValue, double lineMean);

    // For the log: "agrees", "differs", ...
    static const char* name(Verdict v);

    // Reading ahead (the 5.0 panel's looks; speed round 1, 8 December 2026):
    // the rows a look has cut, in the groups the steadier reads together.
    // Rows read side by side - each on a net of its own, on one thread: this
    // reader's own and copies of its model, loaded the first time they are
    // needed: at the first row asked for, the rows the last hand-over of as
    // many groups asked for (a standing panel's looks ask for the same rows);
    // when a second row of a group is asked for, the rest of that group; while
    // no hand-over is remembered, a group's first row read with all its rows.
    // From the first hand-over on every reading of this reader is kept with
    // its picture's bytes (the last 64): a read of the very same picture, every
    // byte the same, takes what was read, and any other picture is read. The
    // net's answer does not depend on how many threads run it (light round 4:
    // single-threaded copies of the model read bit-alike on every bench set),
    // so each reading is the one a read alone gives - only the time changes.
    // Off until a look hands rows over; SCMINER_NO_READ_AHEAD=1 (dev): never.
    void expectRows(const std::vector<std::vector<cv::Mat>>& groups);
    // ...what it did since, for the self-test and the bench: readings taken
    // from what was kept, readings made side by side, readings made alone
    struct AheadCounts {
        long kept = 0;
        long sideBySide = 0;
        long alone = 0;
    };
    AheadCounts aheadCounts() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    // read(): a reading of the very same picture kept or read ahead with its
    // group (expectRows), and every reading made alone kept
    bool readAhead(const cv::Mat& input, Line& out);
    void keepReading(const cv::Mat& input, const Line& line);
};

}  // namespace SCMiner
