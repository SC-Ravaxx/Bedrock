// The game log's line basics of GameLogLine.h: the calendar arithmetic, the
// header's version and the whole lines read off the log, written once for
// every reader of the log.
#include "GameLogLine.h"

#include "TextTools.h"

#include <cctype>
#include <cstdlib>
#include <fstream>
#include <iterator>

namespace SCMiner {
namespace GameLogLine {

std::int64_t daysFromCivil(int y, unsigned m, unsigned d) {
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (std::int64_t)era * 146097 + (std::int64_t)doe - 719468;
}

long long stampSeconds(std::string_view stamp) {
    if (stamp.size() < 19 || stamp[4] != '-' || stamp[7] != '-' || stamp[10] != 'T' || stamp[13] != ':' ||
        stamp[16] != ':') {
        return -1;
    }
    auto num = [&](size_t at, size_t n) {
        int v = 0;
        for (size_t i = at; i < at + n; i++) {
            if (stamp[i] < '0' || stamp[i] > '9') return -1;
            v = v * 10 + (stamp[i] - '0');
        }
        return v;
    };
    const int y = num(0, 4), mo = num(5, 2), d = num(8, 2), h = num(11, 2), mi = num(14, 2), s = num(17, 2);
    if (y < 0 || mo < 1 || mo > 12 || d < 1 || h < 0 || mi < 0 || s < 0) return -1;
    return daysFromCivil(y, (unsigned)mo, (unsigned)d) * 86400 + h * 3600 + mi * 60 + s;
}

std::string_view stampIn(std::string_view line) {
    if (line.size() < 25 || line[0] != '<' || line[11] != 'T') return {};
    return line.substr(1, 23);
}

int versionIn(std::string_view line, std::string* env) {
    const size_t v = line.find("sc-alpha-");
    if (v == std::string_view::npos) return 0;
    // the figures after it, up to the next '-': three or four in every build
    // so far, and a run of more than six is no version
    size_t i = v + 9;
    std::string digits;
    while (i < line.size() && digits.size() < 6 && line[i] >= '0' && line[i] <= '9') digits += line[i++];
    if (digits.size() < 3 || i >= line.size() || line[i] != '-') return 0;
    // the first is the major version; of the rest, two for the minor where
    // three or more stand ("4100" is 4.10.0) and one where two do ("490")
    const std::string rest = digits.substr(1);
    const int minor = rest.size() >= 3 ? std::atoi(rest.substr(0, 2).c_str()) : rest[0] - '0';
    const int patch = rest.size() >= 3 ? rest[2] - '0' : rest[1] - '0';
    const int version = (digits[0] - '0') * 10000 + minor * 100 + patch;
    // ...and whose servers: the word in front of "-sc-alpha-"
    if (version > 0 && env && v > 0 && line[v - 1] == '-') {
        size_t b = v - 1;
        while (b > 0 && std::isalnum((unsigned char)line[b - 1])) b--;
        *env = TextTools::lowerAscii(std::string(line.substr(b, v - 1 - b)));
    }
    return version;
}

std::string versionText(int version) {
    return std::to_string(version / 10000) + "." + std::to_string(version / 100 % 100) + "." +
           std::to_string(version % 100);
}

bool wholeLinesFrom(const std::filesystem::path& file, std::uintmax_t from, std::string& lines) {
    lines.clear();
    std::ifstream in(file, std::ios::binary);
    if (!in.is_open()) return false;
    in.seekg(static_cast<std::streamoff>(from));
    lines.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    const size_t last = lines.rfind('\n');
    lines.resize(last == std::string::npos ? 0 : last + 1);
    return true;
}

}  // namespace GameLogLine
}  // namespace SCMiner
