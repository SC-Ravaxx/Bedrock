// Star Citizen's global.ini, line by line: a pack's, the game's own, Bedrock's.
#include "LanguageFile.h"

#include "TextTools.h"

namespace SCMiner {
namespace LanguageFile {

size_t afterBom(std::string_view file) { return file.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0; }

bool nextLine(std::string_view file, size_t& at, Line& line) {
    if (at >= file.size()) return false;
    const size_t lf = file.find('\n', at);
    const size_t next = lf == std::string_view::npos ? file.size() : lf + 1;
    size_t last = lf == std::string_view::npos ? next : lf;
    if (last < next && last > at && file[last - 1] == '\r') last--;
    line.text = file.substr(at, last - at);
    line.end = file.substr(last, next - last);
    const size_t eq = line.text.find('=');
    const bool keyed = eq != std::string_view::npos && eq > 0;
    line.key = keyed ? line.text.substr(0, eq) : std::string_view();
    line.value = keyed ? line.text.substr(eq + 1) : std::string_view();
    at = next;
    return true;
}

std::string bareKey(std::string_view key) {
    std::string k = TextTools::lowerAscii(std::string(key));
    if (k.size() > 2 && k.compare(k.size() - 2, 2, ",p") == 0) k.resize(k.size() - 2);
    return k;
}

std::string trimmed(std::string s) {
    for (;;) {
        if (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.erase(0, 1);
        else if (s.compare(0, 2, "\xC2\xA0") == 0) s.erase(0, 2);
        else if (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
        else if (s.size() >= 2 && s.compare(s.size() - 2, 2, "\xC2\xA0") == 0) s.resize(s.size() - 2);
        else return s;
    }
}

std::string withoutMarkup(std::string s) {
    for (;;) {
        const size_t a = s.find('<');
        if (a == std::string::npos) return s;
        const size_t b = s.find('>', a);
        if (b == std::string::npos) return s;
        s.erase(a, b - a + 1);
    }
}

}  // namespace LanguageFile
}  // namespace SCMiner
