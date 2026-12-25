// The Shops page's catalogue (ShopSearch.h): UEX's lists joined into one, the
// craftable-only items of Bedrock's blueprints added, searched and ordered.
#include "ShopSearch.h"

#include "CraftingData.h"
#include "Lang.h"
#include "MiniJson.h"
#include "TextTools.h"
#include "UexPrices.h"
#include "UexVehicles.h"

#include <algorithm>
#include <map>
#include <set>
#include <string_view>

namespace SCMiner {

namespace {

struct Category {
    std::string name, section;
};

bool readCategories(const std::string& json, std::map<int, Category>& out, std::string& why) {
    JsonValue answer;
    if (!parseJson(json, answer, why)) {
        why = englishNote(TR_NOOP("Category list unreadable: {0}"), {why});
        return false;
    }
    const JsonValue* data = uexRows(answer, why);
    if (!data) return false;
    for (const JsonValue& row : data->items) {
        out[(int)row.numberOr("id")] = {row.textOr("name"), row.textOr("section")};
    }
    return true;
}

// UEX's category sections that are parts of a ship
bool shipPartSection(const std::string& section) {
    for (const char* part : {"Vehicle Weapons", "Systems", "Avionics", "Utility", "Propulsion", "Module", "Liveries"}) {
        if (section == part) return true;
    }
    return false;
}

// UEX files the mining gadgets (category 28, "Gadgets") under "Utility", but
// they are carried by hand and set on a rock
bool handCarried(int categoryId) { return categoryId == 28; }

ShopSegment segmentOf(int categoryId, const Category& category) {
    return !handCarried(categoryId) && shipPartSection(category.section) ? ShopSegment::ShipParts
                                                                        : ShopSegment::Personal;
}

// The UEX category each of Bedrock's blueprint types is filed under (ids of
// its categories list of 25 December 2026); scraper modules are its "Scraper
// Beams", an ore pod its Utility "Container". 0 for a type not listed here.
int categoryOfType(std::string_view type) {
    static const std::pair<std::string_view, int> IDS[] = {
        {"FPS Weapon", 18},      {"Weapon Attachment", 17}, {"Helmet (Armor)", 3},    {"Torso (Armor)", 5},
        {"Arms (Armor)", 1},     {"Legs (Armor)", 4},       {"Backpack (Armor)", 2},  {"Undersuit (Armor)", 24},
        {"Jacket", 11},          {"Shirt", 14},             {"Shoes", 8},             {"Trousers", 13},
        {"Cooler", 19},          {"Power Plant", 21},       {"Quantum Drive", 22},    {"Radar", 83},
        {"Shield", 23},          {"Weapon Gun", 32},        {"Mining Laser", 29},     {"Mining Modifier", 30},
        {"Gadget", 28},          {"Tractor Beam", 67},      {"Salvage Modifier", 31}, {"Fuel Nozzle", 27},
        {"Container", 64},       {"Misc", 61}};
    for (const auto& [name, id] : IDS) {
        if (name == type) return id;
    }
    return 0;
}

// A sold item as UEX's category of its rows has it
void fileUnder(ShopEntry& entry, int categoryId, const std::map<int, Category>& categories) {
    const auto category = categories.find(categoryId);
    if (category == categories.end()) return;
    entry.category = category->second.name;
    entry.segment = segmentOf(categoryId, category->second);
}

// Bedrock's blueprints by their names in lower case: the game's and UEX's
// differ in case ("P4-AR Magazine (40 cap)", UEX "(40 Cap)")
std::map<std::string, const CraftBlueprint*> blueprintsByName() {
    std::map<std::string, const CraftBlueprint*> out;
    for (int i = 0; i < CRAFT_BLUEPRINT_COUNT; i++) {
        out.emplace(TextTools::lowerAscii(CRAFT_BLUEPRINTS[i].name), &CRAFT_BLUEPRINTS[i]);
    }
    return out;
}

// Letters, not bytes: the bytes that begin one in UTF-8
size_t lettersIn(const std::string& text) {
    return (size_t)std::count_if(text.begin(), text.end(), [](char c) { return (c & 0xC0) != 0x80; });
}

// Those a shop sells first, then the shorter name - the plain item before its
// variants -, then by name
bool listedBefore(const ShopEntry& a, const ShopEntry& b) {
    if (a.offers.empty() != b.offers.empty()) return b.offers.empty();
    const size_t aLetters = lettersIn(a.name), bLetters = lettersIn(b.name);
    return aLetters != bLetters ? aLetters < bLetters : a.name < b.name;
}

}  // namespace

bool ShopCatalogue::read(const Lists& lists, std::string& why) {
    entries_.clear();
    std::map<int, Category> categories;
    UexShops items, ships;
    if (!readCategories(lists.categories, categories, why) || !items.readTerminals(lists.terminals, why) ||
        !ships.readTerminals(lists.terminals, why) || !items.read(lists.items, why)) {
        return false;
    }
    // ships by their full names ("Drake Golem"), as far as UEX's vehicle list has them
    std::map<int, std::string> fullNames;
    std::vector<UexVehicle> vehicles;
    std::string unread;
    if (!lists.vehicles.empty() && readUexVehicles(lists.vehicles, vehicles, unread)) {
        for (const UexVehicle& v : vehicles) fullNames[v.id] = v.fullName;
    }
    const auto shipName = [&fullNames](const JsonValue& row) {
        const auto full = fullNames.find((int)row.numberOr("id_vehicle"));
        return full != fullNames.end() && !full->second.empty() ? full->second : row.textOr("vehicle_name");
    };
    if (!ships.read(lists.shipPrices, why, shipName)) return false;

    const auto blueprints = blueprintsByName();
    std::set<std::string> sold;
    for (const auto& [name, offers] : items.items()) {
        ShopEntry entry{name};
        fileUnder(entry, offers.front().category, categories);
        entry.offers = offers;
        sold.insert(TextTools::lowerAscii(name));
        entries_.push_back(std::move(entry));
    }
    for (const auto& [name, offers] : ships.items()) {
        ShopEntry entry{name};
        entry.segment = ShopSegment::Ships;
        entry.offers = offers;
        entries_.push_back(std::move(entry));
    }
    for (ShopEntry& entry : entries_) {
        const auto found = blueprints.find(TextTools::lowerAscii(entry.name));
        if (found != blueprints.end()) entry.blueprint = (int)(found->second - CRAFT_BLUEPRINTS);
    }
    for (const auto& [lower, blueprint] : blueprints) {
        if (sold.count(lower)) continue;
        ShopEntry entry{blueprint->name};
        // under UEX's category of that type, else the type's own name
        entry.category = CRAFT_TYPES[blueprint->type];
        fileUnder(entry, categoryOfType(CRAFT_TYPES[blueprint->type]), categories);
        entry.blueprint = (int)(blueprint - CRAFT_BLUEPRINTS);
        entries_.push_back(std::move(entry));
    }
    std::sort(entries_.begin(), entries_.end(), listedBefore);
    return true;
}

std::vector<const ShopEntry*> shopSearch(const ShopCatalogue& catalogue, const std::string& typed,
                                         ShopSegment segment) {
    const std::vector<std::string> words = TextTools::typedWords(typed);
    std::vector<const ShopEntry*> out;
    for (const ShopEntry& entry : catalogue.entries()) {
        if ((segment == ShopSegment::All || entry.segment == segment) && TextTools::holdsWords(entry.name, words)) {
            out.push_back(&entry);
        }
    }
    return out;
}

bool shopListsDue(bool opened, bool asked, bool failed, std::chrono::steady_clock::duration since,
                  std::chrono::minutes retry) {
    if (!opened) return false;
    if (!asked) return true;
    return since >= (failed ? retry : std::chrono::minutes(std::chrono::hours(SHOPS_PAGE_HOURS)));
}

}  // namespace SCMiner
