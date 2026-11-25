// Which ship an entitlement is, off the game's log (ShipBook.h): a ship asked
// for, spawned, and named by its id; the ships' names as the game's texts
// have them, and the older logs read for them. Not here: the claim's money.
#include "ShipBook.h"

#include "TextTools.h"
#include "WalletLogDetail.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>

namespace SCMiner {

using namespace wallet_detail;

std::string entitlementOf(std::string_view line) {
    const std::string_view key = "entitlement:uuid:";
    const size_t at = line.find(key);
    if (at == std::string_view::npos) return std::string();
    const size_t from = at + key.size();
    size_t to = from;
    while (to < line.size() && (std::isxdigit((unsigned char)line[to]) || line[to] == '-')) to++;
    return to - from == 36 ? TextTools::lowerAscii(std::string(line.substr(from, to - from))) : std::string();
}

bool ShipBook::learn(const std::string& entitlement, const std::string& shipClass) {
    if (entitlement.empty() || shipClass.empty()) return false;
    std::string& known = ships_[entitlement];
    if (known == shipClass) return false;
    known = shipClass;
    return true;
}

std::string ShipBook::classOf(const std::string& entitlement) const {
    const auto found = ships_.find(entitlement);
    return found != ships_.end() ? found->second : std::string();
}

bool ShipBook::line(std::string_view text) {
    const bool claim = text.find("<Claim request sent>") != std::string_view::npos;
    if (claim || text.find("<Deliver request sent>") != std::string_view::npos) {
        Pending p;
        p.entitlement = entitlementOf(text);
        p.ms = stampOf(text);
        if (p.entitlement.empty() || p.ms < 0) return false;
        if (claim) claiming_ = p.entitlement;
        asked_.push_back(p);
        if (asked_.size() > 8) asked_.erase(asked_.begin());
        return false;
    }
    if (text.find("SetVehicleSpawningInformations - VehicleEntityId: [") != std::string_view::npos) {
        // the ship asked for last, a few seconds before - a claimed one comes
        // at once, or is delivered later with a line of its own
        const long long ms = stampOf(text);
        const std::string id = field(text, "VehicleEntityId: [");
        if (ms < 0 || id.size() < 6) return false;
        for (auto p = asked_.rbegin(); p != asked_.rend(); ++p) {
            if (ms - p->ms < 0 || ms - p->ms > 30000) continue;
            spawned_[id] = p->entitlement;
            if (spawned_.size() > 16) spawned_.erase(spawned_.begin());
            asked_.erase(std::next(p).base());
            break;
        }
        return false;
    }
    // a spawned ship's class, the first line that names it with its id
    for (auto s = spawned_.begin(); s != spawned_.end(); ++s) {
        const std::string tail = "_" + s->first;
        size_t at = text.find(tail);
        while (at != std::string_view::npos) {
            const size_t end = at + tail.size();
            if (end >= text.size() || !std::isdigit((unsigned char)text[end])) break;
            at = text.find(tail, end);
        }
        if (at == std::string_view::npos) continue;
        size_t from = at;
        while (from > 0 && (std::isalnum((unsigned char)text[from - 1]) || text[from - 1] == '_')) from--;
        const std::string cls(text.substr(from, at - from));
        // a maker's three to five capitals first: "ANVL_", "RSI_"
        size_t caps = 0;
        while (caps < cls.size() && std::isupper((unsigned char)cls[caps])) caps++;
        if (caps < 3 || caps > 5 || caps >= cls.size() || cls[caps] != '_') continue;
        const std::string entitlement = s->second;
        spawned_.erase(s);
        return learn(entitlement, cls);
    }
    return false;
}

std::string shipName(const std::string& shipClass, const std::map<std::string, std::string>& vehicleNames) {
    // ships the texts name under another key (5.0 PTU, Nov 2026)
    static const struct {
        const char* cls;
        const char* key;
        const char* name;
    } OTHER[] = {
        {"anvl_c8r_pisces", "anvl_c8r_pisces_rescue", "Anvil C8R Pisces Rescue"},
        {"argo_mpuv_1t", "argo_mpuv_tractor", "Argo MPUV Tractor"},
        {"crus_spirit_c1", "crus_c1_spirit", "Crusader C1 Spirit"},
        {"gama_railen", "xian_railen", "Gatac Railen"},
        {"rsi_constellation_mk5_centaurus", "rsi_constellation_mk5_andromeda", "RSI Constellation Mk V Centaurus"},
    };
    const std::string cls = TextTools::lowerAscii(shipClass);
    const auto found = vehicleNames.find(cls);
    if (found != vehicleNames.end()) return found->second;
    for (const auto& o : OTHER) {
        if (cls != o.cls) continue;
        const auto there = vehicleNames.find(o.key);
        return there != vehicleNames.end() ? there->second : o.name;
    }
    std::string name = shipClass;
    const size_t maker = name.find('_');
    if (maker != std::string::npos) name.erase(0, maker + 1);
    std::replace(name.begin(), name.end(), '_', ' ');
    return name;
}

std::vector<std::pair<std::string, std::string>> shipsIn(const std::vector<std::filesystem::path>& logs,
                                                         const std::atomic<bool>* stop) {
    std::vector<std::pair<std::string, std::string>> out;
    for (const std::filesystem::path& log : logs) {
        if (stop && stop->load()) break;
        ShipBook book;
        std::ifstream in(log, std::ios::binary);
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            book.line(line);
            if (stop && stop->load()) return out;
        }
        for (const auto& [entitlement, cls] : book.ships()) out.emplace_back(entitlement, cls);
    }
    return out;
}

}  // namespace SCMiner
