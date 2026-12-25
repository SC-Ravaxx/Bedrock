// The rail's order as the player arranges it (RailOrder.h): arranged,
// moved, merged into what was saved, and the line in region_config.txt.
#include "RailOrder.h"

#include <algorithm>
#include <set>
#include <sstream>

namespace SCMiner {
namespace RailOrder {

std::vector<std::string> arranged(const std::vector<std::string>& present, const std::vector<std::string>& saved) {
    std::vector<std::string> out;
    const std::set<std::string> here(present.begin(), present.end());
    std::set<std::string> taken;
    for (const std::string& key : saved) {
        if (here.count(key) && taken.insert(key).second) out.push_back(key);
    }
    for (const std::string& key : present) {
        if (taken.insert(key).second) out.push_back(key);
    }
    return out;
}

std::vector<std::string> moved(const std::vector<std::string>& list, const std::string& key, int to) {
    std::vector<std::string> out;
    for (const std::string& k : list) {
        if (k != key) out.push_back(k);
    }
    if (out.size() == list.size()) return list;   // (not in it)
    to = std::clamp(to, 0, (int)out.size());
    out.insert(out.begin() + to, key);
    return out;
}

std::vector<std::string> merged(const std::vector<std::string>& saved, const std::vector<std::string>& group) {
    const std::set<std::string> in(group.begin(), group.end());
    std::vector<std::string> out;
    bool placed = false;
    for (const std::string& key : saved) {
        if (!in.count(key)) {
            out.push_back(key);
            continue;
        }
        // the group's first place in the saved order takes the whole group
        if (!placed) {
            for (const std::string& g : group) out.push_back(g);
            placed = true;
        }
    }
    if (!placed) {
        for (const std::string& g : group) out.push_back(g);
    }
    return out;
}

std::vector<std::string> added(const std::vector<std::string>& saved, const std::string& key, const std::string& after) {
    if (std::find(saved.begin(), saved.end(), key) != saved.end()) return saved;
    const auto at = std::find(saved.begin(), saved.end(), after);
    if (at == saved.end()) return saved;
    std::vector<std::string> out(saved.begin(), at + 1);
    out.push_back(key);
    out.insert(out.end(), at + 1, saved.end());
    return out;
}

std::vector<std::string> upToDate(const std::vector<std::string>& saved) {
    // Missions under Blueprints, Shops under Gear
    return added(added(saved, "missions", "blueprints"), "shops", "gear");
}

std::string text(const std::vector<std::string>& order) {
    std::string out;
    for (const std::string& key : order) out += (out.empty() ? "" : ",") + key;
    return out;
}

std::vector<std::string> parse(const std::string& text) {
    std::vector<std::string> out;
    std::stringstream in(text);
    std::string key;
    while (std::getline(in, key, ',')) {
        while (!key.empty() && (key.back() == '\r' || key.back() == ' ')) key.pop_back();
        while (!key.empty() && key.front() == ' ') key.erase(key.begin());
        if (!key.empty() && key.size() <= 80) out.push_back(key);
    }
    return out;
}

}  // namespace RailOrder
}  // namespace SCMiner
