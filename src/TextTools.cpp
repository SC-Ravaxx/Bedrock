// The text rules of TextTools.h, each written once for every reader.
#include "TextTools.h"

#include <algorithm>
#include <cctype>
#include <random>
#include <sstream>

namespace SCMiner {
namespace TextTools {

namespace {

bool blank(char c) {
    return std::isspace(static_cast<unsigned char>(c)) != 0;
}

bool lineBlank(char c) {
    return c == ' ' || c == '\t' || c == '\r';
}

char lowerOf(char c) {
    return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c;
}

char upperOf(char c) {
    return c >= 'a' && c <= 'z' ? (char)(c - 32) : c;
}

}  // namespace

std::string trimmed(std::string_view text) {
    while (!text.empty() && blank(text.front())) text.remove_prefix(1);
    while (!text.empty() && blank(text.back())) text.remove_suffix(1);
    return std::string(text);
}

std::string trimmedLine(std::string_view text) {
    while (!text.empty() && lineBlank(text.front())) text.remove_prefix(1);
    while (!text.empty() && lineBlank(text.back())) text.remove_suffix(1);
    return std::string(text);
}

std::string lowerAscii(std::string text) {
    for (char& c : text) c = lowerOf(c);
    return text;
}

std::string upperAscii(std::string text) {
    for (char& c : text) c = upperOf(c);
    return text;
}

std::string recased(const std::string& s, bool upper) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); i++) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) {
            const std::string ascii(1, static_cast<char>(c));
            out += upper ? upperAscii(ascii) : lowerAscii(ascii);
        } else if (c == 0xC3 && i + 1 < s.size()) {
            unsigned char d = static_cast<unsigned char>(s[i + 1]);
            if (upper && d >= 0xA0 && d <= 0xBE && d != 0xB7) d = static_cast<unsigned char>(d - 0x20);
            if (!upper && d >= 0x80 && d <= 0x9E && d != 0x97) d = static_cast<unsigned char>(d + 0x20);
            out += static_cast<char>(c);
            out += static_cast<char>(d);
            i++;
        } else {
            out += static_cast<char>(c);
        }
    }
    return out;
}

bool sameAscii(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); i++) {
        if (lowerOf(a[i]) != lowerOf(b[i])) return false;
    }
    return true;
}

bool isLowerHex(std::string_view s) {
    if (s.empty()) return false;
    for (char c : s) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    }
    return true;
}

std::string randomHex(std::size_t digits) {
    static const char* const HEX = "0123456789abcdef";
    std::random_device random;
    std::string out;
    while (out.size() < digits) {
        const unsigned int value = random();
        for (int nibble = 0; nibble < 8 && out.size() < digits; nibble++) out += HEX[(value >> (nibble * 4)) & 15];
    }
    return out;
}

std::vector<std::string> split(std::string_view text, char sep) {
    std::vector<std::string> fields;
    for (size_t from = 0; from < text.size();) {
        const size_t at = text.find(sep, from);
        if (at == std::string_view::npos) {
            fields.emplace_back(text.substr(from));
            break;
        }
        fields.emplace_back(text.substr(from, at - from));
        from = at + 1;
    }
    return fields;
}

void appendUtf8(std::string& out, char32_t c) {
    if (c < 0x80) {
        out += (char)c;
    } else if (c < 0x800) {
        out += (char)(0xC0 | (c >> 6));
        out += (char)(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
        out += (char)(0xE0 | (c >> 12));
        out += (char)(0x80 | ((c >> 6) & 0x3F));
        out += (char)(0x80 | (c & 0x3F));
    } else {
        out += (char)(0xF0 | (c >> 18));
        out += (char)(0x80 | ((c >> 12) & 0x3F));
        out += (char)(0x80 | ((c >> 6) & 0x3F));
        out += (char)(0x80 | (c & 0x3F));
    }
}

long long countIn(const std::string& field, long long most) {
    try {
        size_t used = 0;
        const long long count = std::stoll(field, &used);
        return used == field.size() && count >= 0 && count <= most ? count : -1;
    } catch (...) {
        return -1;   // no figures, or more than a long long holds
    }
}

int editDistance(std::string_view a, std::string_view b) {
    std::vector<int> row(b.size() + 1);
    for (size_t j = 0; j <= b.size(); j++) row[j] = (int)j;
    for (size_t i = 1; i <= a.size(); i++) {
        int diagonal = row[0];
        row[0] = (int)i;
        for (size_t j = 1; j <= b.size(); j++) {
            const int above = row[j];
            row[j] = (std::min)({row[j] + 1, row[j - 1] + 1, diagonal + (a[i - 1] == b[j - 1] ? 0 : 1)});
            diagonal = above;
        }
    }
    return row[b.size()];
}

int editsWithin(std::string_view piece, std::string_view text) {
    // as editDistance, but the piece may begin anywhere in the text (the
    // first row stays 0) and end anywhere (the least of the last row)
    std::vector<int> row(text.size() + 1, 0);
    for (size_t i = 1; i <= piece.size(); i++) {
        int diagonal = row[0];
        row[0] = (int)i;
        for (size_t j = 1; j <= text.size(); j++) {
            const int above = row[j];
            row[j] = (std::min)({row[j] + 1, row[j - 1] + 1, diagonal + (piece[i - 1] == text[j - 1] ? 0 : 1)});
            diagonal = above;
        }
    }
    return *std::min_element(row.begin(), row.end());
}

bool startsWith(std::string_view text, std::string_view head) {
    return text.size() >= head.size() && text.compare(0, head.size(), head) == 0;
}

bool endsWith(std::string_view text, std::string_view tail) {
    return text.size() >= tail.size() && text.compare(text.size() - tail.size(), tail.size(), tail) == 0;
}

std::string oneLine(std::string text) {
    for (char& c : text) {
        if (c == '\n' || c == '\r') c = ' ';
    }
    return text;
}

std::vector<std::string> typedWords(const std::string& typed) {
    std::vector<std::string> words;
    std::istringstream in(lowerAscii(typed));
    for (std::string word; in >> word;) words.push_back(word);
    return words;
}

bool holdsWords(const std::string& name, const std::vector<std::string>& words) {
    const std::string lower = lowerAscii(name);
    return std::all_of(words.begin(), words.end(),
                       [&lower](const std::string& w) { return lower.find(w) != std::string::npos; });
}

char lowerAscii(char c) { return lowerOf(c); }

char upperAscii(char c) { return upperOf(c); }

}  // namespace TextTools
}  // namespace SCMiner
