// The scan panel's three labels - Mass, Resistance, Instability - as the
// player's language file has them: StarStrings writes "Res:", a German pack
// "Widerstand:". The panel reader searches for the label column so written, in
// the panel's own letters, and knows it by these words as by the game's.
#pragma once

#include "FileTimes.h"
#include "GameFiles.h"
#include "GameTexts.h"
#include "LanguageFile.h"
#include "TextTools.h"
#include "WholeFile.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <string>
#include <string_view>

namespace SCMiner {

// The three in the panel's order, each in the letters the line reader tells
// apart, A to Z; all three empty where none are known
using PanelLabels = std::array<std::string, 3>;

// The ones the panel reader looks for before the game's own: set by the app out
// of the file the game reads (panelLabelsFile), on the thread the looks are
// made on. For the bench and the tools: BEDROCK_PANEL_LABELS=Masse:,Widerstand:,Instblt.:
void setPanelLabels(const PanelLabels& labels);
const PanelLabels& panelLabels();

// The game's own, without a language pack
inline const PanelLabels& gamePanelLabels() {
    static const PanelLabels labels = {"MASS", "RESISTANCE", "INSTABILITY"};
    return labels;
}

// A text in the letters A to Z, upper case: an accented one without its accent
// ("Instabilità:" is INSTABILITA), and nothing of all the rest
inline std::string latinLetters(std::string_view utf8) {
    // U+00C0 to U+017F, two bytes each: Latin-1's letters and Extended-A's
    static constexpr std::string_view BARE =
        "AAAAAAACEEEEIIIIDNOOOOO OUUUUYTSAAAAAAACEEEEIIIIDNOOOOO OUUUUYTY"
        "AAAAAACCCCCCCCDDDDEEEEEEEEEEGGGGGGGGHHHHIIIIIIIIIIIIJJKKKLLLLLLLLLLNNNNNNNNN"
        "OOOOOOOORRRRRRSSSSSSSSTTTTTTUUUUUUUUUUUUWWYYYZZZZZZS";
    static_assert(BARE.size() == 0x180 - 0xC0);
    std::string out;
    for (size_t i = 0; i < utf8.size(); i++) {
        const unsigned char c = (unsigned char)utf8[i];
        char letter = TextTools::upperAscii(utf8[i]);
        if (c >= 0xC3 && c <= 0xC5 && i + 1 < utf8.size()) {
            letter = BARE[(size_t)((c & 0x1F) << 6 | ((unsigned char)utf8[++i] & 0x3F)) - 0xC0];
        }
        if (letter >= 'A' && letter <= 'Z') out += letter;
    }
    return out;
}

// The labels of three texts as a language file writes them ("Masse:",
// "Widerstand:", "Instblt.:"). None where they are the game's own, or where one
// has fewer than three such letters: a Korean pack's have none.
inline PanelLabels panelLabelsOf(const std::array<std::string, 3>& texts) {
    static constexpr size_t LEAST_LETTERS = 3;
    PanelLabels labels;
    for (size_t i = 0; i < labels.size(); i++) {
        labels[i] = latinLetters(LanguageFile::withoutMarkup(texts[i]));
        if (labels[i].size() < LEAST_LETTERS) return {};
    }
    return labels == gamePanelLabels() ? PanelLabels{} : labels;
}

// ...out of a global.ini
inline PanelLabels panelLabelsIn(std::string_view languageFile) {
    // (the keys as LanguageFile::bareKey has them)
    static constexpr std::array<std::string_view, 3> KEYS = {
        "hud_mining_scanning_depositmass", "hud_mining_scanning_resistance", "hud_mining_scanning_instability"};
    std::array<std::string, 3> texts;
    LanguageFile::Line line;
    for (size_t at = LanguageFile::afterBom(languageFile); LanguageFile::nextLine(languageFile, at, line);) {
        const auto key = std::find(KEYS.begin(), KEYS.end(), LanguageFile::bareKey(line.key));
        if (key != KEYS.end()) texts[(size_t)(key - KEYS.begin())] = std::string(line.value);
    }
    return panelLabelsOf(texts);
}

// The language file a channel's game reads and the labels in it
struct PanelLabelsFile {
    std::string version;   // its path, size and time; empty where the game reads none
    PanelLabels labels;
};

// ...as it is now, `last` being what the last look found: in the folder of the
// language user.cfg sets. Where that sets none the game reads its own texts.
// Read only where it is another version: ten megabytes, off the UI thread.
inline PanelLabelsFile panelLabelsFile(const std::filesystem::path& channel, const PanelLabelsFile& last) {
    std::string cfg;
    WholeFile::read(GameTexts::placeFor(channel, {"user.cfg"}), cfg);
    bool unset = false;
    const std::string language = GameTexts::gameLanguage(cfg, unset);
    if (unset || language.empty()) return {};
    const std::filesystem::path file = GameTexts::placeFor(channel, {"data", "Localization", language, "global.ini"});
    const std::string stamp = FileTimes::versionOf(file);
    if (stamp.empty()) return {};
    PanelLabelsFile now{GameFiles::textOf(file) + " " + stamp, {}};
    std::string text;
    if (now.version == last.version || !WholeFile::read(file, text)) return last;
    now.labels = panelLabelsIn(text);
    return now;
}

}  // namespace SCMiner
