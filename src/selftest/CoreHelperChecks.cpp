// The self-test of the core's shared helpers: the small rules more than one
// file goes by (TextTools and the like), each pinned on a table of values
// with the cases where the copies it replaced were written differently.
#include "SelfTestSupport.h"
#include "FileTimes.h"
#include "TextTools.h"

namespace selftest_detail {

void checkCoreHelpers(bool& allPassed) {
    namespace Text = SCMiner::TextTools;
    // ---- blanks cut off, case, a line's fields ----
    {
        // two rules were in the copies: every blank std::isspace knows
        // (GameFiles, GamePlaces, WhereToBuy), and space, tab and carriage
        // return alone (BlueprintLibrary, ColourScheme)
        allPassed &= check(Text::trimmed(" \t\r\n\v\f Yela \f\v\n\r\t ") == "Yela" && Text::trimmed("a b") == "a b" &&
                               Text::trimmed(" \t ").empty() && Text::trimmed("").empty() &&
                               Text::trimmed("\xC2\xA0 x \xC2\xA0") == "\xC2\xA0 x \xC2\xA0",
                           "Text tools: trimmed takes every blank off both ends - line ends, form feed and vertical "
                           "tab too - and leaves a no-break space where it is");
        allPassed &= check(Text::trimmedLine(" \t\r key = 1 \r\t ") == "key = 1" &&
                               Text::trimmedLine("\n x \n") == "\n x \n" && Text::trimmedLine("\f x\v") == "\f x\v" &&
                               Text::trimmedLine("\r \t").empty() && Text::trimmedLine("").empty(),
                           "Text tools: trimmedLine takes space, tab and carriage return off a line's ends and "
                           "nothing else");
        // A-Z by arithmetic in two copies, std::tolower in six: the same
        // while the locale is C, and apart at the bytes of UTF-8 when it is not
        allPassed &= check(Text::lowerAscii("AZ az 09 @[\\]^_`{") == "az az 09 @[\\]^_`{" &&
                               Text::lowerAscii("\xC3\x84RGER \xC3\x9C") == "\xC3\x84rger \xC3\x9C" &&
                               Text::lowerAscii("").empty(),
                           "Text tools: lowerAscii turns A to Z and nothing else - not the marks beside them in the "
                           "table, not a byte of UTF-8");
        allPassed &= check(Text::sameAscii("Stanton", "sTANTON") && Text::sameAscii("", "") &&
                               !Text::sameAscii("Pyro", "Pyro ") && !Text::sameAscii("Nyx", "Nyy") &&
                               !Text::sameAscii("a[", "A{") && !Text::sameAscii("@", "`") &&
                               Text::sameAscii("\xC3\x84", "\xC3\x84") && !Text::sameAscii("\xC3\x84", "\xC3\xA4"),
                           "Text tools: sameAscii takes A-Z and a-z for the same letters and nothing else - not [ "
                           "for {, not a longer name, not an umlaut's two cases");
        // the loops this replaced were std::getline's: a table of lines
        // against one, where an empty last field is the case that tells
        using Fields = std::vector<std::string>;
        bool asGetline = true;
        for (const char* line : {"", "a", "a\tb", "a\t", "\t", "\t\t", "\ta", "a\t\tb", "a\t\t", "set\tx\ty\t5\t\t"}) {
            Fields f;
            std::stringstream ss(line);
            std::string part;
            while (std::getline(ss, part, '\t')) f.push_back(part);
            asGetline = asGetline && f == Text::split(line, '\t');
        }
        allPassed &= check(asGetline && Text::split("a\t\tb", '\t') == Fields{"a", "", "b"} &&
                               Text::split("a\t", '\t') == Fields{"a"} && Text::split("\t", '\t') == Fields{""} &&
                               Text::split("", '\t').empty() && Text::split("a,b", '\t') == Fields{"a,b"},
                           "Text tools: split gives a line's fields as a getline loop does - empty ones too, none "
                           "after a separator at the very end, none for an empty line");
    }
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
    // ---- a file's time ----
    {
        namespace fs = std::filesystem;
        namespace Times = SCMiner::FileTimes;
        std::error_code ec;
        const fs::path dir = fs::temp_directory_path(ec) / "bedrock_selftest_corehelpers";
        fs::remove_all(dir, ec);
        fs::create_directories(dir, ec);
        const fs::path file = dir / "written.txt";
        { std::ofstream(file) << "x"; }
        const long long now = (long long)std::time(nullptr);
        const long long at = Times::writtenAt(file);
        const auto fileTime = fs::last_write_time(file, ec);
        // the file clock's own count is not Unix time, and the copies went
        // three ways about it: clock_cast, to_sys, and 1601's seconds by hand
        bool byHand = true;
#ifdef _WIN32
        byHand = std::chrono::time_point_cast<std::chrono::seconds>(fileTime).time_since_epoch().count() -
                     11644473600LL == at;
#endif
        allPassed &= check(at > 0 && at >= now - 5 && at <= now + 5 && byHand &&
                               (long long)std::chrono::system_clock::to_time_t(Times::systemTimeOf(fileTime)) == at &&
                               Times::writtenAt(dir / "none.txt") == 0,
                           "File times: a file just written is dated now, in Unix seconds, by its system time and "
                           "by the count from 1601 alike - and one that is not there is 0");
        fs::remove_all(dir, ec);
    }
}

}  // namespace selftest_detail
