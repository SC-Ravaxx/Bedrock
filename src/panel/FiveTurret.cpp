// The MOLE turret's row on bright ground: its label column found in the
// labels' own colour, taken from the column the ink saw there under the
// turret's bar, and kept only where the line reader reads the label words
// beside it. No figure is read here.

#include "PanelFive.h"

#include "DevSwitch.h"
#include "TextLineReader.h"

#include <opencv2/imgproc.hpp>

#include <cstdio>
#include <string>
#include <vector>

#include "PanelFiveDetail.h"

namespace SCMiner {

namespace five_detail {

// Sunlit grass behind the turret's row is as bright as its labels in the
// brightest channel, and its tufts as large as their strokes: on his MOLE
// session of 1 December 2026 (232327) the turret's first rock (1051 kg, on
// sunlit yellow-green grass) had no look whose turret column reached the
// turret's bar, while its dark second rock (595 kg) stood there at 0.79 to
// 0.87 on every look. The labels keep their own colour (the MOLE's orange,
// paler in the sun), the grass has another: the column the ink saw in the
// turret's row under its bar, from the bar a column is looked for at
// (SCMINER_FIVE_BAR), gives the colour - the labels' own colour where it
// stands at the labels (labelColourAt), the ground's where it does not -,
// and the column is looked for again about that place in the ink of that
// colour (colourInkOf, refineColumnAt). Taken where it stands at the
// turret's bar there and the line reader reads two of MASS, RESISTANCE and
// INSTABILITY beside it (labelWordsAt: at a panel's sure columns 2 or 3 on
// 300 of 300 looks, one row off 0 of 60), or where it stands at
// TURRET_THREE_WORDS_BAR and the line reader reads all three. So the colour
// comes from the panel itself, never from a table per ship, and the place
// from the turret's row as the ink found it. A look seen so is weak
// (readPanelFive: as one by colour under the sure bar,
// FiveLook::colourBelowBar) - it agrees, or gives a rock where the game's
// data vouch for it, never alone.
// SCMINER_FIVE_NO_TURRET_COLOUR=1: never (the bench, for comparing);
// SCMINER_FIVE_TURRET_PROBE=1: everything measured into the note, nothing
// taken (the bench's replica).
//
// The turret's row over sunlit rock (5.0 PTU 13461600, his snapshot of 18
// December 2026, 110630): its labels pale (248/220/200; 249/154/93 on the
// grass of 1 December), the column at 0.64 in the ink and in that colour,
// and the line reader read all three label words there. Off the panel the
// colour column stayed at 0.37 to 0.64 over the 500 looks of 1 December
// (turret round 1); the two at 0.62 and 0.64 read no label word.
constexpr double TURRET_THREE_WORDS_BAR = 0.6;

TurretLook turretByColour(const cv::Mat& bgr, const cv::Mat& ink, const Column& underneath, double screen,
                          const cv::Rect& turretBand, double floorBar, double turretBar, TextLineReader& lines) {
    TurretLook look;
    static const bool off = DEV_ENV("SCMINER_FIVE_NO_TURRET_COLOUR") != nullptr;
    static const bool probe = DEV_ENV("SCMINER_FIVE_TURRET_PROBE") != nullptr;
    if (off) return look;
    char note[240];
    if (probe) {
        std::snprintf(note, sizeof(note), "; tprobe ink %.2f at %d,%d x%.3f", underneath.score, underneath.labels.x,
                      underneath.labels.y, underneath.scale);
        look.note = note;
    }
    if (underneath.score < (probe ? 0.3 : floorBar) || underneath.score >= turretBar ||
        !turretRow(underneath.labels, bgr.size()) || bgr.type() != CV_8UC3 || ink.type() != CV_32F)
        return look;
    cv::Vec3f colour;
    if (!labelColourAt(bgr, ink, underneath, colour)) {
        if (probe) look.note += " no colour";
        return look;
    }
    const cv::Rect part = turretBand & cv::Rect(0, 0, ink.cols, ink.rows);
    if (part.area() <= 0) return look;
    cv::Mat coloured = cv::Mat::zeros(ink.size(), CV_32F);
    colourInkOf(bgr(part), ink(part), colour).copyTo(coloured(part));
    const Column there = refineColumnAt(coloured, underneath.labels, underneath.scale, screen);
    if (probe) {
        std::snprintf(note, sizeof(note), " rgb %.0f/%.0f/%.0f colour %.2f at %d,%d x%.3f", colour[2], colour[1],
                      colour[0], there.score, there.labels.x, there.labels.y, there.scale);
        look.note += note;
    }
    if (there.score < TURRET_THREE_WORDS_BAR || !turretRow(there.labels, bgr.size())) return look;
    std::string texts;
    const int words = labelWordsAt(bgr, there.labels, there.scale, lines, probe ? &texts : nullptr);
    if (probe) {
        std::snprintf(note, sizeof(note), " words %d '%.60s'", words, texts.c_str());
        look.note += note;
        return look;
    }
    if (words < (there.score >= turretBar ? 2 : 3)) return look;
    look.taken = true;
    look.column = there;
    std::snprintf(note, sizeof(note), "; turret by colour (ink %.2f) words %d", underneath.score, words);
    look.note = note;
    return look;
}

// The label column of a language pack that shortens the labels - MASS:, RES:,
// INST: on every 5.0 panel, as StarStrings writes them (the 4.10 reader knew
// them: SHAPE_TURRET_LABELS) - made of the game's own glyphs in the label
// column at size 1: MASS: as it is; RES: the R and E of RESISTANCE: and the
// S: of MASS:; INST: the INST of INSTABILITY: and the colon of MASS:, two
// units after the T as on his snapshots of 20 December 2026. The rows stand
// 27 units apart from the shape's top; the rest is the shape's own ground.
constexpr int ROWS_APART = 27;
constexpr int RES_KEPT = 22;                    // RESISTANCE:'s R and E, x 0 to 21
constexpr int MASS_S_FROM = 34, MASS_S_TO = 50; // MASS:'s last S and its colon, x 34 to 49
constexpr int INST_KEPT = 34;                   // INSTABILITY:'s INST, x 0 to 33
constexpr int COLON_FROM = 43;                  // MASS:'s colon from the column before it, to MASS_S_TO
constexpr int INST_COLON_AT = 36;               // ...set two units after INST's T
constexpr float GROUND_UNDER = 20.0f;           // the shape's ground: the median of what stands under this

const cv::Mat& shortLabelShape() {
    static const cv::Mat shape = [] {
        const cv::Mat& game = columnShape();
        if (game.empty() || game.cols < MASS_S_TO || game.rows <= 2 * ROWS_APART) return cv::Mat();
        std::vector<float> ground;
        for (int y = 0; y < game.rows; y++) {
            for (int x = 0; x < game.cols; x++) {
                if (game.at<float>(y, x) < GROUND_UNDER) ground.push_back(game.at<float>(y, x));
            }
        }
        if (ground.empty()) return cv::Mat();
        std::nth_element(ground.begin(), ground.begin() + (std::ptrdiff_t)(ground.size() / 2), ground.end());
        cv::Mat out(game.size(), CV_32F, cv::Scalar(ground[ground.size() / 2]));
        const int instRows = game.rows - 2 * ROWS_APART;
        game(cv::Rect(0, 0, game.cols, ROWS_APART)).copyTo(out(cv::Rect(0, 0, game.cols, ROWS_APART)));
        game(cv::Rect(0, ROWS_APART, RES_KEPT, ROWS_APART)).copyTo(out(cv::Rect(0, ROWS_APART, RES_KEPT, ROWS_APART)));
        game(cv::Rect(MASS_S_FROM, 0, MASS_S_TO - MASS_S_FROM, ROWS_APART))
            .copyTo(out(cv::Rect(RES_KEPT, ROWS_APART, MASS_S_TO - MASS_S_FROM, ROWS_APART)));
        game(cv::Rect(0, 2 * ROWS_APART, INST_KEPT, instRows))
            .copyTo(out(cv::Rect(0, 2 * ROWS_APART, INST_KEPT, instRows)));
        game(cv::Rect(COLON_FROM, 0, MASS_S_TO - COLON_FROM, instRows))
            .copyTo(out(cv::Rect(INST_COLON_AT, 2 * ROWS_APART, MASS_S_TO - COLON_FROM, instRows)));
        return out;
    }();
    return shape;
}

// Feedback 9 (20 December 2026, 5.0 LIVE, Linux, SDR 2560x1440, a language
// pack): in the MOLE turret nothing was read. The game's label column matched
// his turret's labels at 0.52 to 0.53 (its RESISTANCE: and INSTABILITY: run
// 55 to 60 units on over the ground), under the turret's bar; the short
// column at 0.82 in the same ink on all three of his snapshots, each time the
// best place in the turret's band, and the long labels of the owner's
// snapshot of 18 December at 0.42 (0.59 elsewhere in the band). The short
// column is the turret's where it stands at the turret's bar and the line
// reader reads two of MASS, RES and INST beside it, as turretByColour takes
// one at the bar; the look is then as one the game's column found there.
// Price: one more search of the turret's band where the game's column stands
// under the turret's bar.
constexpr int TURRET_SHORT_WORDS = 2;

Column turretColumn(const cv::Mat& bgr, const cv::Mat& ink, const cv::Rect& turretBand,
                    const std::vector<double>& scales, double turretBar, TextLineReader* lines, std::string& note) {
    note.clear();
    const Column game = findColumn(ink, turretBand, scales);
    if (game.score >= turretBar || !lines || !lines->ready() || DEV_ENV("SCMINER_FIVE_NO_LINES") ||
        bgr.type() != CV_8UC3)
        return game;
    const Column pack = findColumnOf(shortLabelShape(), ink, turretBand, scales);
    if (pack.score < turretBar) return game;
    static const char* const SHORT_WORDS[3] = {"MASS", "RES", "INST"};
    const int words = labelWordsAt(bgr, pack.labels, pack.scale, *lines, nullptr, SHORT_WORDS);
    if (words < TURRET_SHORT_WORDS) return game;
    char text[96];
    std::snprintf(text, sizeof(text), "; turret by short labels (game's %.2f) words %d", game.score, words);
    note = text;
    return pack;
}

}  // namespace five_detail

}  // namespace SCMiner
