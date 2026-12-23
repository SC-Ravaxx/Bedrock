#pragma once
#include <string>
#include <string_view>

// A global.ini of Star Citizen, line by line: the texts of one language,
// "key=value" in UTF-8, mostly behind a BOM - the game's own out of Data.p4k,
// a language pack's, or the one Bedrock writes (GameTexts.h).
namespace SCMiner {
namespace LanguageFile {

// One line, and how it ends: CR-LF, LF, or nothing at the end of the file. A
// comment or an empty line has no key.
struct Line {
    std::string_view text;   // without its end
    std::string_view end;
    std::string_view key, value;
};

// Where the first line begins: the BOM belongs to the file, not to its key
size_t afterBom(std::string_view file);

// The line at `at`, which goes on to the next one; false at the file's end
bool nextLine(std::string_view file, size_t& at, Line& line);

// A key as the game compares it: "Foxwell_..._Desc,P" and "foxwell_..._desc"
// are one
std::string bareKey(std::string_view key);

// Spaces round a value gone, the no-break one too: "Class:" and a U+00A0
// before "Competition" is how the QuikCool's description has it
std::string trimmed(std::string value);

// Every "<...>" taken out: the HUD's markup, "<EM4>[BP]</EM4>"
std::string withoutMarkup(std::string value);

}  // namespace LanguageFile
}  // namespace SCMiner
