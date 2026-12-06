#pragma once
// Where a line may break inside a run of letters with no space in it:
// between Chinese, Japanese and Korean signs, as GDI+ breaks them on Windows.
// A text without such a sign breaks at its spaces only, as it always has.
//
// A break is allowed between two signs when one of them is CJK - an
// ideograph, kana, a Hangul syllable, a full-width form - and neither the
// second closes (。、，」） ... and the Latin ones, ー and the small kana)
// nor the first opens (「（《 ... and the Latin ones). Signs beyond the
// Basic Multilingual Plane (the ideographs of the extensions, emoji) are
// read whole from a surrogate pair; a pair is never broken.
//
// Header only: the window code's fitLines and the Linux GDI+ shim's
// wrapping both ask it, and the self-test checks it.
#include <cstddef>
#include <string>
#include <vector>

namespace SCMiner {
namespace LineBreak {

inline bool cjk(char32_t c) {
    return (c >= 0x2E80 && c <= 0x2FDF) ||    // radicals
           (c >= 0x3000 && c <= 0x303F) ||    // CJK punctuation
           (c >= 0x3040 && c <= 0x30FF) ||    // hiragana, katakana
           (c >= 0x3100 && c <= 0x31BF) ||    // bopomofo, Hangul jamo (compat.)
           (c >= 0x31F0 && c <= 0x31FF) ||    // katakana extension
           (c >= 0x3200 && c <= 0x4DBF) ||    // enclosed, compatibility, extension A
           (c >= 0x4E00 && c <= 0x9FFF) ||    // unified ideographs
           (c >= 0xA960 && c <= 0xA97F) ||    // Hangul jamo extension A
           (c >= 0xAC00 && c <= 0xD7AF) ||    // Hangul syllables
           (c >= 0xF900 && c <= 0xFAFF) ||    // compatibility ideographs
           (c >= 0xFE30 && c <= 0xFE4F) ||    // compatibility forms
           (c >= 0xFF00 && c <= 0xFF60) ||    // full-width forms
           (c >= 0xFFE0 && c <= 0xFFE6) ||
           (c >= 0x20000 && c <= 0x3FFFF);    // extensions B and on
}

// No line starts with it
inline bool closes(char32_t c) {
    static const char32_t marks[] = U"!%),.:;?]}¢°»’”‰′″℃"
                                    U"、。々〉》」』】〕〗〙〛〞〟"
                                    U"ぁぃぅぇぉっゃゅょゎゕゖ"
                                    U"゛゜ゝゞ゠ァィゥェォッャュ"
                                    U"ョヮヵヶ・ーヽヾㇰㇱㇲㇳㇴ"
                                    U"ㇵㇶㇷㇸㇹㇺㇻㇼㇽㇾㇿ"
                                    U"﹐﹑﹒﹔﹕﹖﹗﹚﹜﹞"
                                    U"！％），．：；？］｝｠｡｣､"
                                    U"･ｧｨｩｪｫｬｭｮｯｰﾞﾟ￠";
    for (const char32_t* m = marks; *m; ++m) {
        if (*m == c) return true;
    }
    return false;
}

// No line ends with it
inline bool opens(char32_t c) {
    static const char32_t marks[] = U"([{£¥«‘“〈《「『【〔〖〘"
                                    U"〚〝﹙﹛﹝＄（［｛｟｢￡￥￦";
    for (const char32_t* m = marks; *m; ++m) {
        if (*m == c) return true;
    }
    return false;
}

inline bool between(char32_t before, char32_t after) {
    return (cjk(before) || cjk(after)) && !closes(after) && !opens(before);
}

// The sign that starts at text[at] and how many wchar_t it takes (two for a
// surrogate pair where wchar_t is 16 bits wide)
template <typename Char>
inline char32_t signAt(const std::basic_string<Char>& text, size_t at, size_t* length) {
    const char32_t c = static_cast<char32_t>(text[at]);
    if (sizeof(Char) == 2 && c >= 0xD800 && c <= 0xDBFF && at + 1 < text.size()) {
        const char32_t low = static_cast<char32_t>(text[at + 1]);
        if (low >= 0xDC00 && low <= 0xDFFF) {
            *length = 2;
            return 0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00);
        }
    }
    *length = 1;
    return c;
}

// A word (a run without a space) cut where a line may break inside it:
// the word itself, whole, when it holds no CJK sign
template <typename Char>
inline std::vector<std::basic_string<Char>> pieces(const std::basic_string<Char>& word) {
    std::vector<std::basic_string<Char>> out;
    size_t start = 0, at = 0, length = 0;
    char32_t before = 0;
    bool any = false;
    while (at < word.size()) {
        const char32_t sign = signAt(word, at, &length);
        if (at > 0 && between(before, sign)) {
            out.push_back(word.substr(start, at - start));
            start = at;
            any = true;
        }
        before = sign;
        at += length;
    }
    if (!any) return {word};
    out.push_back(word.substr(start));
    return out;
}

}  // namespace LineBreak
}  // namespace SCMiner
