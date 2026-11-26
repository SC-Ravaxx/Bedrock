// Version numbers compared, "2.10.1" against "2.9.0": the one rule Bedrock's
// updater and the plugin list both go by. Not what makes a version usable -
// the updater's manifest and the plugin list each keep their own test of that.
#pragma once

#include <algorithm>
#include <string>
#include <vector>

namespace SCMiner {
namespace Versions {

// Whether `version` is older than `than`. The parts are numbers, read from the
// left; reading stops at the first character that is neither a figure nor a
// dot, and the part it cuts still counts ("4.9.5-beta" is 4.9.5). A part not
// there counts as 0, so "3.0" and "3.0.0" are the same version.
inline bool older(const std::string& version, const std::string& than) {
    auto parts = [](const std::string& v) {
        std::vector<int> out;
        int n = 0;
        bool any = false;
        for (char c : v) {
            if (c >= '0' && c <= '9') {
                n = n * 10 + (c - '0');
                any = true;
            } else if (c == '.') {
                out.push_back(any ? n : 0);
                n = 0;
                any = false;
            } else {
                break;
            }
        }
        out.push_back(any ? n : 0);
        return out;
    };
    const std::vector<int> a = parts(version), b = parts(than);
    for (size_t i = 0; i < (std::max)(a.size(), b.size()); i++) {
        const int x = i < a.size() ? a[i] : 0, y = i < b.size() ? b[i] : 0;
        if (x != y) return x < y;
    }
    return false;
}

}  // namespace Versions
}  // namespace SCMiner
