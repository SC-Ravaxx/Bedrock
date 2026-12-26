// What the Ore Finder's panels set their words with, in both its files: keys kept from before this look
// without their joining dots, lines broken at the kit's own widths, and facts side by side.
#pragma once

#include "Cockpit.h"

#include <sstream>

namespace SCMiner {
namespace orefinder {

// A heading's key from before this look ("WHERE TO FIND  ·", "  ·  posted ") without its joining dots, so
// that the languages keep their rows
inline std::wstring unjoined(const std::wstring& words) {
    const wchar_t* const around = L" \u00B7";
    const size_t from = words.find_first_not_of(around), to = words.find_last_not_of(around);
    return from == std::wstring::npos ? std::wstring() : words.substr(from, to - from + 1);
}

// ...and two words one key joins with a dot ("Share of rock  ·  Quality")
inline std::pair<std::wstring, std::wstring> halves(const std::wstring& words) {
    const size_t dot = words.find(L'\u00B7');
    if (dot == std::wstring::npos) return {words, std::wstring()};
    return {unjoined(words.substr(0, dot)), unjoined(words.substr(dot + 1))};
}

// The words in lines `room` wide, as the kit measures them (tracked capitals too), broken between words
inline std::vector<std::wstring> wrapped(Gdiplus::Graphics& g, float s, const std::wstring& words,
                                         cockpit::Style style, float room) {
    std::vector<std::wstring> lines;
    std::wstring line;
    std::wstringstream in(words);
    for (std::wstring word; in >> word;) {
        const std::wstring longer = line.empty() ? word : line + L" " + word;
        if (!line.empty() && cockpit::textWidth(g, s, longer, style) > room) {
            lines.push_back(line);
            line = word;
        } else {
            line = longer;
        }
    }
    if (!line.empty()) lines.push_back(line);
    return lines;
}

// One fact of a line of facts: its icon (or none), its words, their colour
struct Fact {
    cockpit::Sign icon;
    std::wstring words;
    Gdiplus::Color colour;
};

inline float factWidth(Gdiplus::Graphics& g, float s, const Fact& fact) {
    return fact.icon ? cockpit::iconValueWidth(g, s, fact.words)
                     : cockpit::textWidth(g, s, fact.words, cockpit::Style::Small);
}

// Facts set side by side into lines, the first `room` wide, those under it `wide`
inline std::vector<std::vector<Fact>> flow(Gdiplus::Graphics& g, float s, const std::vector<Fact>& facts,
                                           float room, float wide, float gap) {
    std::vector<std::vector<Fact>> lines(1);
    float used = 0;
    for (const Fact& fact : facts) {
        const float w = factWidth(g, s, fact);
        if (!lines.back().empty() && used + gap + w > (lines.size() == 1 ? room : wide)) {
            lines.emplace_back();
            used = 0;
        }
        used += (lines.back().empty() ? 0.0f : gap) + w;
        lines.back().push_back(fact);
    }
    return lines;
}

inline void drawFacts(Gdiplus::Graphics& g, float s, float x, float base, const std::vector<Fact>& line, float gap,
                      float end) {
    for (const Fact& fact : line) {
        const std::wstring words =
            cockpit::cut(g, s, fact.words, cockpit::Style::Small, end - x - (fact.icon ? cockpit::iconValueWidth(g, s, L"") : 0.0f));
        x = gap + (fact.icon ? cockpit::iconValue(g, s, x, base, fact.icon, words, fact.colour)
                             : cockpit::text(g, s, x, base, words, cockpit::Style::Small, fact.colour));
    }
}

}  // namespace orefinder
}  // namespace SCMiner
