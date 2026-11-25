// The text rules of TextTools.h, each written once for every reader.
#include "TextTools.h"

#include <algorithm>

namespace SCMiner {
namespace TextTools {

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

}  // namespace TextTools
}  // namespace SCMiner
