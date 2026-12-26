// The self-test of the GUI's words and rules: notebook names, the colour sets, notes
// (links, suggestions, line breaks), window sizes, the updater's arithmetic, the tour,
// the rail's order, where a typed field's caret stands, a font's size off the
// half pixel (the window's and the overlay's), the overlay in screen captures, and the
// system-wide keys handed to the desktop's portal on Linux.
#include "SelfTestSupport.h"
#include "../gui/Cockpit.h"
#include "../gui/GuiInternal.h"
#ifndef _WIN32
#include "LinuxDesktop.h"
#include "LinuxWindows.h"
#include "PortalHotkeys.h"
#include "Win32Shim.h"   // MOD_ and VK_
#endif
#include "MarkerLabel.h"
#include "PageScroll.h"
#include "RailOrder.h"
#include "OverlayScreens.h"
#include "OverlayStrip.h"
#include "TypeSetting.h"
#include "TypedLine.h"

#include <climits>

namespace selftest_detail {

void checkNotebookNames(bool& allPassed) {
    // --- Notebook: the names it will let onto the disk ---
    {
        using SCMiner::NoteBook;
        allPassed &= check(NoteBook::sanitise("a/b*c?d\"e<f>g|h") == "abcdefgh",
                           "a note name drops what Windows forbids in a file name");
        allPassed &= check(NoteBook::sanitise("   ") == "Untitled",
                           "a note named nothing still gets a file");
        allPassed &= check(NoteBook::sanitise("CON") == "CON note",
                           "the names Windows keeps for itself are stepped around");
        allPassed &= check(NoteBook::sanitise(" Aaron Halo . ") == "Aaron Halo",
                           "a name does not start or end on a space or a dot");
    }
}

void checkColours(bool& allPassed) {
    // --- The colours (the settings' gear): the sets made for colour
    //     blindness keep apart what has to be told apart, as someone with
    //     that kind sees it; the file; and nothing makes a window unreadable ---
    {
        namespace C = SCMiner::Colours;
        using C::Vision;
        const C::Scheme& bedrock = C::preset(C::Set::Bedrock);
        char line[200];
        // The simulation itself: white and black stay as they are, and
        // Bedrock's own Epic and Rare - violet and blue - run together for
        // deuteranopia, as the literature has them do. A check that never
        // fails would pass every set.
        bool still = true;
        for (Vision v : {Vision::Protanopia, Vision::Deuteranopia, Vision::Tritanopia}) {
            still &= C::seenWith(C::rgb(255, 255, 255), v) == C::rgb(255, 255, 255) &&
                     C::seenWith(C::rgb(0, 0, 0), v) == C::rgb(0, 0, 0);
        }
        allPassed &= check(still, "colour blindness, simulated: white and black stay white and black");
        {
            C::Role a = C::Legendary, b = C::Legendary;
            const double d = C::worstDifference(bedrock, Vision::Deuteranopia, &a, &b);
            std::snprintf(line, sizeof(line),
                          "Bedrock's own colours: Epic and Rare look alike with deuteranopia (%.1f apart, under 5)", d);
            allPassed &= check(d < 5.0 && a == C::Epic && b == C::Rare, line);
            const double normal = C::worstDifference(bedrock, Vision::Normal);
            std::snprintf(line, sizeof(line), "...and are told apart with normal sight (%.1f, 15 or more)", normal);
            allPassed &= check(normal >= 15.0, line);
            allPassed &= check(C::dimInk(bedrock) == C::rgb(160, 166, 176) && C::faintInk(bedrock) == C::rgb(108, 115, 127),
                               "the quieter inks, worked out from Bedrock's background and words, are Bedrock's own");
        }
        // ...a picture goes through it as single colours do, to the unit
        {
            const C::Rgb samples[4] = {C::rgb(238, 178, 70), C::rgb(171, 139, 214), C::rgb(96, 202, 132), C::rgb(15, 16, 19)};
            uint8_t pixels[16];
            int worst = 0;
            for (Vision v : {Vision::Protanopia, Vision::Deuteranopia, Vision::Tritanopia}) {
                for (int i = 0; i < 4; i++) {
                    pixels[i * 4 + 0] = (uint8_t)C::blueOf(samples[i]);
                    pixels[i * 4 + 1] = (uint8_t)C::greenOf(samples[i]);
                    pixels[i * 4 + 2] = (uint8_t)C::redOf(samples[i]);
                    pixels[i * 4 + 3] = 255;
                }
                C::seenWith(pixels, 4, v);
                for (int i = 0; i < 4; i++) {
                    const C::Rgb one = C::seenWith(samples[i], v);
                    worst = (std::max)({worst, std::abs(pixels[i * 4 + 2] - C::redOf(one)),
                                        std::abs(pixels[i * 4 + 1] - C::greenOf(one)),
                                        std::abs(pixels[i * 4 + 0] - C::blueOf(one))});
                    worst = (std::max)(worst, std::abs(pixels[i * 4 + 3] - 255));
                }
            }
            allPassed &= check(worst <= 1, "the preview's picture is seen as each of its colours is (" +
                                               std::to_string(worst) + " off at most)");
        }
        // Each set: every pair that has to be told apart well apart, and no
        // colour that means something reading as plain text - seen with its
        // own kind of colour blindness and with normal sight; and every
        // coloured word readable on a card (WCAG's 4.5), as that eye sees it
        const struct { C::Set set; Vision vision; const char* name; } sets[3] = {
            {C::Set::Protanopia, Vision::Protanopia, "protanopia"},
            {C::Set::Deuteranopia, Vision::Deuteranopia, "deuteranopia"},
            {C::Set::Tritanopia, Vision::Tritanopia, "tritanopia"},
        };
        const C::Rgb card = C::rgb(24, 26, 30);
        for (const auto& s : sets) {
            const C::Scheme& scheme = C::preset(s.set);
            C::Role a = C::Legendary, b = C::Legendary, plain = C::Legendary;
            const double own = C::worstDifference(scheme, s.vision, &a, &b);
            const double normal = C::worstDifference(scheme, Vision::Normal);
            std::snprintf(line, sizeof(line),
                          "the %s set: every pair apart with %s (%.1f, %s/%s closest) and with normal sight (%.1f)",
                          s.name, s.name, own, C::roleKey(a), C::roleKey(b), normal);
            allPassed &= check(own >= 14.0 && normal >= 14.0, line);
            const double flat = C::plainestDifference(scheme, s.vision, &plain);
            const double flatNormal = C::plainestDifference(scheme, Vision::Normal);
            std::snprintf(line, sizeof(line),
                          "the %s set: nothing that means something reads as plain text with %s (%.1f, %s nearest) "
                          "or with normal sight (%.1f)",
                          s.name, s.name, flat, C::roleKey(plain), flatNormal);
            allPassed &= check(flat >= 14.0 && flatNormal >= 14.0, line);
            double least = 99;
            for (int r = C::Legendary; r <= C::LookedFor; r++) {
                least = (std::min)({least, C::contrast(scheme[r], card),
                                    C::contrast(C::seenWith(scheme[r], s.vision), C::seenWith(card, s.vision))});
            }
            std::snprintf(line, sizeof(line),
                          "the %s set: every coloured word readable on a card, with %s too (contrast %.2f)", s.name,
                          s.name, least);
            allPassed &= check(least >= 4.5, line);
        }
        // ...and a red-green set holds for the other red-green kind too: who
        // has which is not always known
        {
            const double pd = C::worstDifference(C::preset(C::Set::Protanopia), Vision::Deuteranopia);
            const double dp = C::worstDifference(C::preset(C::Set::Deuteranopia), Vision::Protanopia);
            std::snprintf(line, sizeof(line),
                          "the red-green sets hold for each other's kind (%.1f and %.1f, 12 or more)", pd, dp);
            allPassed &= check(pd >= 12.0 && dp >= 12.0, line);
        }
        // A refinery's four workload steps, light to extreme: good, caution,
        // the orange halfway to bad, bad - each apart from the next to
        // normal sight in every set (the word beside them says the step to
        // any eye)
        {
            double least = 99;
            for (C::Set set : {C::Set::Bedrock, C::Set::Protanopia, C::Set::Deuteranopia, C::Set::Tritanopia}) {
                const C::Scheme& s = C::preset(set);
                const C::Rgb steps[4] = {s[C::Good], s[C::Caution], C::halfway(s[C::Caution], s[C::Bad]), s[C::Bad]};
                for (int k = 0; k + 1 < 4; k++) least = (std::min)(least, C::difference(steps[k], steps[k + 1]));
            }
            std::snprintf(line, sizeof(line),
                          "the refinery's workload steps are apart in every set (%.1f, 14 or more), heavy at %s",
                          least, C::hex(C::halfway(bedrock[C::Caution], bedrock[C::Bad])).c_str());
            allPassed &= check(least >= 14.0 && C::halfway(bedrock[C::Caution], bedrock[C::Bad]) == C::rgb(229, 140, 89),
                               line);
        }

        // Nothing a player picks makes a window unreadable: a white
        // background is darkened, words as dark as the window lightened
        {
            const C::Scheme light = C::withColour(bedrock, C::Background, C::rgb(255, 255, 255));
            const C::Scheme dark = C::withColour(bedrock, C::Text, C::rgb(30, 30, 30));
            const C::Scheme both = C::withColour(C::withColour(bedrock, C::Text, C::rgb(60, 60, 60)), C::Background,
                                                 C::rgb(200, 40, 40));
            std::snprintf(line, sizeof(line),
                          "a white background is kept dark (luminance %.3f) and the words on it readable (%.1f : 1)",
                          C::luminance(light[C::Background]), C::contrast(light[C::Text], light[C::Background]));
            allPassed &= check(C::luminance(light[C::Background]) <= C::BACKGROUND_MOST + 1e-9 &&
                                   C::contrast(light[C::Text], light[C::Background]) >= C::TEXT_CONTRAST_LEAST,
                               line);
            std::snprintf(line, sizeof(line), "words as dark as the window are lightened until they read (%.1f : 1)",
                          C::contrast(dark[C::Text], dark[C::Background]));
            allPassed &= check(C::contrast(dark[C::Text], dark[C::Background]) >= C::TEXT_CONTRAST_LEAST &&
                                   dark[C::Background] == bedrock[C::Background],
                               line);
            allPassed &= check(C::contrast(both[C::Text], both[C::Background]) >= C::TEXT_CONTRAST_LEAST &&
                                   C::redOf(both[C::Background]) > C::greenOf(both[C::Background]),
                               "a red background stays red, only darker, and the words still read");
            allPassed &= check(C::withColour(bedrock, C::Epic, bedrock[C::Epic]) == bedrock &&
                                   C::keepBackgroundDark(bedrock[C::Background]) == bedrock[C::Background] &&
                                   C::keepTextReadable(bedrock[C::Text], bedrock[C::Background]) == bedrock[C::Text],
                               "Bedrock's own colours pass as they are");
        }
        // The sliders: every colour of every set comes back from hue,
        // saturation and lightness as it went in
        {
            int off = 0;
            for (int s = 0; s < (int)C::Set::COUNT; s++) {
                const C::Scheme& scheme = C::preset((C::Set)s);
                for (int r = 0; r < C::ROLE_COUNT; r++) {
                    if (C::fromHsl(C::toHsl(scheme[r])) != scheme[r]) off++;
                }
            }
            allPassed &= check(off == 0, "every colour of every set comes back off the sliders as it went on (" +
                                             std::to_string(off) + " off)");
        }
        // colours.txt: there and back; a colour of the player's own kept
        // while another set is in use; and whatever is written into it by
        // hand, something usable comes out
        {
            C::Settings mine = C::defaults();
            mine.own = C::withColour(bedrock, C::Epic, C::rgb(210, 90, 180));
            mine.ownKept = true;
            mine.set = C::Set::Deuteranopia;
            const C::Settings back = C::read(C::write(mine));
            allPassed &= check(back.set == C::Set::Deuteranopia && back.ownKept && back.own == mine.own &&
                                   C::active(back) == C::preset(C::Set::Deuteranopia),
                               "colours.txt: the set in use and the player's own colours, there and back");
            const C::Settings odd = C::read("set=own\nown.epic=#d25ab4\nown.rare=blue\nnonsense\nown.background=#FFFFFF\n"
                                            "set=sepia\n");
            allPassed &= check(odd.set == C::Set::Own && odd.own[C::Epic] == C::rgb(210, 90, 180) &&
                                   odd.own[C::Rare] == bedrock[C::Rare] &&
                                   C::luminance(odd.own[C::Background]) <= C::BACKGROUND_MOST + 1e-9,
                               "colours.txt by hand: what reads is taken, a colour that does not is Bedrock's, "
                               "a white background is kept dark");
            allPassed &= check(C::read("set=own\n").set == C::Set::Bedrock && C::read("").set == C::Set::Bedrock,
                               "colours.txt saying own with no colours of its own, or empty: Bedrock's");
            C::Rgb parsed = 0;
            allPassed &= check(C::parseHex("#eeb246", parsed) && parsed == C::rgb(238, 178, 70) &&
                                   C::parseHex(" EEB246 ", parsed) && !C::parseHex("#EEB24", parsed) &&
                                   !C::parseHex("#GGGGGG", parsed) && C::hex(C::rgb(238, 178, 70)) == "#EEB246",
                               "a colour's figure: #EEB246 or eeb246, six hex digits and nothing else");
        }
    }
}

// The overlay in screen captures (Settings > Overlay): on unless switched off,
// and off it is kept out of them only while the scan runs. Left in, Bedrock
// blacks it out of its own picture (ScreenCapture's ownWindows).
// The keys card draws a key inside a sentence where the sentence has {0}: at the start, in the middle, nowhere
void checkKeyCardSentences(bool& allPassed) {
    using Pieces = std::pair<std::wstring, std::wstring>;
    using SCMiner::MinerGUI;
    allPassed &= check(MinerGUI::keyLinePieces(L"{0} move the quality sliders") == Pieces{L"", L"move the quality sliders"} &&
                           MinerGUI::keyLinePieces(L"press {0} to link it") == Pieces{L"press", L"to link it"} &&
                           MinerGUI::keyLinePieces(L"Type to search") == Pieces{L"Type to search", L""},
                       "the keys card puts a key's cap where the sentence has {0}, and none where it has not");
}

void checkOverlayInCaptures(bool& allPassed) {
    using SCMiner::MinerGUI;
    allPassed &= check(MinerGUI::OVERLAY_IN_CAPTURES_DEFAULT,
                       "the overlay shows in screen captures - OBS, Discord - unless Settings > Overlay says otherwise");
    allPassed &= check(!MinerGUI::keptOutOfCaptures(true, true, true) && MinerGUI::keptOutOfCaptures(true, true, false) &&
                           !MinerGUI::keptOutOfCaptures(true, false, false) &&
                           !MinerGUI::keptOutOfCaptures(false, true, false),
                       "with 'Show in screen captures' on the overlay stays in captures while the scan runs; off, it is "
                       "kept out of them while the scan runs, and only then");
}

// The line under the Blueprints heading: short of room, the hint about
// clicking goes, and what the library says - "No Game.log found" and what to
// do - stays whole
void checkBlueprintsSubtitle(bool& allPassed) {
    using SCMiner::MinerGUI;
    const auto sevenEach = [](const std::wstring& text) { return 7.0f * (float)text.size(); };
    const std::wstring note = L"No Game.log found - Tick manually, or set gamelog=<path> in region_config.txt";
    const std::wstring roomy = MinerGUI::craftSubtitle(1632, 175, note, 7.0f * 400, sevenEach);
    const std::wstring tight = MinerGUI::craftSubtitle(1632, 175, note, 7.0f * 120, sevenEach);
    const std::wstring plain = MinerGUI::craftSubtitle(1632, 0, L"", 7.0f * 20, sevenEach);
    const std::wstring click = L"Click one for slots and quality effects";
    allPassed &= check(roomy.find(click) != std::wstring::npos && roomy.find(note) != std::wstring::npos &&
                           tight.find(click) == std::wstring::npos && tight.find(note) != std::wstring::npos &&
                           tight.size() <= 120 && plain.find(click) != std::wstring::npos,
                       "the line under the Blueprints heading drops 'Click one for slots and quality effects' before "
                       "it cuts what the library says: 'No Game.log found' and what to do are read whole");
}

void checkTranslateLink(bool& allPassed) {
    // --- Settings > General, the LANGUAGE card: a faint line under the
    //     chips and the lines under them opens the translations folder on
    //     GitHub. The browser is left out: what would open is kept. ---
    using G = SCMiner::MinerGUI;
    std::vector<std::wstring> opened;
    const G::UrlOpener browser = G::urlOpener();
    G::urlOpener() = [&](HWND, const wchar_t* url) { opened.push_back(url); };
    bool placed = true, clicked = true;
    for (const float unit : {1.0f, 1.25f}) {
        for (const int lines : {0, 1, 2}) {
            // English, Deutsch and four more: two rows of chips
            std::vector<float> chips;
            for (const float w : {62.0f, 70.0f, 68.0f, 120.0f, 150.0f, 70.0f}) chips.push_back(w * unit);
            const float left = 20 * unit, top = 300 * unit, width = 420 * unit;
            const G::LanguageCard laid = G::languageCard(left, top, width, unit, chips, lines, 190 * unit);
            const Gdiplus::RectF& link = laid.translate;
            float lowest = 0;
            for (const Gdiplus::RectF& chip : laid.chips) lowest = (std::max)(lowest, chip.GetBottom());
            placed &= laid.chips.size() == chips.size() && laid.chips.back().Y > laid.chips.front().Y &&
                      link.Y >= lowest && link.Y + 3 * unit >= laid.linesTop + 20 * unit * (float)lines - 0.01f &&
                      link.GetBottom() <= top + laid.height && link.X >= left && link.GetRight() <= left + width &&
                      link.Height >= 22 * unit - 0.01f && link.Width >= 190 * unit;
            // a click: the first place under the pointer, as the window takes it
            const std::vector<G::SettingsHit> hits = laid.hits();
            const auto at = [&](float x, float y) -> const G::SettingsHit* {
                for (const G::SettingsHit& hit : hits) {
                    if (hit.rect.Contains(x, y)) return &hit;
                }
                return nullptr;
            };
            const G::SettingsHit* onLink = at(link.X + link.Width / 2, link.Y + link.Height / 2);
            const G::SettingsHit* onChip = at(laid.chips[1].X + 2 * unit, laid.chips[1].Y + 2 * unit);
            const size_t before = opened.size();
            const bool linkOpens = onLink && onLink->kind == 22 && G::openFromSettings(nullptr, *onLink);
            const bool chipStays = onChip && onChip->kind == 21 && onChip->value == 0 &&
                                   !G::openFromSettings(nullptr, *onChip);
            clicked &= linkOpens && chipStays && opened.size() == before + 1 &&
                       opened.back() == L"https://github.com/SC-Ravaxx/Bedrock/tree/main/translations";
        }
    }
    G::urlOpener() = browser;
    allPassed &= check(placed, "Settings > LANGUAGE: the line to translate Bedrock lies under the chips and the faint "
                               "lines, inside the card, at 100 and 125 %");
    allPassed &= check(clicked, "Settings > LANGUAGE: a click on the line to translate Bedrock opens the translations "
                                "folder on GitHub; a click on a chip opens nothing");
}

// The Notes window in the Cockpit look: where the left column's panels stand, and how far it scrolls
void checkNotesLook(bool& allPassed) {
    using SCMiner::MinerGUI;
    const auto at = MinerGUI::noteTreeLayout({1, 0, 2}, 1.0f);
    allPassed &= check(at.size() == 3 && at[0].height == 85.0f && at[1].height == 34.0f && at[2].height == 129.0f &&
                           at[1].top == 97.0f && at[2].top == 143.0f,
                       "Notes: a folder's panel is its head and 44 px a note, 34 px shut, 12 px apart");
    allPassed &= check(MinerGUI::noteScrolled(500.0f, 800.0f, 540.0f) == 260.0f &&
                           MinerGUI::noteScrolled(-44.0f, 800.0f, 540.0f) == 0.0f &&
                           MinerGUI::noteScrolled(44.0f, 300.0f, 540.0f) == 0.0f,
                       "Notes: the left column scrolls no further than its content");
    allPassed &= check(MinerGUI::noteRevealed(0.0f, 600.0f, 44.0f, 540.0f) == 104.0f &&
                           MinerGUI::noteRevealed(300.0f, 97.0f, 34.0f, 540.0f) == 97.0f &&
                           MinerGUI::noteRevealed(50.0f, 143.0f, 44.0f, 540.0f) == 50.0f,
                       "Notes: the picked note is scrolled into view, and no more than that");
    allPassed &= check(MinerGUI::noteBare(L"  \u00B7  unsaved") == L"unsaved" &&
                           MinerGUI::noteBare(L" - Nothing was imported") == L"Nothing was imported" &&
                           MinerGUI::noteBare(L"Nothing could be written - ") == L"Nothing could be written" &&
                           MinerGUI::noteBare(L"  \u00B7  ").empty(),
                       "Notes: a line's words stand without the separators that joined them");
    const auto hints = MinerGUI::noteParts(L"Type  \u00B7  Drag  \u00B7  Link it");
    allPassed &= check(hints == std::vector<std::wstring>{L"Type", L"Drag", L"Link it"} &&
                           MinerGUI::noteParts(L"No dot here") == std::vector<std::wstring>{L"No dot here"},
                       "Notes: the foot's hints are the parts between their dots");
    // a refused import: what happened, which note and why stand apart for the foot's strip
    const std::filesystem::path bad = std::filesystem::temp_directory_path() / "bedrock_selftest_notes_refused.txt";
    std::ofstream(bad, std::ios::binary) << "BEDROCK NOTES 1\nNOTE\tRoutes\tShared by a friend\t2\n"
                                            "Try the far side first.\nThe [[Quantanium]] there.\n";
    const auto gui = std::make_unique<MinerGUI>();
    gui->importForShot(bad.wstring());
    std::error_code ec;
    std::filesystem::remove(bad, ec);
    allPassed &= check(gui->noteSaidForCheck() == L"Nothing was imported|Shared by a friend|Line 2: [[Quantanium]] "
                                                  L"is not a known ore, location or recipe",
                       "Notes: a refused import says the result, the note and the reason apart");
}

void checkNotes(bool& allPassed) {
    // --- Notes out to a file and back in: the format has to survive a note
    //     that talks about the format ---
    {
        using SCMiner::NoteBook;
        std::vector<NoteBook::BundleNote> out;
        out.push_back({"Routes", "Monox run", "Iron at [[Monox]]\r\n\r\nNOTE\tfake\tline\t9\r\nlast"});
        out.push_back({"", "Loose", ""});
        const std::string text = NoteBook::writeBundle(out);

        std::vector<NoteBook::BundleNote> back;
        std::string error;
        allPassed &= check(NoteBook::readBundle(text, back, error) && back.size() == 2,
                           "a bundle reads back as many notes as went in (" + error + ")");
        allPassed &= check(back.size() == 2 && back[0].body == out[0].body,
                           "a note whose text itself says NOTE comes back whole");
        allPassed &= check(back.size() == 2 && back[0].folder == "Routes" &&
                               back[1].name == "Loose" && back[1].body.empty(),
                           "folder, name and an empty note all survive");

        allPassed &= check(!NoteBook::readBundle("just some text\r\nand more", back, error) &&
                               error.find("Bedrock") != std::string::npos,
                           "any other text file is refused, and says why");
        allPassed &= check(!NoteBook::readBundle(std::string(NoteBook::BUNDLE_MAGIC) +
                                                     "\r\nNOTE\tRoutes\tCut short\t4\r\none\r\ntwo\r\n",
                                                 back, error) &&
                               error.find("Cut short") != std::string::npos,
                           "a file that stops in the middle of a note is refused by name");
        allPassed &= check(!NoteBook::readBundle(std::string(NoteBook::BUNDLE_MAGIC) +
                                                     "\r\nNOTE\tRoutes\tNo count\r\none\r\n",
                                                 back, error),
                           "a heading without a line count is refused");
    }

    // --- What a row is made of, which is what the red blink asks. A find
    //     with two deposits in it has to answer for both of them ---
    {
        using SCMiner::MinerGUI;
        auto looksFor = [](const std::string& row, const std::string& picked) {
            return MinerGUI::anyPart(row, [&](const std::string& part) { return part == picked; });
        };
        allPassed &= check(looksFor("Hephaestanite + FPS Minable \xC3\x97" "6", "Hephaestanite"),
                           "the first half of a mix answers for the whole row");
        allPassed &= check(looksFor("Hephaestanite + FPS Minable \xC3\x97" "6", "FPS Minable"),
                           "...and so does the second, with its count taken off");
        allPassed &= check(!looksFor("Hephaestanite + FPS Minable \xC3\x97" "6", "Iron"),
                           "an ore that is not in the row does not answer for it");
        allPassed &= check(looksFor("Iron", "Iron") && !looksFor("Iron", "Ir"),
                           "a plain row still matches whole, and only whole");
        // on a planet the ground family is shown under both its names, but
        // the pick in the window holds the one the tables use
        allPassed &= check(looksFor("Harvestable/Salvage \xC3\x97" "8 + Iron \xC3\x97" "5", "Salvage"),
                           "a ground find picked as Salvage matches what a planet calls it");
    }

    // --- ...and the links inside, which is what an import stands or falls on ---
    {
        using SCMiner::MinerGUI;
        allPassed &= check(MinerGUI::brokenLink(L"Iron at [[Daymar]] for the [[Laranite]]").empty(),
                           "a note whose links all name something known passes");
        allPassed &= check(MinerGUI::brokenLink(L"plain text with no brackets at all").empty(),
                           "a note with no links passes");
        const std::wstring bad = MinerGUI::brokenLink(L"one\r\ntwo\r\nhaul [[Quantanium]] home");
        allPassed &= check(!bad.empty() && bad.find(L"Line 3") != std::wstring::npos,
                           "a misspelt ore is caught, with the line it is on");
        allPassed &= check(!MinerGUI::brokenLink(L"see [[Daymar\r\nnext line").empty(),
                           "a [[ that never closes is caught");
    }

    // --- Notes: what the app offers while a name is being typed, and what
    //     it makes of the link once that offer is taken ---
    {
        using SCMiner::MinerGUI;
        // the caret sits at the end of what has been typed
        auto offered = [](const std::wstring& typed) {
            std::string out;
            for (const auto& link : MinerGUI::suggestionsAt(typed, (int)typed.size())) {
                out += (char)('0' + link.kind);
            }
            return out;
        };
        auto first = [](const std::wstring& typed) {
            const auto list = MinerGUI::suggestionsAt(typed, (int)typed.size());
            return list.empty() ? std::string("-") : list.front().name;
        };
        allPassed &= check(first(L"mining Laranite") == "Laranite",
                           "a finished ore name is offered (got: " + first(L"mining Laranite") + ")");
        allPassed &= check(first(L"heading to daym") == "Daymar",
                           "a half-typed place is offered, like a phone would (got: " +
                               first(L"heading to daym") + ")");
        allPassed &= check(first(L"build the Palatino Arm") == "Palatino Arms",
                           "a two-word recipe is offered across the space (got: " +
                               first(L"build the Palatino Arm") + ")");
        allPassed &= check(offered(L"the better stop").empty() == false,
                           "STOP is only ever offered, never applied on its own");

        // A window may never demand more room than the screen has. At 175 %
        // zoom the full window's smallest allowed height is 640 x 1.75 =
        // 1120 px; a 1080p screen cannot show that, so Windows does not shrink
        // it and the bottom border sits under the taskbar, out of reach.
        allPassed &= check(MinerGUI::fitToWork(1120, 1032) == 1032,
                           "a window taller than the screen is cut down to it");
        allPassed &= check(MinerGUI::fitToWork(800, 1032) == 800,
                           "...one that fits is left as it is");
        allPassed &= check(MinerGUI::fitToWork(1120, 0) == 1120,
                           "...and an unknown screen changes nothing");

        // --- the updater's two pieces of arithmetic ---
        // 4.10 is newer than 4.9. Compared as text it is not, and an app
        // that gets this wrong either never updates or updates in circles.
        // The script an update hands over to calls Windows' own tools by
        // their full path, never whatever the PATH finds first
        {
            const std::string script = SCMiner::Updater::applyScript(
                "C:\\Bedrock", "C:\\Data\\update\\Bedrock_2.5.1.zip", "C:\\Data\\update\\staging", 4242);
            bool full = script.find("set \"SYS=%SystemRoot%\\System32\"") != std::string::npos &&
                        script.find("\"%SYS%\\tasklist.exe\" /fi \"PID eq 4242\" | \"%SYS%\\find.exe\" \"4242\"") !=
                            std::string::npos &&
                        script.find("\"%SYS%\\ping.exe\"") != std::string::npos &&
                        script.find("\"%SYS%\\WindowsPowerShell\\v1.0\\powershell.exe\"") != std::string::npos &&
                        script.find("\"%SYS%\\xcopy.exe\"") != std::string::npos;
            std::string bare;
            for (const char* tool : {"tasklist", "find", "ping", "powershell", "xcopy"}) {
                for (const std::string& before : {std::string("\r\n"), std::string("| ")}) {
                    if (script.find(before + tool + " ") != std::string::npos) bare += std::string(" ") + tool;
                }
            }
            allPassed &= check(full && bare.empty(),
                               "the update script calls tasklist, find, ping, powershell and xcopy by their "
                               "full path (bare:" + (bare.empty() ? std::string(" none") : bare) + ")");
        }
        {
            // The install's own number: 32 hex characters, made once and kept
            const std::filesystem::path file = std::filesystem::temp_directory_path() / "bedrock_selftest_install_id.txt";
            std::error_code ec;
            std::filesystem::remove(file, ec);
            const std::string first = SCMiner::Updater::installId(file.string());
            const std::string again = SCMiner::Updater::installId(file.string());
            {
                std::ofstream spoilt(file, std::ios::trunc);
                spoilt << "not a number\n";
            }
            const std::string anew = SCMiner::Updater::installId(file.string());
            std::filesystem::remove(file, ec);
            allPassed &= check(SCMiner::Updater::validInstallId(first) && again == first &&
                                   SCMiner::Updater::validInstallId(anew) && anew != first,
                               "the install's number is 32 hex characters, kept, and made anew where the file "
                               "holds none");
            allPassed &= check(!SCMiner::Updater::validInstallId("") &&
                                   !SCMiner::Updater::validInstallId("0123456789ABCDEF0123456789abcdef") &&
                                   !SCMiner::Updater::validInstallId("0123456789abcdef0123456789abcde"),
                               "...and nothing else passes for one");
        }
        allPassed &= check(SCMiner::Updater::isNewer("4.10.0", "4.9.0"),
                           "4.10.0 counts as newer than 4.9.0");
        allPassed &= check(!SCMiner::Updater::isNewer("4.9.0", "4.10.0"),
                           "...and not the other way round");
        allPassed &= check(!SCMiner::Updater::isNewer("4.8.0", "4.8.0"),
                           "the same version is not an update");
        allPassed &= check(SCMiner::Updater::isNewer("4.8.1", "4.8.0"),
                           "...a patch release is");
        // What comes up after an update: 3.0's tour for everyone coming from
        // before it, never on a first start, and not twice
        {
            using SCMiner::Application;
            using W = Application::WhatsNew;
            allPassed &= check(Application::whatsNewAfter("2.7.0", "3.0.0", false) == W::Tour &&
                                   Application::whatsNewAfter("2.4.1", "3.0.0", false) == W::Tour &&
                                   Application::whatsNewAfter("", "3.0.0", false) == W::Tour &&
                                   Application::whatsNewAfter("2.7.0", "3.0.1", false) == W::Tour,
                               "2.7.0 -> 3.0.0 puts up the tour (from 2.4.1, from before the marker, "
                               "straight to a hotfix too)");
            allPassed &= check(Application::whatsNewAfter("3.0.0", "3.0.0", false) == W::Nothing &&
                                   Application::whatsNewAfter("", "3.0.0", true) == W::Nothing &&
                                   Application::whatsNewAfter("3.0.0", "3.0.1", false) == W::Card &&
                                   Application::whatsNewAfter("3.1.0", "3.1.1", false) == W::Card,
                               "...3.0.0 -> 3.0.0 and a first start nothing, 3.0.0 -> 3.0.1 and 3.1.0 -> 3.1.1 "
                               "the card");
            allPassed &= check(Application::whatsNewAfter("3.0.5", "3.1.0", false) == W::Tour &&
                                   Application::whatsNewAfter("2.7.0", "3.1.0", false) == W::Tour &&
                                   Application::whatsNewAfter("3.0.5", "3.1.0.1", false) == W::Tour &&
                                   Application::whatsNewAfter("", "3.1.0", true) == W::Nothing &&
                                   Application::whatsNewAfter("3.1.0", "3.2.0", false) == W::Card &&
                                   Application::whatsNewAfter("3.0.5", "3.10.0", false) == W::Card,
                               "3.0.5 -> 3.1.0 puts up 3.1's tour (from 2.7.0, straight to a hotfix too), a first "
                               "start nothing, 3.2 and 3.10 the card");
            allPassed &= check(Application::whatsNewAfter("2.4.0", "2.7.0", false) == W::News &&
                                   Application::whatsNewAfter("2.6.6", "2.6.7", false) == W::Thanks &&
                                   Application::whatsNewAfter("2.6.7", "2.7.0", false) == W::Card,
                               "...and before 3.0 as before: news from before 2.5, 2.6.7's thanks, else the card");
        }
        // 3.1's tour: each page's picture is in the program and reads as one
        {
            using G = SCMiner::MinerGUI;
            int wanted = 0, carried = 0;
            for (int page = 0; page < G::TOUR_PAGES; page++) {
                if (!G::TOUR_PICTURES[page]) continue;
                wanted++;
                const unsigned char* bytes = nullptr;
                size_t size = 0;
                if (SCMiner::embeddedResource(G::TOUR_PICTURES[page], &bytes, &size) && bytes && size > 0 &&
                    !cv::imdecode(cv::Mat(1, (int)size, CV_8UC1, const_cast<unsigned char*>(bytes)),
                                  cv::IMREAD_UNCHANGED)
                         .empty()) {
                    carried++;
                }
            }
            allPassed &= check(wanted == 10 && carried == wanted,
                               "3.1's tour: each of its 10 pictures is in the program and reads as a picture");
        }
        // The Datarunner's introduction moving on by itself: each step read
        // for its time, 0.8 s to move to the next, the last one staying
        {
            using G = SCMiner::MinerGUI;
            const std::vector<int> reads = {6000, 5000, 7000};
            const G::IntroAt start = G::introAt(0, reads), moving = G::introAt(6400, reads),
                             second = G::introAt(6800, reads), last = G::introAt(12200, reads),
                             end = G::introAt(12600, reads);
            allPassed &= check(start.step == 0 && start.from == -1 && !start.done && start.nextMs == 6000 &&
                                   moving.step == 1 && moving.from == 0 && std::abs(moving.move - 0.5f) < 0.01f &&
                                   second.step == 1 && second.from == -1 && second.nextMs == 11800 &&
                                   last.step == 2 && last.from == 1 && std::abs(last.move - 0.5f) < 0.01f &&
                                   end.step == 2 && end.done && end.nextMs == 0,
                               "the Datarunner's introduction: step 1 read 6 s, halfway to step 2 at 6.4 s, "
                               "step 2 read from 6.8 s, the last reached at 12.6 s and kept (got step " +
                                   std::to_string(moving.step) + " at 6.4 s, " + std::to_string(last.step) +
                                   " at 12.2 s, done " + std::to_string(end.done) + ")");
            allPassed &= check(G::introReadMs(0) == 4500 && G::introReadMs(100) == 5000 && G::introReadMs(1000) == 8000,
                               "...a step read for 4.5 to 8 s by its words' length");
        }
        {
            SCMiner::Updater::Release r;
            const std::string hash(64, 'a');
            // One file for both platforms: the Windows build reads url= and
            // sha256=, the Linux build url_linux= and sha256_linux=, and each
            // passes over the other's lines
            const std::string good = "# Bedrock\nversion=4.9.0\n"
                                     "url=https://example.org/b.zip\nsha256=" + hash +
                                     "\nurl_linux=https://example.org/b.AppImage\nsha256_linux=" + hash +
                                     "\nnotes=something\n";
            allPassed &= check(SCMiner::Updater::parseManifest(good, r) &&
                                   r.version == "4.9.0" && r.notes == "something",
                               "a well-formed version file is read");
            const std::string plain = "version=4.9.0\nurl=http://example.org/b.zip\n"
                                      "url_linux=http://example.org/b.AppImage\n"
                                      "sha256=" + hash + "\nsha256_linux=" + hash;
            allPassed &= check(!SCMiner::Updater::parseManifest(plain, r),
                               "...one pointing at plain http is refused");
            allPassed &= check(
                !SCMiner::Updater::parseManifest("version=4.9.0\nurl=https://example.org/b.zip\n"
                                                 "url_linux=https://example.org/b.AppImage", r),
                "...and one with no checksum is refused");
        }

        // The group headings are filters of their own - "only armour" rather
        // than "only helmets", which is what the type list already offered
        int helmet = -1, shield = -1;
        for (int t = 0; t < SCMiner::CRAFT_TYPE_COUNT; t++) {
            if (std::string(SCMiner::CRAFT_TYPES[t]) == "Helmet (Armor)") helmet = t;
            if (std::string(SCMiner::CRAFT_TYPES[t]) == "Shield") shield = t;
        }
        allPassed &= check(helmet >= 0 && MinerGUI::typeInGroup(helmet, 1),
                           "a helmet falls under armour and clothing");
        allPassed &= check(shield >= 0 && MinerGUI::typeInGroup(shield, 0) &&
                               !MinerGUI::typeInGroup(shield, 1),
                           "...a shield under ship, and under nothing else");
        // A note as the edit control holds it: one line break is ONE
        // character, and the earlier link is still in the text
        {
            const std::wstring note = L"asdasd\r\r[[Iron]] Palatino Helmet Metropolis";
            const auto list = MinerGUI::suggestionsAt(note, (int)note.size());
            std::wstring after = note;
            if (!list.empty()) {
                after.replace(list[0].at, list[0].len,
                              L"[[" + std::wstring(list[0].name.begin(),
                                                   list[0].name.end()) + L"]]");
            }
            allPassed &= check(!list.empty() && list[0].name == "Palatino Helmet Metropolis",
                               "a name typed after an existing link is still recognised");
            allPassed &= check(after == L"asdasd\r\r[[Iron]] [[Palatino Helmet Metropolis]]",
                               "...and taking it up closes the brackets it opened");
        }
        // Nothing is CALLED Daystar; four recipes end in it.
        allPassed &= check(first(L"crafting Daystar").find("Daystar") != std::string::npos,
                           "a word from the middle or end of a name finds it (got: " +
                               first(L"crafting Daystar") + ")");
        // A system is a column beside the places, and is offered as well
        allPassed &= check(first(L"heading for Nyx") == "Nyx",
                           "a system is offered, not only a place (got: " +
                               first(L"heading for Nyx") + ")");
        allPassed &= check(!MinerGUI::suggestionsAt(L"heading for Nyx", 15).empty() &&
                               MinerGUI::suggestionsAt(L"heading for Nyx", 15).front().kind == 3,
                           "...and it is offered as a system");
        // Not cut at five: that would put 18 of the 23 out of reach
        allPassed &= check(offered(L"build a Palatino").size() >= 20,
                           "every Palatino recipe is reachable, not the first five (got: " +
                               std::to_string(offered(L"build a Palatino").size()) + ")");
        allPassed &= check(offered(L"a ").empty(), "one letter offers nothing");
        allPassed &= check(MinerGUI::suggestionsAt(L"[[Laranite]]", 12).empty(),
                           "nothing is offered inside a link that already exists");

        // and what a confirmed link reads as
        const auto links = MinerGUI::bracketLinksIn(L"[[Laranite]] at [[Daymar]], not stop");
        allPassed &= check(links.size() == 2, "two confirmed links are found");
        allPassed &= check(links.size() == 2 && links[0].kind == 0 && links[1].kind == 2,
                           "...as an ore and a place");
        allPassed &= check(MinerGUI::bracketLinksIn(L"Laranite at Daymar").empty(),
                           "a name nobody confirmed is not a link");
        allPassed &= check(MinerGUI::bracketLinksIn(L"[[Nothing Here]]").empty(),
                           "brackets around a name the game does not have are not a link");
    }

    // --- Notes: line breaks on the way from the edit control to the file ---
    {
        using SCMiner::MinerGUI;
        const std::wstring cr = L"\r";
        const std::wstring lf = L"\n";
        const std::wstring crlf = L"\r\n";
        allPassed &= check(MinerGUI::toFileText(L"one" + cr + L"two") == L"one" + crlf + L"two",
                           "a lone CR from the edit control becomes CR+LF in the file");
        allPassed &= check(MinerGUI::toFileText(L"one" + lf + L"two") == L"one" + crlf + L"two",
                           "a lone LF from a file written elsewhere becomes CR+LF too");
        allPassed &= check(MinerGUI::toFileText(L"one" + crlf + L"two") == L"one" + crlf + L"two",
                           "CR+LF stays CR+LF and is not doubled");
        allPassed &= check(MinerGUI::toFileText(L"a" + cr + cr + L"b") == L"a" + crlf + crlf + L"b",
                           "an empty line between two lines is kept");
        allPassed &= check(MinerGUI::toFileText(L"") == L"", "nothing in, nothing out");
    }
}

void checkRailOrder(bool& allPassed) {
    namespace O = SCMiner::RailOrder;
    using V = std::vector<std::string>;
    const V tools = {"scan", "refinery", "finder", "gear", "blueprints", "wallet", "notes"};
    // nothing saved: as they come; saved: in its order, a new one after them
    const bool plain = O::arranged(tools, {}) == tools;
    const V saved = {"wallet", "scan", "plugin:hauling", "gear", "plugin:wikelo", "gone"};
    const bool kept = O::arranged(tools, saved) == V{"wallet", "scan", "gear", "refinery", "finder", "blueprints", "notes"} &&
                      O::arranged({"plugin:blackbox", "plugin:wikelo", "plugin:hauling"}, saved) ==
                          V{"plugin:hauling", "plugin:wikelo", "plugin:blackbox"};
    // dragged: to the top, the bottom, past the end; something not there leaves it
    const bool moved = O::moved(tools, "wallet", 0)[0] == "wallet" && O::moved(tools, "scan", 99).back() == "scan" &&
                       O::moved(tools, "notes", 1) == V{"scan", "notes", "refinery", "finder", "gear", "blueprints", "wallet"} &&
                       O::moved(tools, "nothing", 0) == tools;
    // a group's new order into what was saved: the other group untouched
    const V group = O::moved(O::arranged(tools, saved), "notes", 0);
    const V merged = O::merged(saved, group);
    const bool mergedOk = O::arranged(tools, merged) == group &&
                          O::arranged({"plugin:blackbox", "plugin:wikelo", "plugin:hauling"}, merged) ==
                              V{"plugin:hauling", "plugin:wikelo", "plugin:blackbox"} &&
                          O::merged({}, {"plugin:a", "plugin:b"}) == V{"plugin:a", "plugin:b"};
    // an order saved before the Missions window has Missions under
    // Blueprints; one that has it keeps it where it was dragged
    const V before = O::parse("scan,refinery,finder,wallet,gear,blueprints,notes,plugin:blackbox,plugin:hauling");
    const V tools8 = {"scan", "refinery", "finder", "gear", "blueprints", "missions", "wallet", "notes"};
    const bool joined =
        O::arranged(tools8, O::added(before, "missions", "blueprints")) ==
            V{"scan", "refinery", "finder", "wallet", "gear", "blueprints", "missions", "notes"} &&
        O::added(V{"missions", "scan", "blueprints"}, "missions", "blueprints") == V{"missions", "scan", "blueprints"} &&
        O::added({}, "missions", "blueprints").empty();
    allPassed &= check(joined, "a rail order saved before the Missions window: Missions under Blueprints there too");
    // ...and one saved before the Shops page has Shops under Gear
    const V broughtUp = O::upToDate(before);
    const V tools9 = {"scan", "refinery", "finder", "gear", "shops", "blueprints", "missions", "wallet", "notes"};
    allPassed &= check(O::arranged(tools9, broughtUp) == V{"scan", "refinery", "finder", "wallet", "gear", "shops",
                                                           "blueprints", "missions", "notes"} &&
                           O::upToDate(broughtUp) == broughtUp,
                       "a rail order saved before the Shops page: Shops under Gear, Missions still under Blueprints");
    const bool line = O::text({"scan", "plugin:hauling"}) == "scan,plugin:hauling" &&
                      O::parse("scan, plugin:hauling,,wallet\r") == V{"scan", "plugin:hauling", "wallet"} &&
                      O::parse("").empty();
    allPassed &= check(plain && kept && moved && mergedOk && line,
                       "Rail: the tools and plugins in the order dragged into - kept in it, a new one after them, "
                       "one group moved leaves the other, railorder= written and read");
}

void checkGuiLeavesGdiplus(bool& allPassed) {
    // --- A window made and never opened, as the language list's checks make theirs, ends no GDI+: GDI+ counts its
    //     starts, and ~MinerGUI took back one it never made. With the run's own start (runSelfTest) taken back so, the
    //     faces kept since (GuiInternal.cpp) were gone, and the next check to set words in them ended the run with an
    //     access violation. Windows only: the Linux build's GDI+ is a shim with nothing to end. It runs first, before
    //     a face is kept, and starts GDI+ again where it finds it ended, so the checks after a failure keep theirs. ---
#ifdef _WIN32
    { const auto gui = std::make_unique<SCMiner::MinerGUI>(); }
    Gdiplus::Bitmap probe(2, 2, PixelFormat32bppPARGB);
    const Gdiplus::Status after = probe.GetLastStatus();
    if (after == Gdiplus::GdiplusNotInitialized) {
        Gdiplus::GdiplusStartupInput input;
        ULONG_PTR token = 0;
        Gdiplus::GdiplusStartup(&token, &input, nullptr);   // (never ended: it stands in for the run's own)
    }
    if (after != Gdiplus::Ok) std::cout << "  (GDI+ status after the window: " << (int)after << ")" << std::endl;
    allPassed &= check(after == Gdiplus::Ok, "Window: one made and never opened leaves GDI+ running for the checks "
                                             "after it");
#else
    (void)allPassed;
#endif
}

#ifdef _WIN32
namespace {

// The columns of a picture drawn light on black that have ink in them (a
// channel at 60 or more); none where the picture cannot be read
std::vector<bool> inkColumns(Gdiplus::Bitmap& picture) {
    const int w = (int)picture.GetWidth(), h = (int)picture.GetHeight();
    Gdiplus::BitmapData pixels;
    Gdiplus::Rect whole(0, 0, w, h);
    if (picture.LockBits(&whole, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &pixels) != Gdiplus::Ok) return {};
    std::vector<bool> ink((size_t)w, false);
    for (int y = 0; y < h; y++) {
        const auto* row = reinterpret_cast<const std::uint32_t*>(static_cast<const std::uint8_t*>(pixels.Scan0) +
                                                                 (size_t)y * pixels.Stride);
        for (int x = 0; x < w; x++) {
            const std::uint32_t p = row[x];
            if ((std::max)({(p >> 16) & 255u, (p >> 8) & 255u, p & 255u}) >= 60u) ink[(size_t)x] = true;
        }
    }
    picture.UnlockBits(&pixels);
    return ink;
}

}  // namespace
#endif

void checkTypedCaret(bool& allPassed) {
    // --- A typed field's caret (TypedLine.h): after a word it stands in the
    //     space behind it, all along the line. GDI+ draws a line narrower
    //     than the words before the caret measure on their own, and a caret
    //     measured so ran on ahead, further with every space. Windows only:
    //     the Linux build lays a line out at its letters' widths. ---
#ifdef _WIN32
    const GdiplusRun gdiplus;
    if (!gdiplus.started) {
        allPassed &= check(false, "Typed fields: GDI+ starts for the caret's check");
        return;
    }
    Gdiplus::FontFamily segoe(L"Segoe UI");
    const Gdiplus::FontFamily& family =
        segoe.GetLastStatus() == Gdiplus::Ok ? segoe : *Gdiplus::FontFamily::GenericSansSerif();
    const std::wstring line = L"On the blueprint page search bar the text cursor is not aligned";
    std::vector<size_t> ends;
    for (size_t i = 0; i < line.size(); i++) {
        if (line[i] != L' ' && (i + 1 == line.size() || line[i + 1] == L' ')) ends.push_back(i + 1);
    }
    std::string wrong;
    int looked = 0;
    // the fields' type at 100, 125 and 150 %, and 16.5 px: half a pixel past
    // a whole one, which fontPixels keeps the window's fonts off - a font
    // made at it is measured as it is drawn all the same
    const float sizes[] = {12.0f, 15.0f, 16.5f, 18.0f};
    for (const float px : sizes) {
        Gdiplus::Font font(&family, px, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        const int w = (int)(px * 40), h = (int)(px * 2);
        Gdiplus::Bitmap picture(w, h, PixelFormat32bppARGB);
        Gdiplus::Graphics g(&picture);
        g.Clear(Gdiplus::Color(255, 0, 0, 0));
        SCMiner::gui_detail::prepareGraphics(g);
        Gdiplus::StringFormat typed;
        typed.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap | Gdiplus::StringFormatFlagsMeasureTrailingSpaces);
        // from a place off the pixel grid, as a field's text is: less GDI+'s
        // room before the letters
        const Gdiplus::PointF origin(20.0f - SCMiner::lineLead(font), 2.0f);
        Gdiplus::SolidBrush white(Gdiplus::Color(255, 255, 255, 255));
        g.DrawString(line.c_str(), (INT)line.size(), &font, origin, &typed, &white);
        g.Flush();
        // the columns with ink, then the words: runs of them, joined over the
        // narrowest gaps until there are as many as words
        const std::vector<bool> ink = inkColumns(picture);
        std::vector<std::pair<int, int>> runs;
        for (int x = 0; x < (int)ink.size(); x++) {
            if (!ink[(size_t)x]) continue;
            if (!runs.empty() && runs.back().second == x) runs.back().second = x + 1;
            else runs.push_back({x, x + 1});
        }
        while (runs.size() > ends.size()) {
            size_t narrowest = 0;
            for (size_t k = 1; k + 1 < runs.size(); k++) {
                if (runs[k + 1].first - runs[k].second < runs[narrowest + 1].first - runs[narrowest].second) narrowest = k;
            }
            runs[narrowest].second = runs[narrowest + 1].second;
            runs.erase(runs.begin() + (std::ptrdiff_t)narrowest + 1);
        }
        char size[16];
        std::snprintf(size, sizeof(size), " %.1f px", px);
        if (runs.size() != ends.size()) {
            wrong += size + (": " + std::to_string(runs.size()) + " words of ink");
            continue;
        }
        for (size_t k = 0; k < ends.size(); k++) {
            const float caret = SCMiner::typedCaretX(g, line, ends[k], font, origin, &typed);
            // behind the word's last letter (its ink's soft edge may reach
            // past it), short of the next word
            const float least = (float)runs[k].second - 2.0f;
            const float most = k + 1 < ends.size() ? (float)runs[k + 1].first + 1.0f : (float)runs[k].second + 3.0f;
            looked++;
            if (caret < least || caret > most) {
                char seen[96];
                std::snprintf(seen, sizeof(seen), "%s word %d: %.1f for %.0f-%.0f", size, (int)k + 1, caret, least, most);
                wrong += seen;
            }
        }
        // ...and a space typed at the end moves it on
        const std::wstring spaced = line + L" ";
        if (SCMiner::typedCaretX(g, spaced, spaced.size(), font, origin, &typed) -
                SCMiner::typedCaretX(g, spaced, line.size(), font, origin, &typed) <
            px / 8.0f) {
            wrong += size + std::string(": a space at the end");
        }
    }
    allPassed &= check(wrong.empty() && looked == (int)std::size(sizes) * (int)ends.size(),
                       "Typed fields: the caret after each word stands in the space behind it, all along a line, "
                       "at 12, 15, 16.5 and 18 px, and a space typed at the end moves it on" +
                           (wrong.empty() ? std::string() : " -" + wrong));
#else
    (void)allPassed;
#endif
}

void checkHalfPixelType(bool& allPassed) {
    // --- A font's size never exactly half a pixel past a whole one on
    //     Windows (fontPixels, TypeSetting.h): there GDI+ set the letter
    //     after an M a pixel off in a label at 125 % - "M ESSAGE", "NAM E" (a
    //     player's feedback). Drawn at the label's size there, the gap after
    //     the M is the gap 12 px have. ---
#ifdef _WIN32
    using SCMiner::fontPixels;
    const bool sizes = fontPixels(12.5f) < 12.5f && fontPixels(12.5f) > 12.498f && fontPixels(12.0f) == 12.0f &&
                       fontPixels(13.75f) == 13.75f && fontPixels(16.25f) == 16.25f;
    const GdiplusRun gdiplus;
    if (!gdiplus.started) {
        allPassed &= check(false, "Labels: GDI+ starts for the half pixel's check");
        return;
    }
    Gdiplus::FontFamily segoe(L"Segoe UI");
    // the gap after the first stretch of ink: after the M of MESSAGE, after
    // NAM, in bold white on black as the window sets text
    const auto gapAfterM = [&](const wchar_t* word, float px) {
        Gdiplus::Font font(&segoe, px, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Bitmap picture(140, 30, PixelFormat32bppARGB);
        Gdiplus::Graphics g(&picture);
        g.Clear(Gdiplus::Color(255, 0, 0, 0));
        SCMiner::gui_detail::prepareGraphics(g);
        Gdiplus::SolidBrush white(Gdiplus::Color(255, 255, 255, 255));
        g.DrawString(word, -1, &font, Gdiplus::PointF(4.0f, 2.0f), &white);
        g.Flush();
        const std::vector<bool> ink = inkColumns(picture);
        size_t x = 0;
        while (x < ink.size() && !ink[x]) x++;
        while (x < ink.size() && ink[x]) x++;
        const size_t end = x;
        while (x < ink.size() && !ink[x]) x++;
        return x < ink.size() ? (int)(x - end) : -1;
    };
    std::string seen;
    bool even = true;
    for (const wchar_t* word : {L"MESSAGE", L"NAME"}) {
        const int label = gapAfterM(word, fontPixels(10.0f * 1.25f)), whole = gapAfterM(word, 12.0f);
        char line[96];
        std::snprintf(line, sizeof(line), " %ls: %d px after the M, %d at 12 px", word, label, whole);
        seen += line;
        even = even && label >= 0 && label <= whole;
    }
    allPassed &= check(sizes && even, "Labels: a font's size never half a pixel past a whole one, and the letter after an M "
                                      "of a label at 125 % where it belongs -" + seen);
#else
    (void)allPassed;
#endif
}

void checkOverlayHalfPixelType(bool& allPassed) {
    // --- A font of the overlay or of the marker label (MinerGUI::overlayFontPixels): their own sizes at the
    //     overlay's text size and the scale, as textF gives them, but on Windows never half a pixel past a whole
    //     one (fontPixels) - the overlay's 10-px labels were 12.5 px at 125 %, the label's name 22.5 px. ---
    using G = SCMiner::MinerGUI;
    const float sizes[] = {26.0f, SCMiner::MarkerLabel::FONT_PX, 13.0f, 12.0f, 11.0f, 10.0f, 7.5f};   // Overlay.cpp's
    const int scales[] = {80, 100, 110, 125, 150, 200};
    const float texts[] = {0.8f, 1.0f, 1.25f, 2.0f};   // the overlay's text size, 80-200 %
    std::string wrong;
    int halves = 0;
    for (float px : sizes) {
        for (int scale : scales) {
            for (float text : texts) {
                const float size = px * text * 96 * scale / 9600.0f, font = G::overlayFontPixels(px, text, 96, scale);
                const bool half = std::fabs(size - std::floor(size) - 0.5f) < 0.0005f;
                halves += half;
#ifdef _WIN32
                const bool right = half ? font < size && font > size - 0.002f : font == size;
#else
                const bool right = font == size;
#endif
                if (!right) {
                    char line[96];
                    std::snprintf(line, sizeof(line), " %g px at %d %%, text %g %%: %g", px, scale, text * 100, font);
                    wrong += line;
                }
            }
        }
    }
    allPassed &= check(wrong.empty() && halves > 0,
                       "Overlay: a font of the overlay or of the marker label at its own size, never half a pixel past "
                       "a whole one on Windows (its labels at 125 % were 12.5 px)" + wrong);

    // ...and the overlay drawn at its grip's zoom (a ScaleTransform): the font's size where it is drawn, x the zoom,
    // never half a pixel past a whole one either - a 10-px label at 100 % with the grip at 125 % was 12.5 px there.
    // A size that is not half a pixel off where it is drawn stays the same float; on Linux every size does.
    struct Pair {
        int scale;
        float zoom;
    };
    const Pair pairs[] = {{100, 1.25f}, {110, 1.5f}, {125, 0.6f}};
    std::string zoomWrong;
    bool eachHalf = true;
    for (const Pair& pair : pairs) {
        int seen = 0;
        for (float px : sizes) {
            for (float text : texts) {
                const float size = px * text * 96 * pair.scale / 9600.0f, drawn = size * pair.zoom;
                const float font = G::overlayFontPixels(px, text, 96, pair.scale, pair.zoom), there = font * pair.zoom;
                const bool half = std::fabs(drawn - std::floor(drawn) - 0.5f) < 0.0005f;
                seen += half;
#ifdef _WIN32
                const bool right = half ? std::fabs(there - std::floor(there) - 0.5f) >= 0.0005f && there < drawn &&
                                              there > drawn - 0.002f
                                        : font == size;
#else
                const bool right = font == size;
#endif
                if (!right) {
                    char line[112];
                    std::snprintf(line, sizeof(line), " %g px at %d %%, text %g %%, zoom %g %%: drawn %g", px,
                                  pair.scale, text * 100, pair.zoom * 100, there);
                    zoomWrong += line;
                }
            }
        }
        eachHalf = eachHalf && seen > 0;
    }
    allPassed &= check(zoomWrong.empty() && eachHalf,
                       "Overlay: a font of the overlay drawn at its grip's zoom - 125 % at 100 %, 150 % at 110 %, 60 % "
                       "at 125 % - never half a pixel past a whole one where it is drawn on Windows (a label at zoom "
                       "125 % was 12.5 px there)" + zoomWrong);
}

// formatNumber (GuiInternal.cpp): the digits grouped by three, then the sign - a negative whose digits were a
// multiple of three came out "-,126,000" (C2 found it)
void checkFormatNumber(bool& allPassed) {
    using SCMiner::formatNumber;
    allPassed &= check(formatNumber(0) == L"0" && formatNumber(999) == L"999" && formatNumber(1000) == L"1,000" &&
                           formatNumber(-1) == L"-1" && formatNumber(-999) == L"-999" &&
                           formatNumber(-126000) == L"-126,000" && formatNumber(-1000000) == L"-1,000,000" &&
                           formatNumber(LLONG_MIN + 1) == L"-9,223,372,036,854,775,807",
                       "a number's digits grouped by three, then its sign - 0, 999, 1,000, -1, -999, -126,000, "
                       "-1,000,000 and the smallest long long but one");
    // ...and the waits made of them: a contract's block, what is left of one
    using SCMiner::availableText;
    using SCMiner::blockedText;
    allPassed &= check(blockedText(45, 45) == L"Blocked 45 min" && blockedText(15, 30) == L"Blocked 15\u201330 min" &&
                           blockedText(0, 60) == L"Blocked 0\u201360 min" && blockedText(150, 150) == L"Blocked 150 min" &&
                           blockedText(120, 120) == L"Blocked 2 h" && blockedText(240, 240) == L"Blocked 4 h" &&
                           blockedText(1440, 1440) == L"Blocked 24 h" && blockedText(60, 2880) == L"Blocked 1\u201348 h" &&
                           blockedText(2880, 2880) == L"Blocked 2 days" && blockedText(10080, 10080) == L"Blocked 7 days" &&
                           blockedText(0, 2880) == L"Blocked 0\u20132 days" &&
                           blockedText(30, 2880) == L"Blocked 30\u20132,880 min",
                       "a block is said in the biggest unit both of its ends come out even in: hours from two of them on, "
                       "days from two, else minutes");
    constexpr long long HOUR = 3600, DAY = 24 * HOUR;
    allPassed &= check(availableText(-59) == L"Available shortly" && availableText(45) == L"Available shortly" &&
                           availableText(46) == L"Available in ~1 min" && availableText(119 * 60) == L"Available in ~119 min" &&
                           availableText(2 * HOUR) == L"Available in ~2 h" && availableText(2 * HOUR + 1) == L"Available in ~3 h" &&
                           availableText(43 * HOUR) == L"Available in ~43 h" && availableText(2 * DAY) == L"Available in ~2 days" &&
                           availableText(2 * DAY + 1) == L"Available in ~3 days" &&
                           availableText(7 * DAY - 60) == L"Available in ~7 days",
                       "what is left of a block is rounded up: to minutes, to hours from two of them on, to days from two");
}

void checkWhatsNewPanels(bool& allPassed) {
    // --- What's New (WhatsNew.cpp): a panel per release, its lines in the panel's room ---
    using G = SCMiner::MinerGUI;
    using L = G::ReleaseLine;
    const std::vector<L> list = {{L::Version, L"2", L"d"}, {L::Note, L"a", {}},  {L::Gap, {}, {}, 10.0f},
                                 {L::Version, L"1", L"d"}, {L::Item, L"b", {}},  {L::Gap, {}, {}, 6.0f},
                                 {L::Note, L"c", {}},      {L::Gap, {}, {}, 16.0f}};
    const std::vector<int> one(list.size(), 1);
    std::vector<int> two = one;
    two[1] = 2;
    const G::ReleaseLayout a = G::layoutReleases(list, one), b = G::layoutReleases(list, two);
    allPassed &= check(a.panels.size() == 2 && a.panels[0].height == 63.0f && a.panels[1].height == 87.0f &&
                           a.panels[1].top == a.panels[0].top + a.panels[0].height + 8.0f &&
                           a.tops[6] == a.tops[4] + 18.0f + 6.0f && a.height == a.panels[1].top + a.panels[1].height,
                       "What's New: a panel per release, 8 apart; a break counts between a release's lines, "
                       "not after its last");
    allPassed &= check(b.panels[0].height == a.panels[0].height + 16.0f && b.height == a.height + 16.0f,
                       "What's New: a line wrapped in two makes its panel one row taller");
    const std::vector<L> notes = G::releaseNotes();
    Gdiplus::Bitmap canvas(8, 8, PixelFormat32bppPARGB);
    Gdiplus::Graphics g(&canvas);
    int wide = 0;
    for (const float s : {1.0f, 1.1f, 1.25f}) {
        for (const L& line : notes) {
            if (line.kind != L::Note && line.kind != L::Item) continue;
            const auto style = line.kind == L::Note ? SCMiner::cockpit::Style::Body : SCMiner::cockpit::Style::Strong;
            if (SCMiner::cockpit::textWidth(g, s, line.text, style) > G::RELEASE_ROOM * s) wide++;
        }
    }
    allPassed &= check(!notes.empty() && notes.front().kind == L::Version && wide == 0,
                       "What's New: the list starts with a release, and each English line fits its panel at 100, "
                       "110 and 125 %");
    const auto facts = G::splitAtDot(L"Version 9  \u00B7  Changes"), whole = G::splitAtDot(L"Version 9");
    allPassed &= check(facts.first == L"Version 9" && facts.second == L"Changes" && whole.first == L"Version 9" &&
                           whole.second.empty(),
                       "What's New: the version line in its two facts, one without the dot whole");
}

void checkTourLinks(bool& allPassed) {
    // --- The tour's links out of Bedrock (MinerGUI::tourLinkUrl): page 1's
    //     "Join the Bedrock Discord" opens the address Join on the Community
    //     page opens, Bedrock's own that passes it on to the invitation; no
    //     other click of the tour leaves Bedrock. ---
    using SCMiner::MinerGUI;
    const std::wstring discord = MinerGUI::discordUrl() ? MinerGUI::discordUrl() : L"";
    bool othersStay = true;
    for (int kind = 0; kind <= 6; kind++) othersStay = othersStay && MinerGUI::tourLinkUrl(kind) == nullptr;
    allPassed &= check(MinerGUI::tourLinkUrl(7) != nullptr && discord == MinerGUI::tourLinkUrl(7) &&
                           discord == L"https://the-forsaken.org/bedrock/discord" && othersStay &&
                           MinerGUI::tourLinkUrl(8) == nullptr,
                       "Tour: page 1's Discord link opens the address Community's Join opens "
                       "(the-forsaken.org/bedrock/discord); no other click of the tour leaves Bedrock");
}

void checkExplainedTour(bool& allPassed) {
    // --- Bedrock explained (NewsWindow.cpp): five pages, each with a picture the program carries and that reads as
    //     one - the last the 2.5 news page's contract in the mobiGlas ---
    using G = SCMiner::MinerGUI;
    int carried = 0;
    for (int page = 0; page < G::EXPLAINED_PAGES; page++) {
        const unsigned char* bytes = nullptr;
        size_t size = 0;
        if (G::EXPLAINED_PICTURES[page] && SCMiner::embeddedResource(G::EXPLAINED_PICTURES[page], &bytes, &size) &&
            bytes && size > 0 &&
            !cv::imdecode(cv::Mat(1, (int)size, CV_8UC1, const_cast<unsigned char*>(bytes)), cv::IMREAD_UNCHANGED)
                 .empty()) {
            carried++;
        }
    }
    allPassed &= check(G::EXPLAINED_PAGES == 5 && carried == G::EXPLAINED_PAGES &&
                           std::string(G::EXPLAINED_PICTURES[G::EXPLAINED_PAGES - 1]) == "NEWS_2_5",
                       "Bedrock explained: each of its 5 pictures is in the program and reads as a picture");
}

void checkExplainedAtStart(bool& allPassed) {
    // --- Bedrock explained at a start (his word 22 Dec 2026: everyone sees it once with the next version): once per
    //     install, new or updated, whatever version came before; after What's New, before the UEX offer, one at a
    //     time; Settings > General's card for it any time ---
    using SCMiner::Application;
    using G = SCMiner::MinerGUI;
    using W = Application::WhatsNew;
    using C = G::StartCard;
    const Application::StartShows fresh = Application::startShows("", "3.1.2", true, false);
    const Application::StartShows update = Application::startShows("3.1.1", "3.1.2", false, false);
    const Application::StartShows same = Application::startShows("3.1.1", "3.1.1", false, false);
    allPassed &= check(fresh.whatsNew == W::Nothing && fresh.explained && update.whatsNew == W::Card &&
                           update.explained && same.whatsNew == W::Nothing && same.explained,
                       "Bedrock explained at a start: a new install, an update from 3.1.1 (seen_version.txt 3.1.1; "
                       "What's New too) and a start of the same version offer it while it was never open");
    const Application::StartShows again = Application::startShows("3.1.1", "3.1.2", false, true);
    allPassed &= check(!again.explained && again.whatsNew == W::Card &&
                           !Application::startShows("3.1.2", "3.1.2", false, true).explained,
                       "...open once (explained_shown=1), it is not offered again; the next version's What's New "
                       "still is");
    allPassed &= check(G::nextStartCard(true, true, true) == C::None &&
                           G::nextStartCard(false, true, true) == C::Explained &&
                           G::nextStartCard(true, false, true) == C::None &&
                           G::nextStartCard(false, false, true) == C::UexOffer &&
                           G::nextStartCard(false, false, false) == C::None,
                       "...one at a time: nothing over What's New or the news window, Bedrock explained once they "
                       "are closed, the first start's UEX offer after it");
    bool inside = true;
    for (const float unit : {1.0f, 1.25f}) {
        const Gdiplus::RectF card(500 * unit, 300 * unit, 440 * unit, 98 * unit);
        const G::HelpCard laid = G::helpCard(card, unit, 62 * unit);
        inside &= laid.row.X >= card.X && laid.row.GetRight() <= card.GetRight() &&
                  laid.row.GetBottom() <= card.GetBottom() && laid.open.GetRight() <= laid.row.GetRight() &&
                  laid.open.X > laid.row.X + 300 * unit && laid.open.Y >= laid.row.Y &&
                  laid.open.GetBottom() <= laid.row.GetBottom();
    }
    allPassed &= check(inside, "Settings > General's HELP card: Open for Bedrock explained inside it, at its row's "
                               "right, at 100 and 125 %");
}

void checkExplainedLanguageFile(bool& allPassed) {
    // --- Bedrock explained's page on the language file (his word 22 Dec 2026: offer Bedrock's file right in the
    //     tour): its offer and its two boxes change what Settings > Star Citizen's boxes change - the same two
    //     settings, told the app the same way - and nothing else, from each of the four states; no click there
    //     leaves Bedrock ---
    using G = SCMiner::MinerGUI;
    using Box = G::GameTextBox;
    struct Heard {
        bool contracts, names;
        std::string told;   // what the app was told, in order: "c1" the contracts box on, "n0" the names box off
        bool operator==(const Heard&) const = default;
    };
    const auto settings = [](bool contracts, bool names, const std::vector<Box>& boxes) {
        Heard h{contracts, names, {}};
        const G::GameTextsCallback toldContracts = [&h](bool on) { h.told += on ? "c1" : "c0"; };
        const G::GameTextsCallback toldNames = [&h](bool on) { h.told += on ? "n1" : "n0"; };
        for (const Box box : boxes) G::gameTextBoxClicked(box, h.contracts, h.names, toldContracts, toldNames);
        return h;
    };
    const auto tour = [](bool contracts, bool names, int kind) {
        Heard h{contracts, names, {}};
        const G::GameTextsCallback toldContracts = [&h](bool on) { h.told += on ? "c1" : "c0"; };
        const G::GameTextsCallback toldNames = [&h](bool on) { h.told += on ? "n1" : "n0"; };
        G::tourLanguageFileClicked(kind, h.contracts, h.names, toldContracts, toldNames);
        return h;
    };
    bool boxes = true, offer = true;
    for (int state = 0; state < 4; state++) {
        const bool c = (state & 1) != 0, n = (state & 2) != 0;
        boxes &= tour(c, n, G::TOUR_CONTRACTS_BOX) == settings(c, n, {Box::Contracts}) &&
                 tour(c, n, G::TOUR_NAMES_BOX) == settings(c, n, {Box::Names});
        // the offer: each box not ticked yet, ticked as Settings' box ticks it
        std::vector<Box> unticked;
        if (!c) unticked.push_back(Box::Contracts);
        if (!n) unticked.push_back(Box::Names);
        const Heard offered = tour(c, n, G::TOUR_LANGUAGE_OFFER);
        offer &= offered == settings(c, n, unticked) && offered.contracts && offered.names;
    }
    allPassed &= check(boxes && settings(false, false, {Box::Contracts}) == Heard{true, false, "c1"} &&
                           settings(true, true, {Box::Names}) == Heard{true, false, "n0"},
                       "Bedrock explained, the language file: its two boxes turn over and tell the app as Settings > "
                       "Star Citizen's do, from each of the four states");
    bool stay = true;
    for (int kind = G::TOUR_LANGUAGE_OFFER; kind <= G::TOUR_NAMES_BOX; kind++) stay &= G::tourLinkUrl(kind) == nullptr;
    allPassed &= check(offer && tour(false, false, G::TOUR_LANGUAGE_OFFER) == Heard{true, true, "c1n1"} &&
                           tour(true, true, G::TOUR_LANGUAGE_OFFER).told.empty() &&
                           tour(false, false, 7).told.empty() && stay,
                       "...its offer of Bedrock's file ticks each box not ticked yet as Settings' box does, and "
                       "nothing more; no click there leaves Bedrock");
}

void checkStateColumn(bool& allPassed) {
    // --- The channels' states of Game Telemetry (tour page 1, Settings >
    //     Star Citizen): the values begin after the widest name drawn
    //     (valueColumn, TypeSetting.h). At a fixed place TECH-PREVIEW ran
    //     into "Not in this game version" (the owner's picture). Drawn as the
    //     two windows draw them, at 100, 125 and 150 %, the name's ink ends
    //     well before the value's begins; LIVE and PTU keep their place. ---
#ifdef _WIN32
    using SCMiner::fontPixels;
    const GdiplusRun gdiplus;
    if (!gdiplus.started) {
        allPassed &= check(false, "Channel states: GDI+ starts for the column's check");
        return;
    }
    Gdiplus::FontFamily segoe(L"Segoe UI");
    const Gdiplus::FontFamily& family =
        segoe.GetLastStatus() == Gdiplus::Ok ? segoe : *Gdiplus::FontFamily::GenericSansSerif();
    // the first or the last column with ink of a word drawn alone at x
    const auto inkAt = [&](const std::wstring& word, const Gdiplus::Font& font, float x, bool last) {
        Gdiplus::Bitmap picture(400, 40, PixelFormat32bppARGB);
        Gdiplus::Graphics g(&picture);
        g.Clear(Gdiplus::Color(255, 0, 0, 0));
        SCMiner::gui_detail::prepareGraphics(g);
        Gdiplus::SolidBrush white(Gdiplus::Color(255, 255, 255, 255));
        g.DrawString(word.c_str(), -1, &font, Gdiplus::PointF(x, 4.0f), &white);
        g.Flush();
        const std::vector<bool> ink = inkColumns(picture);
        int found = -1;
        for (int c = 0; c < (int)ink.size(); c++) {
            if (ink[(size_t)c] && (found < 0 || last)) found = c;
        }
        return found;
    };
    std::string wrong;
    const std::vector<std::wstring> three = {L"LIVE", L"PTU", L"TECH-PREVIEW"}, two = {L"LIVE", L"PTU"};
    for (const float s : {1.0f, 1.25f, 1.5f}) {
        Gdiplus::Bitmap sheet(8, 8, PixelFormat32bppARGB);
        Gdiplus::Graphics g(&sheet);
        SCMiner::gui_detail::prepareGraphics(g);
        // the tour's names in regular type, the Settings' in bold; the values
        // at 12 px; the least place and the gap as each window has them
        for (const bool bold : {false, true}) {
            Gdiplus::Font name(&family, fontPixels(10.0f * s), bold ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular,
                               Gdiplus::UnitPixel);
            Gdiplus::Font value(&family, fontPixels(12.0f * s), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            const float least = (bold ? 54.0f : 48.0f) * s;
            const float at = SCMiner::gui_detail::valueColumn(g, three, name, least, 12.0f * s);
            const int nameEnd = inkAt(L"TECH-PREVIEW", name, 4.0f, true);
            const int valueStart = inkAt(L"Not in this game version", value, 4.0f + at, false);
            const bool kept = SCMiner::gui_detail::valueColumn(g, two, name, least, 12.0f * s) == least;
            if (nameEnd < 0 || valueStart < 0 || valueStart - nameEnd < (int)(6.0f * s) || !kept) {
                char seen[128];
                std::snprintf(seen, sizeof(seen), " %s at %.0f %%: name's ink to %d, value's from %d%s",
                              bold ? "Settings" : "tour", s * 100.0f, nameEnd, valueStart,
                              kept ? "" : ", LIVE and PTU moved");
                wrong += seen;
            }
        }
    }
    allPassed &= check(wrong.empty(), "Channel states: TECH-PREVIEW's name ends before its state begins, in the tour "
                                      "and in Settings, at 100, 125 and 150 %; LIVE and PTU keep their place" +
                                          wrong);
#else
    (void)allPassed;
#endif
}

void checkToolWindowKeys(bool& allPassed) {
    // On Linux an "o" typed into the Blueprints search switched to the overlay and a "q" closed Bedrock: the shim's
    // GetParent gave every window's owner (a player, 19 Dec 2026). The windows are made as Bedrock makes them - the
    // tool window overlapped, owned by the main window - and never shown. With the letter keys gone (22 Dec 2026)
    // the rule keeps a tool window's Delete, Esc and arrows its own.
    using SCMiner::MinerGUI;
    const wchar_t* const cls = L"BedrockSelfTestKeys";
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = cls;
    RegisterClassExW(&wc);
    HWND bedrock = CreateWindowExW(0, cls, L"", WS_OVERLAPPED | WS_CAPTION, -32000, -32000, 200, 100, nullptr,
                                   nullptr, wc.hInstance, nullptr);
    HWND control = CreateWindowExW(0, cls, L"", WS_CHILD, 0, 0, 20, 10, bedrock, nullptr, wc.hInstance, nullptr);
    HWND tool = CreateWindowExW(0, cls, L"", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, -32000, -32000, 200, 100,
                                bedrock, nullptr, wc.hInstance, nullptr);
    const bool mainTakes = bedrock && control && MinerGUI::shortcutsTake(bedrock, bedrock) &&
                           MinerGUI::shortcutsTake(control, bedrock);
    const bool toolKeeps = tool && !MinerGUI::shortcutsTake(tool, bedrock);
    if (tool) DestroyWindow(tool);
    if (bedrock) DestroyWindow(bedrock);
    UnregisterClassW(cls, wc.hInstance);
    allPassed &= check(mainTakes && toolKeeps, "the main window's keys take a key from the main window and its "
                                               "controls, never from a tool window: Delete or Esc typed into the "
                                               "Blueprints search is the search's");
}

void checkMainWindowKeys(bool& allPassed) {
    // The letter keys went on 22 Dec 2026, unused, all but O (back a day later): another letter pressed on the main
    // window, with Ctrl or without, opens no window and leaves live mode and the window as they were -
    // processMessages acts on mainKeyOf's answer alone
    using SCMiner::MinerGUI;
    using Key = MinerGUI::MainKey;
    std::string acting;
    for (const char letter : std::string("LSBGNFRQ")) {
        for (const bool ctrl : {false, true}) {
            if (MinerGUI::mainKeyOf((WPARAM)letter, ctrl) != Key::None) acting += std::string(" ") + letter;
        }
    }
    allPassed &= check(acting.empty(), "L, S, B, G, N, F, R and Q pressed on the main window do nothing, with "
                                       "Ctrl or without" + acting);
    // ...and the keys that stay: O the overlay (Ctrl+O nothing), F1 the keys card, Esc a card shut, Ctrl 0 the size
    // (0 alone nothing), Delete Bedrock's windows in front of the game (Windows: only there does the overlay let
    // clicks through)
    bool stay = MinerGUI::mainKeyOf('O', false) == Key::Overlay && MinerGUI::mainKeyOf('O', true) == Key::None &&
                MinerGUI::mainKeyOf(VK_F1, false) == Key::KeysCard &&
                MinerGUI::mainKeyOf(VK_ESCAPE, false) == Key::Escape &&
                MinerGUI::mainKeyOf('0', true) == Key::DefaultSize && MinerGUI::mainKeyOf('0', false) == Key::None &&
                MinerGUI::mainKeyOf(VK_OEM_PLUS, true) == Key::Larger &&
                MinerGUI::mainKeyOf(VK_OEM_MINUS, true) == Key::Smaller;
#ifdef _WIN32
    stay = stay && MinerGUI::mainKeyOf(VK_DELETE, false) == Key::WindowsInFront;
#endif
    allPassed &= check(stay, "O switches to the overlay and back, F1 opens the keys card, Esc shuts a card, Ctrl 0, "
                             "Ctrl + and Ctrl - set the size, and on Windows Delete brings Bedrock's windows in front "
                             "of the game");
}

void checkSystemWideKeys(bool& allPassed) {
    // --- The system-wide keys through the desktop's portal on Linux, for a
    //     game on the Wayland desktop itself (PortalHotkeys.h): what the
    //     desktop is handed, and the desktop entry it knows Bedrock by. ---
#ifndef _WIN32
    using SCMiner::PortalHotkeys;
    const PortalHotkeys::Key snapshot{2, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'S'};
    const PortalHotkeys::Key keep{1, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'K'};
    allPassed &= check(PortalHotkeys::trigger(snapshot.modifiers, snapshot.vk) == "CTRL+ALT+s" &&
                           PortalHotkeys::trigger(MOD_SHIFT | MOD_WIN, VK_F1 + 4) == "SHIFT+LOGO+F5" &&
                           PortalHotkeys::trigger(MOD_CONTROL, VK_SNAPSHOT) == "CTRL+Print" &&
                           PortalHotkeys::trigger(MOD_CONTROL, 0xBA).empty() &&
                           PortalHotkeys::shortcutId(snapshot) == "snapshot" &&
                           PortalHotkeys::shortcutId(keep) == "keep-recording" &&
                           PortalHotkeys::shortcutId({7, MOD_CONTROL, 'X'}) == "key-ctrl-x" &&
                           PortalHotkeys::shortcutId({8, MOD_CONTROL, 0xBA}) == "key-8" &&
                           PortalHotkeys::description(snapshot) == "Bug report snapshot",
                       "a system-wide key goes to the desktop's portal as the shortcuts spec writes it, under an "
                       "id and words of its own; a key it has no name for goes by its number");
    const std::string entry = PortalHotkeys::desktopEntry("/home/miner/Games/Bedrock-3.1.0-x86_64.AppImage");
    allPassed &= check(PortalHotkeys::ownEntry(entry) && entry.find("\n[Desktop Entry]\n") != std::string::npos &&
                           entry.find("\nName=Bedrock\n") != std::string::npos &&
                           entry.find("\nExec=/home/miner/Games/Bedrock-3.1.0-x86_64.AppImage\n") !=
                               std::string::npos &&
                           entry.find("\nNoDisplay=true\n") != std::string::npos,
                       "the desktop entry the portal knows Bedrock by starts the AppImage and stays out of the menus");
    allPassed &= check(PortalHotkeys::execArgument("/home/a b/Bedrock") == "\"/home/a b/Bedrock\"" &&
                           PortalHotkeys::execArgument("/opt/100%/bedrock") == "/opt/100%%/bedrock" &&
                           PortalHotkeys::execArgument("/x/$y\"z\\w") == "\"/x/\\\\$y\\\\\"z\\\\\\\\w\"" &&
                           PortalHotkeys::desktopEntry("/a\nb").empty(),
                       "a path with a space, a quote, a backslash or a per cent sign stays one argument of the "
                       "entry's Exec line; one with a line break gets no entry");
    allPassed &= check(!PortalHotkeys::ownEntry("[Desktop Entry]\nName=Bedrock\nExec=/usr/bin/bedrock\n"),
                       "an entry of the player's own under Bedrock's ID is never written over");
    allPassed &= check(PortalHotkeys::desktopEntryFile("/home/m/.data", "/home/m") ==
                               "/home/m/.data/applications/io.github.sc_ravaxx.Bedrock.desktop" &&
                           PortalHotkeys::desktopEntryFile("relative", "/home/m") ==
                               "/home/m/.local/share/applications/io.github.sc_ravaxx.Bedrock.desktop" &&
                           PortalHotkeys::desktopEntryFile(nullptr, nullptr).empty(),
                       "the entry goes where the desktop looks for applications: XDG_DATA_HOME, else "
                       "~/.local/share");
#else
    (void)allPassed;
#endif
}

namespace {

namespace OverlayScreens = SCMiner::OverlayScreens;
namespace OverlayStrip = SCMiner::OverlayStrip;

// ---- The overlay dragged across the border of two screens of different scale ----
// Windows' side as documented and seen; the overlay's through OverlayScreens, sized as fitOverlay sizes it - and with
// the strip of Bedrock's windows where it has one, on the side OverlayStrip's rule gives when it opens and is let go
struct DeskScreen {
    RECT rect;
    int dpi;
};

// What the desk models share: the screens and which of them Windows takes for a point or a rectangle, the overlay's
// scale and the height its paint wants, and the messages a move leaves - the paint that measures and posts the fit,
// the fit, the shrink's timer
class DeskModel {
public:
    const DeskScreen& largerPart(const RECT& r) const {   // MonitorFromRect, the DPI's screen: the first of equals
        const DeskScreen* best = nullptr;
        long long most = 0;
        for (const DeskScreen& s : screens_) {
            const long long w = (std::min)(r.right, s.rect.right) - (std::max)(r.left, s.rect.left);
            const long long h = (std::min)(r.bottom, s.rect.bottom) - (std::max)(r.top, s.rect.top);
            if (w > 0 && h > 0 && w * h > most) {
                most = w * h;
                best = &s;
            }
        }
        return best ? *best : screenAt({(r.left + r.right) / 2, (r.top + r.bottom) / 2});
    }
    int dpi() const { return dpi_; }
    bool runaway() const { return runaway_; }

protected:
    static constexpr int WIDTH = 400;           // MinerGUI::OVERLAY_WIDTH
    static constexpr int BASE = 212;            // overlayHeight() with a ship to name
    static constexpr long long SHRINK_MS = 2500;   // FIT_SHRINK_MS: shorter once it wanted less this long
    static constexpr int STEP_PX = 9, MOVE_MS = 16;   // a drag: a mouse move a frame
    static constexpr int NESTED_MOST = 16;      // deeper: the change that never ends

    DeskModel(std::vector<DeskScreen> screens, int uiScale, float zoom)
        : screens_(std::move(screens)), uiScale_(uiScale), zoom_(zoom) {}
    virtual ~DeskModel() = default;

    static OverlayStrip::Box boxOf(const RECT& r) { return {(int)r.left, (int)r.top, (int)r.right, (int)r.bottom}; }
    // a drag: its mouse moves, a frame each, and where the cursor is at the i-th
    static int stepsOf(POINT from, POINT to) {
        return (std::max)(1, (int)(std::max)(std::abs(to.x - from.x), std::abs(to.y - from.y)) / STEP_PX);
    }
    static POINT between(POINT from, POINT to, int i, int steps) {
        return {from.x + (to.x - from.x) * i / steps, from.y + (to.y - from.y) * i / steps};
    }
    // the window taken at `from`, and held under the cursor at a size (WM_GETDPISCALEDSIZE's remarks)
    void takeAt(POINT from, const RECT& window) {
        grabX_ = (double)(from.x - window.left) / (window.right - window.left);
        grabY_ = (double)(from.y - window.top) / (window.bottom - window.top);
    }
    RECT heldAt(POINT cursor, int w, int h) const {
        const LONG x = cursor.x - (LONG)std::lround(w * grabX_), y = cursor.y - (LONG)std::lround(h * grabY_);
        return {x, y, x + w, y + h};
    }

    const DeskScreen& screenAt(POINT p) const {   // MonitorFromPoint: under it, else the nearest
        const DeskScreen* best = &screens_[0];
        long long nearest = -1;
        for (const DeskScreen& s : screens_) {
            const long long dx = p.x < s.rect.left ? s.rect.left - p.x
                                                   : (p.x >= s.rect.right ? p.x - s.rect.right + 1 : 0);
            const long long dy = p.y < s.rect.top ? s.rect.top - p.y
                                                  : (p.y >= s.rect.bottom ? p.y - s.rect.bottom + 1 : 0);
            if (nearest < 0 || dx * dx + dy * dy < nearest) {
                nearest = dx * dx + dy * dy;
                best = &s;
            }
        }
        return *best;
    }
    // overlayOnMonitor: whole on the screen of its grip, the middle of its top edge
    POINT onMonitor(POINT at, int w, int h) const {
        return OverlayScreens::wholeOn(at, w, h, screenAt({at.x + w / 2, at.y + scale(12)}).rect);
    }
    int scale(int value) const { return MulDiv(value, dpi_ * uiScale_, 9600); }
    // what the unseen paint wants: a little over the base, a pixel or two off the straight
    // line at some DPIs as measured text is
    int wantedHeight() const {
        const int off = dpi_ == 120 ? 1 : dpi_ == 144 ? -1 : dpi_ == 168 ? 2 : dpi_ == 192 ? -2 : 0;
        const int content = (int)std::ceil(BASE * 1.12 * dpi_ * uiScale_ / 9600.0) + off;
        const int most = (int)std::lround(scale(BASE) * 1.4f);
        return (int)std::lround((std::max)(scale(BASE), (std::min)(most, content)) * zoom_);
    }
    // fitOverlay's height: taller at once, shorter only once the content has wanted less for SHRINK_MS
    int fittedHeight(int curH, int wantH) {
        int h = (std::max)(curH, wantH);
        if (wantH < curH) {
            if (smallerSince_ < 0) {
                smallerSince_ = now_;
                timerAt_ = now_ + SHRINK_MS + 100;
            } else if (now_ - smallerSince_ >= SHRINK_MS) {
                h = wantH;
                smallerSince_ = -1;
            }
        } else {
            smallerSince_ = -1;
        }
        return h;
    }

    // the messages until there are none: the posted fit, the paint that measures and posts
    // it, the shrink's timer; the fits that moved the window
    int pump() {
        int fits = 0;
        for (int i = 0; i < 100 && !runaway_; i++) {
            if (posted_) {
                fits += fit() ? 1 : 0;
            } else if (invalid_) {
                invalid_ = false;
                posted_ = true;
            } else if (timerAt_ >= 0) {
                now_ = (std::max)(now_, timerAt_);
                timerAt_ = -1;
                invalid_ = true;
            } else {
                return fits;
            }
        }
        runaway_ = true;
        return fits;
    }
    virtual bool fit() = 0;   // MinerGUI::fitOverlay: whether it moved the overlay

    std::vector<DeskScreen> screens_;
    int uiScale_;
    float zoom_;
    int dpi_ = 96;   // the overlay's dpi_
    double grabX_ = 0.5, grabY_ = 0.0;   // where the cursor holds the dragged window, as parts of its size
    bool posted_ = false, invalid_ = false, runaway_ = false;
    long long now_ = 0, smallerSince_ = -1, timerAt_ = -1;
};

class OverlayDesk : public DeskModel {
public:
    // `strip`: the window carries the strip, as the overlay does since the strip came; `kept`: the side it was docked
    // on by hand (MinerGUI::stripKept_), kept where it fits (OverlayStrip::sideKept)
    OverlayDesk(std::vector<DeskScreen> screens, int uiScale, float zoom, bool strip = false,
                std::optional<OverlayStrip::Side> kept = std::nullopt)
        : DeskModel(std::move(screens), uiScale, zoom), strip_(strip), kept_(kept) {}

    // opened with its top left corner at `at`, at that screen's DPI; with the strip as toggleOverlayMode puts it: on
    // the side for the overlay at `at` (stripSideAt), the window round both whole on its screen (overlayOnMonitor)
    void open(POINT at) {
        dpi_ = windowsDpi_ = screenAt(at).dpi;
        const int height = (int)std::lround(scale(BASE) * zoom_);
        if (strip_) {
            const OverlayStrip::Box rest{(int)at.x, (int)at.y, (int)at.x + restWidth(), (int)at.y + height};
            side_ = OverlayStrip::sideKept(rest, boxOf(restScreen(rest).rect), kept_, side_, stripWidth());
            const OverlayStrip::Box window = OverlayStrip::windowOf(rest, side_, stripWidth());
            at = onMonitor({window.left, window.top}, width(), height);
        }
        window_ = {at.x, at.y, at.x + width(), at.y + height};
        invalid_ = true;
        pump();
    }

    // taken at `from` and dragged to `to`, the cursor staying at the same part of the window
    // (WM_GETDPISCALEDSIZE's remarks), then let go; the most fits one step took to settle
    int drag(POINT from, POINT to) {
        takeAt(from, window_);
        const int steps = stepsOf(from, to);
        int most = 0;
        for (int i = 1; i <= steps && !runaway_; i++) most = (std::max)(most, moveTo(between(from, to, i, steps)));
        if (strip_ && !runaway_) most = (std::max)(most, letGo());
        return most;
    }

    const RECT& window() const { return window_; }
    int windowsDpi() const { return windowsDpi_; }
    int deepest() const { return deepest_; }   // WM_DPICHANGED inside WM_DPICHANGED: 1 is none
    // the strip on the side its rule gives for where the overlay stands (none: nothing to be on)
    bool stripOnItsSide() const {
        if (!strip_) return true;
        const OverlayStrip::Box rest = OverlayStrip::restOf(boxOf(window_), side_, stripWidth());
        return OverlayStrip::sideKept(rest, boxOf(restScreen(rest).rect), kept_, side_, stripWidth()) == side_;
    }

private:
    // the screen the strip's side is decided on: that of the rest's top edge (stripSideAt, settleOverlayStrip)
    const DeskScreen& restScreen(const OverlayStrip::Box& rest) const {
        return screenAt({(rest.left + rest.right) / 2, rest.top + scale(12)});
    }
    // fitOverlay's width: the overlay's own and the strip's (overlayStripPx), each at the overlay's size
    int restWidth() const { return (int)std::lround(scale(WIDTH) * zoom_); }
    int stripWidth() const { return strip_ ? (int)std::lround(scale((int)OverlayStrip::WIDTH) * zoom_) : 0; }
    int width() const { return restWidth() + stripWidth(); }

    // a drag: under the cursor at its size; the DPI changes once the window scaled round the
    // cursor lies mostly on the new screen
    int moveTo(POINT cursor) {
        now_ += MOVE_MS;
        const int w = window_.right - window_.left, h = window_.bottom - window_.top;
        window_ = heldAt(cursor, w, h);
        const DeskScreen& on = largerPart(window_);
        if (on.dpi != windowsDpi_) {
            const RECT round = heldAt(cursor, MulDiv(w, on.dpi, windowsDpi_), MulDiv(h, on.dpi, windowsDpi_));
            if (&largerPart(round) == &on) {
                windowsDpi_ = on.dpi;
                dpiChanged(on, round);
            }
        }
        return pump();
    }

    // WM_EXITSIZEMOVE, settleOverlayStrip: the strip's side decided, and once more where the flip's move brought
    // another screen's DPI (OverlayStrip::settleAgain); the fits that followed
    int letGo() {
        const int was = dpi_;
        const bool flipped = flipStrip();
        if (OverlayStrip::settleAgain(flipped, was, dpi_)) flipStrip();
        return flipped ? pump() : 0;
    }
    // ...one decision: the side for the rest where it stands; on a flip the window round it kept on its screen
    // (OverlayStrip::settle, overlayOnMonitor), moved by SetWindowPos
    bool flipStrip() {
        const OverlayStrip::Box window = boxOf(window_);
        const OverlayStrip::Box rest = OverlayStrip::restOf(window, side_, stripWidth());
        const OverlayStrip::Settled settled =
            OverlayStrip::settle(window, side_, stripWidth(), boxOf(restScreen(rest).rect), kept_);
        if (settled.side == side_) return false;
        side_ = settled.side;
        const int height = window.bottom - window.top;
        const POINT at = onMonitor({settled.window.left, settled.window.top}, settled.window.width(), height);
        setWindowPos({at.x, at.y, at.x + window.width(), at.y + height});
        return true;
    }

    // MinerGUI::fitOverlay
    bool fit() override {
        posted_ = false;
        const int curW = window_.right - window_.left, curH = window_.bottom - window_.top;
        const int w = width(), h = fittedHeight(curH, wantedHeight());
        if (w == curW && h == curH) return false;
        POINT at = OverlayScreens::towardsMiddle(window_, w, h, largerPart(window_).rect);
        at = onMonitor(at, w, h);
        setWindowPos({at.x, at.y, at.x + w, at.y + h});
        return true;
    }

    // SetWindowPos from the overlay's code: another screen's DPI comes at once, inside it, with the new
    // size at the old top left corner (Stack Overflow 42867637)
    void setWindowPos(const RECT& to) {
        window_ = to;
        invalid_ = true;
        const DeskScreen& on = largerPart(window_);
        if (on.dpi == windowsDpi_) return;
        const int was = windowsDpi_;
        windowsDpi_ = on.dpi;
        dpiChanged(on, {to.left, to.top, to.left + MulDiv(to.right - to.left, on.dpi, was),
                        to.top + MulDiv(to.bottom - to.top, on.dpi, was)});
    }

    // the WM_DPICHANGED case
    void dpiChanged(const DeskScreen& gave, const RECT& suggested) {
        deepest_ = (std::max)(deepest_, ++nested_);
        if (nested_ > NESTED_MOST) {
            runaway_ = true;
        } else {
            dpi_ = gave.dpi;
            setWindowPos(OverlayScreens::atNewDpi(suggested, gave.rect,
                                                  [&](const RECT& r) { return largerPart(r).rect; }));
        }
        nested_--;
    }

    bool strip_;
    OverlayStrip::Side side_ = OverlayStrip::Side::Right;   // MinerGUI::stripSide_
    std::optional<OverlayStrip::Side> kept_;                 // MinerGUI::stripKept_
    RECT window_{};
    int windowsDpi_ = 96;   // the DPI Windows gave the window
    int nested_ = 0, deepest_ = 0;
};

// ---- ...and since the strip has a window of its own (a5a0594, 20 Dec 2026): Windows gives the card its DPI by the
// card's rect and the strip its own by the strip's. The app places the card with a docked strip as one (fitOverlay,
// overlayOpensAt, settleOverlayStrip), the strip follows the card (placeStripWindow from WM_MOVE, layoutControls and
// the strip's own WM_DPICHANGED) and its grip drags it alone (dragStrip), a drop at the card's side docking it
// (dockDroppedStrip) ----
class TwoWindowDesk : public DeskModel {
public:
    TwoWindowDesk(std::vector<DeskScreen> screens, int uiScale, float zoom)
        : DeskModel(std::move(screens), uiScale, zoom) {}

    // toggleOverlayMode: the card where overlayOpensAt puts it for its rest at `at`, at that screen's DPI; then the
    // strip's window, made off every screen (showStripWindow) and placed
    void open(POINT at) {
        dpi_ = cardDpi_ = screenAt(at).dpi;
        stripDpi_ = screenAt(POINT{-32000, -32000}).dpi;
        const int w = cardWidth(), h = (int)std::lround(scale(BASE) * zoom_);
        const OverlayStrip::Box rest{(int)at.x, (int)at.y, (int)at.x + w, (int)at.y + h};
        side_ = OverlayStrip::sideKept(rest, boxOf(screenAt({at.x + w / 2, at.y + scale(12)}).rect), kept_, side_,
                                       stripWidth());
        const OverlayStrip::Box block = OverlayStrip::windowOf(rest, side_, dockedPx());
        const POINT both = onMonitor({block.left, block.top}, w + dockedPx(), h);
        moveCard({both.x + dockedLeftPx(), both.y, both.x + dockedLeftPx() + w, both.y + h});
        stripUp_ = true;
        placeStrip();
        pump();
    }

    // the card taken at `from` by Windows' own drag and let go at `to` (WM_EXITSIZEMOVE: settleOverlayStrip); the
    // most fits one step took
    int dragCard(POINT from, POINT to) {
        takeAt(from, card_);
        const int steps = stepsOf(from, to);
        int most = 0;
        for (int i = 1; i <= steps && !runaway_; i++) most = (std::max)(most, cardTo(between(from, to, i, steps)));
        if (!runaway_) most = (std::max)(most, letGoCard());
        return most;
    }

    // the strip taken by its grip at `from` and let go at `to` (startStripDrag, dragStrip, endStripDrag): a place of
    // its own, or beside the card again where let go at the card's side
    int dragStrip(POINT from, POINT to) {
        dragging_ = true;
        const RECT start = strip_;
        const int steps = stepsOf(from, to);
        int most = 0;
        for (int i = 1; i <= steps && !runaway_; i++) {
            const POINT p = between(from, to, i, steps);
            moveStrip(rectOf(OverlayStrip::dragged(boxOf(start), (int)(p.x - from.x), (int)(p.y - from.y),
                                                   boxOf(screenAt(p).rect))));
            most = (std::max)(most, pump());
        }
        dragging_ = false;
        if (!runaway_ && (strip_.left != start.left || strip_.top != start.top)) {
            placed_ = true;
            place_ = {strip_.left, strip_.top};
            dockDropped();
            most = (std::max)(most, pump());
        }
        return most;
    }

    const RECT& card() const { return card_; }
    const RECT& strip() const { return strip_; }
    int cardDpi() const { return cardDpi_; }
    bool docked() const { return !placed_; }
    // WM_DPICHANGED inside a WM_DPICHANGED of the same window: 1 is none
    int deepest() const { return (std::max)(cardDeepest_, stripDeepest_); }
    // the strip where placeStripWindow puts it at the card's scale: beside the card on the card's screen, or whole on
    // the screen of a place of its own
    bool stripInPlace() const { return boxOf(strip_) == stripPlace(); }

private:
    static RECT rectOf(const OverlayStrip::Box& b) { return {b.left, b.top, b.right, b.bottom}; }
    // the card's screen as placeStripWindow and settleOverlayStrip take it: that of the middle of its top edge
    OverlayStrip::Box cardScreen() const {
        return boxOf(screenAt({(card_.left + card_.right) / 2, card_.top + scale(12)}).rect);
    }
    int cardWidth() const { return (int)std::lround(scale(WIDTH) * zoom_); }
    int stripWidth() const { return (int)std::lround(scale((int)OverlayStrip::WIDTH) * zoom_); }   // overlayStripPx
    int stripHeight() const {   // stripWindowH
        return (int)std::lround(scale((int)std::lround(OverlayStrip::windowHeight(OverlayStrip::ITEMS.size()))) *
                                zoom_);
    }
    int dockedPx() const { return placed_ ? 0 : stripWidth(); }
    int dockedLeftPx() const { return side_ == OverlayStrip::Side::Left ? dockedPx() : 0; }

    // placeStripWindow's rect: at a place of its own, whole on that screen; else beside the card, on its screen
    OverlayStrip::Box stripPlace() const {
        const int w = stripWidth(), h = stripHeight();
        std::optional<OverlayStrip::Box> own;
        OverlayStrip::Box ownScreen;
        if (placed_) {
            own = OverlayStrip::Box{(int)place_.x, (int)place_.y, (int)place_.x + w, (int)place_.y + h};
            ownScreen = boxOf(screenAt({place_.x + w / 2, place_.y + h / 2}).rect);
        }
        return OverlayStrip::placeOf(own, ownScreen, boxOf(card_), side_, w, h, cardScreen());
    }
    // placeStripWindow: not before the window is made, nor while its grip drags it
    void placeStrip() {
        if (!stripUp_ || dragging_) return;
        const OverlayStrip::Box to = stripPlace();
        if (placed_) place_ = {to.left, to.top};
        moveStrip(rectOf(to));
    }
    // SetWindowPos of the strip's window: another screen's DPI comes inside it, and its WM_DPICHANGED places it again
    // at the overlay's scale, Windows' rect not taken
    void moveStrip(const RECT& to) {
        strip_ = to;
        const DeskScreen& on = largerPart(strip_);
        if (on.dpi == stripDpi_) return;
        stripDpi_ = on.dpi;
        stripDeepest_ = (std::max)(stripDeepest_, ++stripNested_);
        if (stripNested_ > NESTED_MOST) runaway_ = true;
        else placeStrip();
        stripNested_--;
    }
    // SetWindowPos of the card: WM_MOVE and WM_SIZE place the strip (placeStripWindow, layoutControls) and its paint
    // posts a fit; another screen's DPI comes inside it, with the new size at the old top left corner
    void moveCard(const RECT& to) {
        const bool changed =
            to.left != card_.left || to.top != card_.top || to.right != card_.right || to.bottom != card_.bottom;
        card_ = to;
        invalid_ = true;
        if (changed) placeStrip();
        const DeskScreen& on = largerPart(card_);
        if (on.dpi == cardDpi_) return;
        const int was = cardDpi_;
        cardDpi_ = on.dpi;
        cardDpiChanged(on, {to.left, to.top, to.left + MulDiv(to.right - to.left, on.dpi, was),
                            to.top + MulDiv(to.bottom - to.top, on.dpi, was)});
    }
    // the card's WM_DPICHANGED: Windows' rect kept on the screen that gave the DPI (overlayAtNewDpi), then
    // layoutControls places the strip at the new scale
    void cardDpiChanged(const DeskScreen& gave, const RECT& suggested) {
        cardDeepest_ = (std::max)(cardDeepest_, ++cardNested_);
        if (cardNested_ > NESTED_MOST) {
            runaway_ = true;
        } else {
            dpi_ = gave.dpi;
            moveCard(OverlayScreens::atNewDpi(suggested, gave.rect, [&](const RECT& r) { return largerPart(r).rect; }));
            placeStrip();
        }
        cardNested_--;
    }

    // Windows' own drag of the card: under the cursor at its size, the strip following (WM_MOVE); the DPI changes
    // once the card scaled round the cursor lies mostly on the new screen
    int cardTo(POINT cursor) {
        now_ += MOVE_MS;
        const int w = card_.right - card_.left, h = card_.bottom - card_.top;
        card_ = heldAt(cursor, w, h);
        invalid_ = true;
        placeStrip();
        const DeskScreen& on = largerPart(card_);
        if (on.dpi != cardDpi_) {
            const RECT round = heldAt(cursor, MulDiv(w, on.dpi, cardDpi_), MulDiv(h, on.dpi, cardDpi_));
            if (&largerPart(round) == &on) {
                cardDpi_ = on.dpi;
                cardDpiChanged(on, round);
            }
        }
        return pump();
    }

    // WM_EXITSIZEMOVE, settleOverlayStrip: a docked strip's side decided, once more where the flip's move brought
    // another DPI (OverlayStrip::settleAgain); the fits that followed
    int letGoCard() {
        if (placed_) return 0;
        const int was = dpi_;
        const bool flipped = flipStrip();
        if (OverlayStrip::settleAgain(flipped, was, dpi_)) flipStrip();
        return flipped ? pump() : 0;
    }
    // ...one decision: the side for the card on its screen; on a flip the card moved so that the two stay on it
    bool flipStrip() {
        const OverlayStrip::Box card = boxOf(card_);
        const OverlayStrip::Box both = OverlayStrip::windowOf(card, side_, stripWidth());
        const OverlayStrip::Settled settled = OverlayStrip::settle(both, side_, stripWidth(), cardScreen(), kept_);
        if (settled.side == side_) return false;
        side_ = settled.side;
        const POINT at = onMonitor({settled.window.left, settled.window.top}, settled.window.width(), card.height());
        moveCard({at.x + dockedLeftPx(), at.y, at.x + dockedLeftPx() + card.width(), at.y + card.height()});
        placeStrip();
        invalid_ = true;
        return true;
    }
    // endStripDrag's dockDroppedStrip: let go at the card's side, the strip docks there, that side kept, and card and
    // strip go whole on the card's screen as one
    void dockDropped() {
        const std::optional<OverlayStrip::Side> side = OverlayStrip::dockSide(boxOf(strip_), boxOf(card_));
        if (!side) return;
        placed_ = false;
        side_ = *side;
        kept_ = *side;
        const int w = card_.right - card_.left, h = card_.bottom - card_.top;
        const POINT at = onMonitor({card_.left - dockedLeftPx(), card_.top}, w + dockedPx(), h);
        moveCard({at.x + dockedLeftPx(), at.y, at.x + dockedLeftPx() + w, at.y + h});
        placeStrip();
    }

    // MinerGUI::fitOverlay: the card's height after what it shows, the card and a docked strip towards the middle of
    // the card's screen and whole on the screen of the two's top edge
    bool fit() override {
        posted_ = false;
        const int curW = card_.right - card_.left, curH = card_.bottom - card_.top;
        const int w = cardWidth(), h = fittedHeight(curH, wantedHeight());
        if (w == curW && h == curH) return false;
        const int both = w + dockedPx();
        const RECT was = {card_.left - dockedLeftPx(), card_.top, card_.left - dockedLeftPx() + curW + dockedPx(),
                          card_.bottom};
        POINT at = OverlayScreens::towardsMiddle(was, both, h, largerPart(card_).rect);
        at = onMonitor(at, both, h);
        moveCard({at.x + dockedLeftPx(), at.y, at.x + dockedLeftPx() + w, at.y + h});
        return true;
    }

    OverlayStrip::Side side_ = OverlayStrip::Side::Right;   // MinerGUI::stripSide_
    std::optional<OverlayStrip::Side> kept_;                 // MinerGUI::stripKept_
    bool placed_ = false, stripUp_ = false, dragging_ = false;   // stripPlaced_, strip_ made, stripDragging_
    POINT place_{};                                          // stripPlace_
    RECT card_{}, strip_{};
    int cardDpi_ = 96, stripDpi_ = 96;   // the DPI Windows gave each window
    int cardNested_ = 0, cardDeepest_ = 0, stripNested_ = 0, stripDeepest_ = 0;
};

// What a sweep of drags found
struct DeskDrags {
    int drags = 0, unsettled = 0, astray = 0, farSide = 0, nestedMost = 0, fitsMost = 0;
    int stripAway = 0, docked = 0;   // (two windows) the strip not where placeStripWindow puts it; drops that docked
};

// One drag counted: unsettled where WM_DPICHANGED came inside itself or a move took more than 3 fits; the DPI it ends
// with where let go in a screen's middle (on the border Windows itself keeps the old one until the window scaled
// round the cursor lies mostly on the new screen); the strip's side
void tally(DeskDrags& found, const OverlayDesk& desk, int fits, bool inMiddle) {
    found.drags++;
    found.nestedMost = (std::max)(found.nestedMost, desk.deepest());
    found.fitsMost = (std::max)(found.fitsMost, fits);
    if (desk.runaway() || desk.deepest() > 1 || fits > 3) found.unsettled++;
    const int holding = desk.largerPart(desk.window()).dpi;
    if (inMiddle && (desk.dpi() != desk.windowsDpi() || desk.dpi() != holding)) found.astray++;
    if (!desk.stripOnItsSide()) found.farSide++;
}

// ...said in a check's label
std::string settledLine(const DeskDrags& found) {
    char line[160];
    std::snprintf(line, sizeof(line), " (%d drags, %d unsettled; WM_DPICHANGED %d deep at most, %d fits a move)",
                  found.drags, found.unsettled, found.nestedMost, found.fitsMost);
    return line;
}

// A second screen of 1920x1080 or 2560x1440 right, left, above or below the 4K `main`, at its start or end; and the
// border's point on the line through its middle
struct SecondScreen {
    RECT rect;
    POINT border;
    bool beside;   // right or left: a border up and down
};
std::vector<SecondScreen> secondScreens(const RECT& main,
                                        std::initializer_list<SIZE> sizes = {SIZE{1920, 1080}, SIZE{2560, 1440}}) {
    std::vector<SecondScreen> seconds;
    for (const SIZE size : sizes) {
        for (int side = 0; side < 4; side++) {
            for (int atEnd = 0; atEnd < 2; atEnd++) {
                const LONG x = side == 0 ? main.right : side == 1 ? -size.cx : atEnd ? main.right - size.cx : 0;
                const LONG y = side == 2 ? -size.cy : side == 3 ? main.bottom : atEnd ? main.bottom - size.cy : 0;
                const RECT r = {x, y, x + size.cx, y + size.cy};
                const POINT border = {side == 0 ? main.right : side == 1 ? main.left : (r.left + r.right) / 2,
                                      side == 2 ? main.top : side == 3 ? main.bottom : (r.top + r.bottom) / 2};
                seconds.push_back({r, border, side < 2});
            }
        }
    }
    return seconds;
}

// Every second screen, every pair of 100 to 200 %, UI 100 and 150 %, size 100 and 85 %, both ways, taken at the top or
// at the corner. Without the strip opened in the middle of its screen and let go in the other's; with it opened in the
// left or right half (its strip on that side) and let go in the other's middle and across the border - on it and 20,
// 60, 150 and 300 px either side.
DeskDrags dragAcrossScreens(bool strip, std::optional<OverlayStrip::Side> kept = std::nullopt,
                             std::initializer_list<SIZE> sizes = {SIZE{1920, 1080}, SIZE{2560, 1440}}) {
    const RECT main = {0, 0, 3840, 2160};
    const int dpis[] = {96, 120, 144, 168, 192};
    const int acrossBorder[] = {-300, -150, -60, -20, 0, 20, 60, 150, 300};
    DeskDrags found;
    for (const SecondScreen& second : secondScreens(main, sizes)) {
        for (int toMain = 0; toMain < 2; toMain++) {
            const RECT from = toMain ? second.rect : main, to = toMain ? main : second.rect;
            std::vector<POINT> drops = {{(to.left + to.right) / 2, (to.top + to.bottom) / 2}};
            for (const int off : acrossBorder) {
                const POINT b = second.border;
                if (strip) drops.push_back(second.beside ? POINT{b.x + off, b.y} : POINT{b.x, b.y + off});
            }
            const LONG fromW = from.right - from.left, openY = (from.top + from.bottom) / 2 - 100;
            const std::vector<LONG> opens = strip ? std::vector<LONG>{from.left + fromW / 4, from.left + fromW * 3 / 4}
                                                  : std::vector<LONG>{from.left + fromW / 2};
            for (const int mainDpi : dpis) {
                for (const int secondDpi : dpis) {
                    if (mainDpi == secondDpi) continue;
                    for (const int ui : {100, 150}) {
                        for (const float zoom : {1.0f, 0.85f}) {
                            for (int corner = 0; corner < 2; corner++) {
                                for (const LONG openX : opens) {
                                    for (size_t k = 0; k < drops.size(); k++) {
                                        OverlayDesk desk({{main, mainDpi}, {second.rect, secondDpi}}, ui, zoom, strip,
                                                         kept);
                                        desk.open({openX - 200, openY});
                                        const RECT w = desk.window();
                                        const POINT taken = corner ? POINT{w.right - 10, w.bottom - 10}
                                                                   : POINT{(w.left + w.right) / 2, w.top + 10};
                                        tally(found, desk, desk.drag(taken, drops[k]), k == 0);
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    return found;
}

// ...one drag of the card or of the strip counted as tally counts one, and where the strip stands after it
void tallyTwo(DeskDrags& found, const TwoWindowDesk& desk, int fits, bool inMiddle) {
    found.drags++;
    found.nestedMost = (std::max)(found.nestedMost, desk.deepest());
    found.fitsMost = (std::max)(found.fitsMost, fits);
    if (desk.runaway() || desk.deepest() > 1 || fits > 3) found.unsettled++;
    const int holding = desk.largerPart(desk.card()).dpi;
    if (inMiddle && (desk.dpi() != desk.cardDpi() || desk.dpi() != holding)) found.astray++;
    if (!desk.stripInPlace()) found.stripAway++;
}

// The card with its strip beside it dragged as dragAcrossScreens drags the overlay with its strip (every second
// screen, every pair of 100 to 200 %, UI 100 and 150 %, size 100 and 85 %, opened in the left or right half, taken at
// the top or the corner, let go in the other screen's middle and across the border); and the strip alone, by its
// grip, from beside the card to the same places, then back to the card's side, which docks it
DeskDrags dragTwoWindows() {
    const RECT main = {0, 0, 3840, 2160};
    const int dpis[] = {96, 120, 144, 168, 192};
    const int acrossBorder[] = {-300, -150, -60, -20, 0, 20, 60, 150, 300};
    DeskDrags found;
    for (const SecondScreen& second : secondScreens(main)) {
        for (int toMain = 0; toMain < 2; toMain++) {
            const RECT from = toMain ? second.rect : main, to = toMain ? main : second.rect;
            std::vector<POINT> drops = {{(to.left + to.right) / 2, (to.top + to.bottom) / 2}};
            for (const int off : acrossBorder) {
                const POINT b = second.border;
                drops.push_back(second.beside ? POINT{b.x + off, b.y} : POINT{b.x, b.y + off});
            }
            const LONG fromW = from.right - from.left, openY = (from.top + from.bottom) / 2 - 100;
            for (const int mainDpi : dpis) {
                for (const int secondDpi : dpis) {
                    if (mainDpi == secondDpi) continue;
                    const std::vector<DeskScreen> desk = {{main, mainDpi}, {second.rect, secondDpi}};
                    for (const int ui : {100, 150}) {
                        for (const float zoom : {1.0f, 0.85f}) {
                            for (const LONG openX : {from.left + fromW / 4, from.left + fromW * 3 / 4}) {
                                for (size_t k = 0; k < drops.size(); k++) {
                                    for (int corner = 0; corner < 2; corner++) {
                                        TwoWindowDesk card(desk, ui, zoom);
                                        card.open({openX - 200, openY});
                                        const RECT c = card.card();
                                        const POINT taken = corner ? POINT{c.right - 10, c.bottom - 10}
                                                                   : POINT{(c.left + c.right) / 2, c.top + 10};
                                        tallyTwo(found, card, card.dragCard(taken, drops[k]), k == 0);
                                    }
                                    TwoWindowDesk strip(desk, ui, zoom);
                                    strip.open({openX - 200, openY});
                                    const RECT s = strip.strip();
                                    const POINT grip = {(s.left + s.right) / 2, s.bottom - 10};
                                    tallyTwo(found, strip, strip.dragStrip(grip, drops[k]), false);
                                    // ...back: its left edge to the card's right, level with the card's top
                                    const RECT c = strip.card(), t = strip.strip();
                                    const POINT held = {(t.left + t.right) / 2, t.bottom - 10};
                                    const POINT dock = {c.right + (held.x - t.left), c.top + (held.y - t.top)};
                                    tallyTwo(found, strip, strip.dragStrip(held, dock), false);
                                    if (strip.docked()) found.docked++;
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    return found;
}

}  // namespace

// Bedrock locked up when a player moved the overlay to a second screen (19 Dec 2026): Windows' rect for
// the new DPI can hand that DPI straight back, inside the SetWindowPos, on and on (OverlayScreens::atNewDpi)
void checkOverlayScreens(bool& allPassed) {
    const RECT main = {0, 0, 3840, 2160}, above = {0, -1080, 1920, 0};
    allPassed &= check([&] {
        const OverlayDesk desk({{main, 96}, {above, 192}}, 100, 1.0f);
        const auto screenOf = [&](const RECT& r) { return desk.largerPart(r).rect; };
        // grown at its top left corner, whole on the upper screen before, it lies mostly on the main one
        const RECT grown = OverlayScreens::atNewDpi({1398, -238, 2198, 238}, above, screenOf);
        const RECT kept = OverlayScreens::atNewDpi({1000, -500, 1400, -100}, above, screenOf);
        return grown.left == 1120 && grown.top == -476 && grown.right == 1920 && grown.bottom == 0 &&
               kept.left == 1000 && kept.top == -500 && kept.right == 1400 && kept.bottom == -100;
    }(), "a new DPI's rect whose larger part lies on the other screen is put whole on the screen that gave the DPI; "
         "one mostly on that screen stays where Windows put it");

    const DeskDrags plain = dragAcrossScreens(false);
    allPassed &= check(plain.drags == 5120 && plain.unsettled == 0,
                       std::string("the overlay dragged from a 4K screen to a second one beside, above or below it and "
                                   "back, every pair of 100 to 200 %, settles after every move") + settledLine(plain));
    allPassed &= check(plain.drags == 5120 && plain.astray == 0,
                       "...and ends with the DPI of the screen that holds the larger part of it, the overlay's own "
                       "the same");

    // ...as wide as it is since the strip of Bedrock's windows came, on either side, and let go also across the border:
    // there a flip of the strip moves it by SetWindowPos, and another screen's DPI can come inside that
    const DeskDrags strip = dragAcrossScreens(true);
    allPassed &= check(strip.drags == 102400 && strip.unsettled == 0,
                       std::string("...with its strip of Bedrock's windows on either side, let go in the other "
                                   "screen's middle or across the border, it settles after every move and after "
                                   "the strip's flip") + settledLine(strip));
    allPassed &= check(strip.drags == 102400 && strip.astray == 0,
                       "...and, let go in the other screen's middle, ends with the DPI of the screen that holds "
                       "the larger part of it");
    allPassed &= check(strip.drags == 102400 && strip.farSide == 0,
                       "...and its strip ends on the side of the nearer screen edge, also where the flip's move "
                       "brought another screen's DPI and that moved the overlay across the screen's middle (" +
                           std::to_string(strip.farSide) + " on the far side)");
}

// ...and with the side the strip was docked on by hand kept (OverlayStrip::sideKept, his word 21 Dec 2026): the same
// drags, kept left and kept right - it flips where it stops fitting at its screen's edge, also across a border
void checkOverlayScreensKeptSide(bool& allPassed) {
    DeskDrags kept;
    for (const OverlayStrip::Side side : {OverlayStrip::Side::Left, OverlayStrip::Side::Right}) {
        const DeskDrags found = dragAcrossScreens(true, side);
        kept.drags += found.drags;
        kept.unsettled += found.unsettled;
        kept.astray += found.astray;
        kept.farSide += found.farSide;
        kept.nestedMost = (std::max)(kept.nestedMost, found.nestedMost);
        kept.fitsMost = (std::max)(kept.fitsMost, found.fitsMost);
    }
    allPassed &= check(kept.drags == 204800 && kept.unsettled == 0 && kept.astray == 0 && kept.farSide == 0,
                       std::string("...with the side its strip was docked on kept, left or right, it settles after "
                                   "every move and flip, ends with the DPI of the screen holding most of it, its strip "
                                   "on the kept side where that fits, else the other (") +
                           std::to_string(kept.farSide) + " elsewhere, " + std::to_string(kept.astray) + " astray)" +
                           settledLine(kept));
}

// Since the strip has a window of its own (a5a0594, 20 Dec 2026) Windows decides the card's DPI by the card alone and
// the strip's by the strip; the app places the two as one, the strip follows the card and moves it only on a drop
// that docks: no two windows moving each other without end, in the desk model (TwoWindowDesk)
void checkOverlayStripWindowScreens(bool& allPassed) {
    const DeskDrags two = dragTwoWindows();
    const int drags = 2 * 102400;   // the card's drags, and the strip's there and back
    allPassed &= check(two.drags == drags && two.unsettled == 0,
                       std::string("the overlay's card and its strip, two windows: the card dragged to a second "
                                   "screen and back, the strip dragged there by its grip and back to the card's side, "
                                   "every pair of 100 to 200 %, settle after every move, flip and drop") +
                           settledLine(two));
    allPassed &= check(two.drags == drags && two.astray == 0,
                       "...the card, let go in the other screen's middle, ends with the DPI of the screen holding "
                       "most of it");
    allPassed &= check(two.drags == drags && two.stripAway == 0 && two.docked > 0,
                       "...and the strip stands where placeStripWindow puts it at the card's scale - beside the card "
                       "on its screen, or whole on the screen of its own place (" + std::to_string(two.stripAway) +
                           " elsewhere; " + std::to_string(two.docked) + " of 51200 docked again at the card's side)");
}

// The player's desk of 19 Dec 2026: a 4K screen and wide ones. The overlay as 3.1.0 has it, without the strip, dragged
// to a 3440x1440 or 5120x1440 screen beside, above or below the 4K one and back
void checkOverlayWideScreens(bool& allPassed) {
    const DeskDrags wide = dragAcrossScreens(false, std::nullopt, {SIZE{3440, 1440}, SIZE{5120, 1440}});
    allPassed &= check(wide.drags == 5120 && wide.unsettled == 0 && wide.astray == 0,
                       std::string("the overlay dragged from a 4K screen to a wide one of 3440x1440 or 5120x1440 "
                                   "beside, above or below it and back, every pair of 100 to 200 %, settles after "
                                   "every move and ends with the DPI of the screen holding most of it") +
                           settledLine(wide));
}

// A tool window on a screen with less room than its page (PageScroll.h).
// The figures are a player's: Blueprints at 125 % is 1250 px of page and,
// with the frame, 1281 px of window; his 1080 px screen leaves 1032 above the
// taskbar, and the client then 1001.
void checkPageScroll(bool& allPassed) {
    namespace P = SCMiner::PageScroll;
    allPassed &= check(P::openHeight(1281, 0, 1032) == 1032, "a tool window opens no taller than its screen's work area");
    allPassed &= check(P::openHeight(1281, 0, 1392) == 1281, "...and at its whole page where that fits");
    allPassed &= check(P::openHeight(1281, 900, 1392) == 900 && P::openHeight(1281, 1500, 1392) == 1281,
                       "...at the height the player dragged it to, never past the page");
    allPassed &= check(P::maxTop(1250, 1001) == 249 && P::maxTop(1000, 1001) == 0,
                       "a page scrolls as far as it reaches past the window, and not at all when it fits");
    allPassed &= check(P::clampTop(-5, 1250, 1001) == 0 && P::clampTop(400, 1250, 1001) == 249,
                       "...and never off either end");
    {
        // track: the client less 4 px at either end
        const P::Thumb atTop = P::thumbOf(993, 1250, 1001, 0, 28);
        const P::Thumb atEnd = P::thumbOf(993, 1250, 1001, 249, 28);
        allPassed &= check(atTop.y == 0 && atTop.h == 795 && atEnd.y + atEnd.h == 993,
                           "the thumb is the share of the page in view, at the top and at the end of the track (got " +
                               std::to_string(atTop.h) + " px from " + std::to_string(atTop.y) + ", end at " +
                               std::to_string(atEnd.y + atEnd.h) + ")");
        allPassed &= check(P::thumbOf(492, 10000, 500, 0, 28).h == 28, "...never shorter than the least thumb");
        allPassed &= check(P::thumbOf(993, 1000, 1001, 0, 28).h == 993, "...and the whole track for a page that fits");
        bool back = true;
        for (int top = 0; top <= 249; top += 7) {
            const P::Thumb t = P::thumbOf(993, 1250, 1001, top, 28);
            back &= std::abs(P::topForThumb(t.y, 993, t.h, 1250, 1001) - top) <= 1;
        }
        allPassed &= check(back && P::topForThumb(9999, 993, 795, 1250, 1001) == 249 &&
                               P::topForThumb(-50, 993, 795, 1250, 1001) == 0,
                           "the thumb dragged puts the page where the thumb shows it, ends included");
    }
    allPassed &= check(P::stepTowards(0, true, 2500, 1001, 40) == 961 && P::stepTowards(961, false, 2500, 1001, 40) == 0 &&
                           P::stepTowards(961, true, 2500, 1001, 40) == 1499,
                       "a click beside the thumb moves the page a window's height less 40 px, kept on the page");
}

void checkWaylandWindows(bool& allPassed) {
    // --- Bedrock's windows on a Wayland desktop (LinuxWindows.h): X11 through
    //     XWayland, the overlay out of the window manager's hands ---
#ifndef _WIN32
    namespace W = SCMiner::LinuxWindows;
    allPassed &= check(W::qtPlatform(nullptr, nullptr, "wayland-0", ":0") == "xcb" &&
                           W::qtPlatform(nullptr, "wayland", "wayland-0", ":1") == "xcb" &&
                           W::qtPlatform(nullptr, "wayland;xcb", "wayland-0", ":0") == "xcb" &&
                           W::qtPlatform(nullptr, "", "wayland-0", ":0") == "xcb" &&
                           W::ownChoice(nullptr, "wayland") && W::ownChoice(nullptr, nullptr),
                       "on a Wayland desktop with XWayland Bedrock's windows speak X11, also where the session "
                       "put wayland into QT_QPA_PLATFORM");
    allPassed &= check(W::qtPlatform(nullptr, nullptr, "wayland-0", nullptr).empty() &&
                           W::qtPlatform(nullptr, nullptr, "wayland-0", "").empty() &&
                           W::qtPlatform(nullptr, nullptr, nullptr, ":0").empty() &&
                           W::qtPlatform(nullptr, "wayland", "wayland-0", nullptr).empty(),
                       "without XWayland, and on an X11 desktop, Qt chooses as it would");
    allPassed &= check(W::qtPlatform(nullptr, "offscreen", "wayland-0", ":0").empty() &&
                           W::qtPlatform(nullptr, "xcb", "wayland-0", ":0").empty() &&
                           W::qtPlatform("wayland", nullptr, "wayland-0", ":0") == "wayland" &&
                           W::qtPlatform("wayland", "xcb", "wayland-0", ":0") == "wayland" &&
                           !W::ownChoice("wayland", nullptr) && !W::ownChoice(nullptr, "offscreen"),
                       "a platform the player names - BEDROCK_QT_PLATFORM, or QT_QPA_PLATFORM other than Wayland - "
                       "is the one taken, the self-test's offscreen too");
    allPassed &= check(W::withoutXInput2("xcb", "wayland-0") && !W::withoutXInput2("xcb", nullptr) &&
                           !W::withoutXInput2("xcb", "") && !W::withoutXInput2("wayland", "wayland-0") &&
                           !W::withoutXInput2("", "wayland-0"),
                       "Qt leaves XInput 2 alone only where Bedrock asks for X11 through XWayland, whose pointer "
                       "devices changing under it Qt's xcb plugin dies of");
    allPassed &= check(W::bypassesWindowManager(true, true, true, false) &&
                           !W::bypassesWindowManager(false, true, true, false) &&
                           !W::bypassesWindowManager(true, false, true, false) &&
                           !W::bypassesWindowManager(true, true, false, false) &&
                           !W::bypassesWindowManager(true, true, true, true),
                       "only a captionless top-level window that stays on top bypasses the window manager, and "
                       "only under X11: the overlay, not the full window nor a tool window");
    const W::Point to = W::dragTo({1500, 200}, {1700, 230}, {1450, 900});
    allPassed &= check(to.x == 1250 && to.y == 870,
                       "a window the shim drags itself moves as far as the pointer has since the press");
    const std::string ownXcb = W::describe("xcb", "xcb", true, true);
    allPassed &= check(ownXcb.find("XWayland") != std::string::npos &&
                           ownXcb.find("BEDROCK_QT_PLATFORM=wayland") != std::string::npos &&
                           ownXcb.find("over a full-screen game") != std::string::npos &&
                           W::describe("xcb", "", false, false).rfind("X11 - ", 0) == 0 &&
                           W::describe("wayland", "", false, true).find("covers it") != std::string::npos &&
                           W::describe("wayland", "wayland", false, true).find("BEDROCK_QT_PLATFORM") !=
                               std::string::npos &&
                           W::describe("offscreen", "", false, false) == "offscreen",
                       "the session file says which window system Bedrock's windows speak and whether the overlay "
                       "stays over a full-screen game");

    // Bedrock's side of the desktop for the portal's picture (LinuxDesktop.h)
    namespace D = SCMiner::LinuxDesktop;
    std::vector<std::uint8_t> reply(32 + 28 + 24, 0);
    auto put16 = [&](size_t at, std::uint16_t v) { std::memcpy(&reply[at], &v, 2); };
    auto put32 = [&](size_t at, std::uint32_t v) { std::memcpy(&reply[at], &v, 4); };
    reply[0] = 1;
    put32(4, (28 + 24) / 4);
    put32(12, 2);
    put32(16, 1);
    put16(32 + 6, 1);   // one output
    put16(32 + 12, 1920);
    put16(32 + 14, 1080);
    put16(60 + 8, static_cast<std::uint16_t>(1920));
    put16(60 + 10, static_cast<std::uint16_t>(-200));   // above the first
    put16(60 + 12, 2560);
    put16(60 + 14, 1440);
    const auto monitors = D::monitorsOf(reply.data(), reply.size());
    const bool cut = D::monitorsOf(reply.data(), reply.size() - 4).empty();
    reply[0] = 0;
    const bool error = D::monitorsOf(reply.data(), reply.size()).empty();
    allPassed &= check(monitors.size() == 2 && monitors[0] == cv::Rect(0, 0, 1920, 1080) &&
                           monitors[1] == cv::Rect(1920, -200, 2560, 1440) && cut && error,
                       "RandR's monitors are read off its reply, each one's outputs stepped over; a reply cut short "
                       "or an error gives none");
    const int frame[4] = {2, 2, 30, 2};
    const cv::Rect inside(100, 100, 400, 300);
    allPassed &= check(D::onTop(inside, frame, true, false) == inside &&
                           D::onTop(inside, frame, false, true) == cv::Rect(98, 70, 404, 332) &&
                           D::onTop(inside, frame, false, false).area() == 0,
                       "a window of Bedrock's is taken for over the game where it bypasses the window manager, and "
                       "with its frame while Bedrock has the focus; not otherwise");
#else
    (void)allPassed;
#endif
}

}  // namespace selftest_detail
