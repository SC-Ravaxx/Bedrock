// The self-test of the core's shared helpers: the small rules more than one
// file goes by (TextTools and the like), each pinned on a table of values
// with the cases where the copies it replaced were written differently.
#include "SelfTestSupport.h"
#include "TextTools.h"

namespace selftest_detail {

void checkCoreHelpers(bool& allPassed) {
    namespace Text = SCMiner::TextTools;
    // ---- how far two words are apart ----
    {
        // one rolling row in three readers, two rows swapped in two more:
        // the same counts, and the ends are where they could have differed
        allPassed &= check(Text::editDistance("KITTEN", "SITTING") == 3 && Text::editDistance("SITTING", "KITTEN") == 3 &&
                               Text::editDistance("JCE", "ICE") == 1 && Text::editDistance("FLAW", "LAWN") == 2 &&
                               Text::editDistance("IRON", "IRON") == 0 && Text::editDistance("", "ABC") == 3 &&
                               Text::editDistance("ABC", "") == 3 && Text::editDistance("", "") == 0,
                           "Text tools: KITTEN is three edits from SITTING either way round, JCE one from ICE, and "
                           "an empty word as many as the other has letters");
        allPassed &= check(Text::editsWithin("TRUCTIONPIECES", "CONSTRUCTIONPIECES") == 0 &&
                               Text::editsWithin("MININGMODULES", "XXMINIGMODULESYY") == 1 &&
                               Text::editsWithin("ABC", "XBCX") == 1 && Text::editsWithin("ABC", "ABC") == 0 &&
                               Text::editsWithin("", "ABC") == 0 && Text::editsWithin("ABC", "") == 3 &&
                               Text::editsWithin("", "") == 0,
                           "Text tools: a word is no edit from a text it stands in, one from MINIGMODULES inside a "
                           "longer line, and every letter of it from an empty text");
    }
}

}  // namespace selftest_detail
