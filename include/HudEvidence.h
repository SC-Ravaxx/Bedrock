#pragma once

#include <algorithm>
#include <vector>

// What the HUD readers need before a value goes on screen: evidence from
// another reader or another look, not the same pixels read twice.
//
// Measured on the 17 Nov 2026 PTU recording at the app's own look rate
// (three looks a second, every live sighting of the afternoon) and under the
// small changes a patch or another screen makes (1080 / 2160 lines, the view
// 5 % larger or smaller, strokes a pixel bolder or thinner, gamma, a darker
// picture, another hue): the readers misread a plate now and then on every
// one of them, and the misreading comes back on the next looks - the same
// plate in the same light.

namespace SCMiner {

// Who read a radar signature on one look, for the scan's window
// (Application::processScanWithGUI). Two readers look at every marker: the
// glyph reader (the HUD's own digit shapes) and the second reader (a
// recogniser of whole lines). They fail in different ways, so one backing
// the other is evidence; one of them alone, look after look, is not.
struct SignatureVoice {
    bool glyphs = false;     // the glyph reader read this value on the look
    bool line = false;       // the second reader read it: agreed, overruled or alone
    bool contested = false;  // the other reader read ANOTHER value on the same row
};

// Whether a signature may be shown, on what this look and the window's earlier
// looks of the same value said: the glyph reader read it at least once, and
// the second reader read it too or never read another value of it.
// - The line alone never decides: it reads a plate's pin as a figure on look
//   after look (7,200 as 27,200, 16,000 as 186,000), and the glyph reader,
//   which knows the pin, then reads nothing at all.
// - A value the other reader read otherwise waits until both read it: the
//   glyphs read a 3,200 as 3,900 twice while the line read 3,200 both times,
//   a 6,000 as 6,800 at 94 % beside the line's 6,000; the line overruled a
//   16,000 as 18,000 three times while the glyphs read 16,000.
// On the PTU recording at native size this holds no value the app showed
// (24 of 24 still shown) and stops every wrong one under the changes above;
// on its own live logs of 17 Nov it shows 41 of 41 PTU values per sighting.
inline bool heardEnough(const std::vector<SignatureVoice>& voices) {
    bool glyphs = false, line = false, contested = false;
    for (const SignatureVoice& v : voices) {
        glyphs = glyphs || v.glyphs;
        line = line || v.line;
        contested = contested || v.contested;
    }
    if (!glyphs) return false;
    return line || !contested;
}

// The laser's range the rock view shows, from the figures the gauge read on
// the last looks (any order; the caller keeps the last five of 15 s): the
// middle one - the upper of the two middle ones of an even count - and only
// once three looks read one; 0 (none) before. A figure misread once is never
// the middle of three: on the Golem's gauge a bolder stroke read the first
// look of an approach as 294 for 284, and with one or two readings that
// figure was the one shown, for two seconds.
inline int shownLaserRange(std::vector<int> figures) {
    constexpr size_t LEAST = 3;
    if (figures.size() < LEAST) return 0;
    std::sort(figures.begin(), figures.end());
    return figures[figures.size() / 2];
}

}  // namespace SCMiner
