// Small rules about plain text that more than one part of Bedrock goes by:
// blanks cut off a text's ends, ASCII case, a line's fields, and how many
// letters two words are apart (for the readers that match what they read
// against the names the game has). Bytes only - nothing here knows UTF-8, a
// file or the game, and no byte of 0x80 or above is ever changed.
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace SCMiner {
namespace TextTools {

// `text` without the blanks at its ends: space, tab, the line ends, form
// feed and vertical tab (what std::isspace counts). A no-break space is two
// bytes of UTF-8 and stays.
std::string trimmed(std::string_view text);

// The same for one line of a file: space, tab and carriage return go, and
// nothing else does.
std::string trimmedLine(std::string_view text);

// A to Z in lower case and every other byte as it is, whatever the system's
// language: std::tolower follows the locale, which Qt takes from the
// environment under Linux.
std::string lowerAscii(std::string text);
// ...and a to z in upper case, the same way
std::string upperAscii(std::string text);
// Upper or lower case as .NET's invariant culture has them for the names that
// come up: ASCII, and the accented letters of Latin-1 (U+00C0..U+00DE and
// U+00E0..U+00FE, but for the two signs between). The text keeps its length.
std::string recased(const std::string& s, bool upper);

// Equal, with A-Z and a-z taken for the same letters; every other byte has
// to match.
bool sameAscii(std::string_view a, std::string_view b);

// True where `s` is not empty and every byte of it is 0-9 or a-f: the form of
// the ids and tokens Bedrock draws (randomHex) and is handed back
bool isLowerHex(std::string_view s);
// `digits` of lower-case hex from the system's own random source
// (random_device: rand_s on Windows, /dev/urandom on Linux), eight to a draw
std::string randomHex(std::size_t digits);

// The fields of `text` between `sep`, empty ones too, as a std::getline loop
// gives them: none after a separator that ends the text, and none at all for
// an empty text. "a\t\tb" has three, "a\t" one, "\t" one that is empty.
std::vector<std::string> split(std::string_view text, char sep);

// The whole of `field` as a count from 0 to `most`, the way std::stoll reads
// it (blanks and a plus before the figures taken); -1 where it is none.
long long countIn(const std::string& field, long long most);

// The code point `c` put on the end of `out` in UTF-8: one byte up to
// U+007F, then two, three and four. Not checked: a surrogate or a number past
// U+10FFFF goes in as the same bit pattern.
void appendUtf8(std::string& out, char32_t c);

// The fewest letters put in, left out or changed that make `a` into `b`
// (Levenshtein): 3 for KITTEN and SITTING, the other's length against "".
int editDistance(std::string_view a, std::string_view b);

// The fewest edits that make `piece` out of some stretch of `text`, wherever
// in it: "TRUCTIONPIECES" is 0 from "CONSTRUCTIONPIECES". An empty piece is
// in every text (0); in an empty text every letter of the piece is missing.
int editsWithin(std::string_view piece, std::string_view text);
// Whether `text` begins (ends) with `head` (`tail`): always for an empty
// one, never for one longer than the text
bool startsWith(std::string_view text, std::string_view head);
bool endsWith(std::string_view text, std::string_view tail);
// `text` kept on one line of a file: each carriage return and line feed a
// space
std::string oneLine(std::string text);
// The words typed into a search field, lower case
std::vector<std::string> typedWords(const std::string& typed);
// Whether `name` holds every one of them, in any case
bool holdsWords(const std::string& name, const std::vector<std::string>& words);
// One byte's case, as lowerAscii and upperAscii turn a text's: A to Z (a to
// z) only, every other byte as it is
char lowerAscii(char c);
char upperAscii(char c);

}  // namespace TextTools
}  // namespace SCMiner
