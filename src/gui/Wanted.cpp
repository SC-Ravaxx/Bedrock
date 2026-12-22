// What the shopping list and the contracts want: the parts and qualities
// looked for in a rock or a refinery order, and how they blink.
#include "GuiInternal.h"
#include "Lang.h"
#include "RockContents.h"

namespace SCMiner {

void MinerGUI::setContractsNow(std::vector<ContractNow> list) {
    contractsNow_ = std::move(list);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
    if (grind_) InvalidateRect(grind_, nullptr, TRUE);
}

void MinerGUI::tickContracts() {
    if (!grind_ || !grindVisible_) return;
    const auto now = std::chrono::steady_clock::now();
    if (now - contractsDrawn_ < std::chrono::seconds(15)) return;
    const long long utc = (long long)std::time(nullptr);
    for (const ContractNow& c : contractsNow_) {
        if (c.running || c.finishedAt < utc - 3 * 3600) continue;
        contractsDrawn_ = now;
        InvalidateRect(grind_, nullptr, FALSE);
        return;
    }
}

// A material name without the refinery's bracket, folded for comparing
static std::string bareMaterial(const std::string& name) {
    const size_t bracket = name.find(" (");
    return bracket == std::string::npos ? name : name.substr(0, bracket);
}

bool MinerGUI::wantedByCart(const std::string& mineral) const {
    if (cart_.empty() || mineral.empty()) return false;
    const std::string want = bareMaterial(mineral);
    for (const auto& line : cart_) {
        if (line.count <= 0 || line.blueprint < 0 || line.blueprint >= CRAFT_BLUEPRINT_COUNT) continue;
        const CraftBlueprint& bp = CRAFT_BLUEPRINTS[line.blueprint];
        for (int s = 0; s < bp.count; s++) {
            const CraftSlot& slot = CRAFT_SLOTS[bp.first + s];
            if (slot.material >= CRAFT_MATERIAL_COUNT) continue;
            const CraftMaterial& m = CRAFT_MATERIALS[slot.material];
            if (_stricmp(bareMaterial(m.name).c_str(), want.c_str()) == 0) return true;
            if (_stricmp(bareMaterial(m.locationName).c_str(), want.c_str()) == 0) return true;
        }
    }
    return false;
}

// How likely each of the eight bands is for a part of a rock: its roll a
// normal cut to least..most (rollLeast..rollMost, crafting/
// qualitydistribution), times the part's scale, put in the band it falls in
std::array<double, 8> MinerGUI::qualityOdds(const RockPart& part) {
    std::array<double, 8> odds{};
    const double mean = part.rollMean, spread = part.rollSpread > 0 ? part.rollSpread : 1.0;
    auto below = [&](double x) { return 0.5 * (1.0 + std::erf((x - mean) / (spread * std::sqrt(2.0)))); };
    const double least = part.rollLeast, most = part.rollMost;
    const double all = below(most) - below(least);
    if (all <= 0 || part.qualityScale <= 0) return odds;
    for (int b = 0; b < 8; b++) {
        const double from = (std::max)(QUALITY_BAND_EDGES[b] / (double)part.qualityScale, least);
        const double to = (std::min)((b < 7 ? QUALITY_BAND_EDGES[b + 1] : 1001) / (double)part.qualityScale, most);
        if (to > from) odds[(size_t)b] = (below(to) - below(from)) / all;
    }
    return odds;
}

// The quality a part of a rock comes in, as the Ore Finder says it: from the
// lowest band its roll reaches to the highest, and the ones it mostly comes
// out of. The roll is 501 and up, not 0 (crafting/qualitydistribution). The
// values are those of the ore's row for the rocks of that system (oreBandsIn:
// Beryl's own in Stanton and Pyro, Aslarite's in Nyx).
std::wstring MinerGUI::rockPartQuality(const RockPart& part, const std::string& system) {
    const OreBands* bands = oreBandsIn(part.ore, system);
    const int low = lowestQualityBand(part), top = topQualityBand(part.qualityScale);
    if (!bands) return top >= 7 ? tr(L"Any quality") : tr(L"Lower qualities only");
    auto value = [&](int b) { return std::to_wstring(bands->bands[b]); };
    if (low >= top) return tr(L"Quality ") + value(top);
    const std::array<double, 8> odds = qualityOdds(part);
    int first = low, second = -1;
    for (int b = low; b <= top; b++) {
        if (odds[(size_t)b] > odds[(size_t)first]) first = b;
    }
    for (int b = low; b <= top; b++) {
        if (b != first && (second < 0 || odds[(size_t)b] > odds[(size_t)second])) second = b;
    }
    // "264, rarely 553": two bands, one of them nearly always
    if (odds[(size_t)first] >= 0.85) {
        if (top - low == 1) return tr(L"Quality ") + value(first) + tr(L", rarely ") + value(second);
        return tr(L"Mostly ") + value(first) + L" \u00B7 " + value(low) + L"\u2013" + value(top);
    }
    const int a = (std::min)(first, second), b = (std::max)(first, second);
    return value(low) + L"\u2013" + value(top) + tr(L" \u00B7 Mostly ") + value(a) + tr(L" or ") + value(b);
}

std::string MinerGUI::oreFinderRockSystem(const std::string& filter, const std::string& playerSystem) {
    return filter == "ALL" ? playerSystem : filter;
}

int MinerGUI::cartQuality(const std::string& mineral) const {
    if (cart_.empty() || mineral.empty()) return 0;
    const std::string want = bareMaterial(mineral);
    // The least a recipe on the list takes it at: a part that meets it is
    // good for one of them at least, and a slot with no minimum takes any.
    // Not the strictest: a part that a recipe with no minimum takes must not
    // show as short ("min 900").
    int least = -1;
    for (const auto& line : cart_) {
        if (line.count <= 0 || line.blueprint < 0 || line.blueprint >= CRAFT_BLUEPRINT_COUNT) continue;
        const CraftBlueprint& bp = CRAFT_BLUEPRINTS[line.blueprint];
        for (int s = 0; s < bp.count; s++) {
            const CraftSlot& slot = CRAFT_SLOTS[bp.first + s];
            if (slot.material >= CRAFT_MATERIAL_COUNT) continue;
            const CraftMaterial& m = CRAFT_MATERIALS[slot.material];
            if (_stricmp(bareMaterial(m.name).c_str(), want.c_str()) == 0 ||
                _stricmp(bareMaterial(m.locationName).c_str(), want.c_str()) == 0) {
                const int need = slot.minQuality <= 1 ? 0 : (int)slot.minQuality;
                least = least < 0 ? need : (std::min)(least, need);
            }
        }
    }
    return (std::max)(0, least);
}

bool MinerGUI::anyPart(const std::string& name,
                       const std::function<bool(const std::string&)>& wanted) {
    size_t at = 0;
    while (at <= name.size()) {
        const size_t plus = name.find(" + ", at);
        const size_t end = (plus == std::string::npos) ? name.size() : plus;
        std::string part = name.substr(at, end - at);
        // "Iron x5" -> "Iron". The sign as UTF-8, the way the analyser
        // writes it.
        const size_t sign = part.rfind(" \xC3\x97");
        if (sign != std::string::npos) part = part.substr(0, sign);
        while (!part.empty() && part.back() == ' ') part.pop_back();
        // on a body the ground family is shown under both its names
        if (part == "Harvestable/Salvage") part = "Salvage";
        if (!part.empty() && wanted(part)) return true;
        if (plus == std::string::npos) break;
        at = end + 3;
    }
    return false;
}

bool MinerGUI::blinkFor(const AnalysisResult& result, bool* fromCart, bool* fromOrder) const {
    const bool cart = anyPart(result.name, [this](const std::string& n) { return wantedByCart(n); });
    const bool picked = anyPart(result.name, [this](const std::string& n) { return lookingForOre(n); });
    const bool order = !contractsNow_.empty() &&
                       anyPart(result.name, [this](const std::string& n) { return wantedByOrder(n); });
    if (fromCart) *fromCart = cart;
    if (fromOrder) *fromOrder = order;
    return cart || picked || order;
}

bool MinerGUI::wantedByOrder(const std::string& mineral) const {
    if (mineral.empty()) return false;
    const std::string want = bareMaterial(mineral);
    const bool roc = want == "ROC Deposit", hand = want == "FPS Minable";
    auto shipOre = [](const char* name) {
        for (const auto& m : MINERAL_SIGNATURES) {
            if (_stricmp(m.name.c_str(), name) == 0) return true;
        }
        return false;
    };
    // where the tables put this gem in such a deposit - anywhere, while the
    // place is not known
    auto gemHere = [&](const char* gem) {
        // ...and only a gem such a deposit has anywhere: an order's Yormandi
        // Eye is a creature's, and with no place known every ROC and hand
        // result would beat for it
        const MiningFamily family = roc ? MiningFamily::ROC : MiningFamily::FPS;
        if (std::none_of(ORE_LOCATIONS.begin(), ORE_LOCATIONS.end(), [&](const OreLocation& row) {
                return row.family == family && _stricmp(row.mineral, gem) == 0;
            })) {
            return false;
        }
        if (placeOre_.empty()) return true;
        std::string place;
        for (wchar_t ch : placeOre_) place += ch < 128 ? (char)ch : '?';
        for (const OreLocation& row : oresAt(place, roc ? MiningFamily::ROC : MiningFamily::FPS)) {
            if (_stricmp(row.mineral, gem) == 0) return true;
        }
        return false;
    };
    for (const ContractNow& now : contractsNow_) {
        if (!now.running || !now.contract) continue;
        for (int k = 0; k < now.contract->oreCount; k++) {
            const OrderOre& ore = ORDER_ORES[now.contract->oreFirst + k];
            if (_stricmp(ore.name, want.c_str()) == 0) return true;
            if ((roc || hand) && !shipOre(ore.name) && gemHere(ore.name)) return true;
        }
    }
    return false;
}

// "16 SCU Torite, 11 SCU Bexalite": what the gathering orders taken want
// brought, each order once; gems by the piece, "132 Beradom"
std::wstring MinerGUI::orderWords() const {
    std::wstring out;
    std::vector<const RepContract*> said;
    for (const ContractNow& now : contractsNow_) {
        if (!now.running || !now.contract || now.contract->oreCount == 0) continue;
        if (std::find(said.begin(), said.end(), now.contract) != said.end()) continue;
        said.push_back(now.contract);
        if (!out.empty()) out += L";  ";
        for (int k = 0; k < now.contract->oreCount; k++) {
            const OrderOre& ore = ORDER_ORES[now.contract->oreFirst + k];
            if (k) out += now.contract->oreChoice ? tr(L" or ") : L", ";
            out += std::to_wstring(ore.least);
            if (ore.most > ore.least) out += L"\u2013" + std::to_wstring(ore.most);
            out += ore.scu ? tr(L" SCU ") : L" ";
            out += toW(ore.name);
        }
    }
    return out;
}

std::wstring MinerGUI::contractMoment(const CraftSource& src) const {
    bool running = false;
    long long finished = 0;
    for (const ContractNow& c : contractsNow_) {
        if (!c.contract || std::strcmp(c.contract->title, src.title) != 0) continue;
        if (src.repFaction >= 0 && c.contract->faction >= 0 && c.contract->faction != src.repFaction) continue;
        if (c.running) running = true;
        else finished = (std::max)(finished, c.finishedAt);
    }
    if (running) return tr(L"Accepted");
    // Back once the outfit's own block on a contract just finished has run
    // out - the card's "AFTER FINISHING: blocked 45 min". Not the respawn
    // time: that is how long the board takes to make another, and no wait
    // for the player - in 4.10, 99 of 119 unblocked contracts were taken
    // again within three minutes; of those blocked for 45 minutes, none
    // before 93. The block is on the very contract finished: the same
    // mission at another place may be on the board all the while.
    const long long wait = (long long)src.cooldown * 60;
    if (finished <= 0 || wait <= 0) return L"";
    const long long left = finished + wait - (long long)std::time(nullptr);
    if (left > 45) return tr(L"Available in ~") + std::to_wstring((left + 59) / 60) + tr(L" min");
    if (left > -60) return tr(L"Available shortly");
    return L"";
}

bool MinerGUI::rockPartWanted(const RockPartRead& part) const {
    if (part.inert || part.ore.empty()) return false;
    if (lookingForOre(part.ore) || wantedByOrder(part.ore)) return true;
    if (!wantedByCart(part.ore)) return false;
    const int least = cartQuality(part.ore);
    return least <= 0 || part.quality >= least;
}

void MinerGUI::drawWantedBeat(Gdiplus::Graphics& g, const Gdiplus::RectF& behind, float radius) {
    if (pulseOn_) fillRoundRect(g, behind, radius, tint(COL_WANTED, 58));
    strokeRoundRect(g, behind, radius, pulseOn_ ? COL_WANTED : tint(COL_WANTED, 170), pulseOn_ ? scaleF(1.4f) : 1.0f);
}

bool MinerGUI::anyWantedResult() const {
    for (const auto& r : currentResults_) {
        // ...the same rows that are drawn undimmed - see resultsOutOfPlace_
        if ((r.inSelectedSystem || resultsOutOfPlace_) && blinkFor(r)) return true;
    }
    return false;
}

}  // namespace SCMiner
