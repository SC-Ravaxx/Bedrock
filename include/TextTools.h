// Small rules about plain text that more than one part of Bedrock goes by:
// how many letters two words are apart, for the readers that match what they
// read against the names the game has. Bytes only - nothing here knows UTF-8,
// a file or the game.
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace SCMiner {
namespace TextTools {

// The fewest letters put in, left out or changed that make `a` into `b`
// (Levenshtein): 3 for KITTEN and SITTING, the other's length against "".
int editDistance(std::string_view a, std::string_view b);

// The fewest edits that make `piece` out of some stretch of `text`, wherever
// in it: "TRUCTIONPIECES" is 0 from "CONSTRUCTIONPIECES". An empty piece is
// in every text (0); in an empty text every letter of the piece is missing.
int editsWithin(std::string_view piece, std::string_view text);

}  // namespace TextTools
}  // namespace SCMiner
