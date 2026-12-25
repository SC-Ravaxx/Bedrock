#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace SCMiner {

struct JsonValue;   // MiniJson.h

// A point in a system: where a place stands (NavPlaces.h), in metres with
// the star at the origin
struct NavPoint {
    std::string system;   // "Stanton", "Pyro", "Nyx"
    double x = 0, y = 0, z = 0;
};

// A place's point by any name the game log, GamePlaces or UEX give it:
// "HUR-L1", "HUR-L1 Green Glade Station", "PYR2 L4", "Area 18",
// "Pyro Gateway (Nyx)", "Stanton-Pyro Jump Point". `system` tells two
// gateways of one name apart, and a name that says its system ("(Nyx)")
// says it itself. False for a name that is no one point - a belt, a ring,
// open space - or that is not known.
bool navPoint(const std::string& name, const std::string& system, NavPoint& out);

// How far it is from one to the other, in metres: straight across within a
// system; into another, to the gateway leading there and on from the one
// arrived at. -1 where no gateway joins the two systems.
double travelMetres(const NavPoint& from, const NavPoint& to);

// A shop that sells an item, as UEX's community lists it (items_prices).
// The names are UEX's, and UEX names a laser head, a module or a gadget as
// the game does - as Bedrock does (MiningHardware.h).
struct ShopOffer {
    std::string item;        // "Helix II Mining Laser"
    std::string where;       // the place, as the terminal's name has it: "ARC-L1", "Area 18", "Pyro Gateway"
    std::string shop;        // ...and the shop there: "Refinery Shop", "Dumper's Depot"
    std::string system;      // "Stanton"
    double price = 0;        // what it asks, aUEC
    long long reported = 0;  // when that was reported, Unix seconds
    int category = 0;        // UEX's id of the item's category; 0 where the row names none
    bool located = false;    // whether `at` is known
    NavPoint at;
};

// Shops by item: UEX's items_prices (the gear's, one answer per category),
// items_prices_all and vehicles_purchases_prices_all, read into one list
class UexShops {
public:
    // Reads UEX's terminals list: where each terminal is, for the rows of
    // items_prices_all and the ship prices, which name theirs by id only
    bool readTerminals(const std::string& json, std::string& why);
    // Reads one answer, {"status":"ok","data":[...]}, and adds its rows. A
    // row without a price is left out; of one item at one terminal twice,
    // the newer report is kept. `nameOf`: a row's item, item_name where none.
    bool read(const std::string& json, std::string& why,
              const std::function<std::string(const JsonValue&)>& nameOf = {});
    // ...an item's shops, by its name; empty where UEX lists none
    const std::vector<ShopOffer>& offersFor(const std::string& item) const;
    const std::map<std::string, std::vector<ShopOffer>>& items() const { return byItem_; }
    bool empty() const { return byItem_.empty(); }
    size_t itemCount() const { return byItem_.size(); }

    // "Refinery Shop - ARC-L1" -> "Refinery Shop" and "ARC-L1"; the place is
    // what follows the last " - " ("Tammany and Sons - Metro Center -
    // Lorville": Lorville), less its system in brackets ("Pyro Gateway (Nyx)")
    static void splitTerminal(const std::string& terminal, const std::string& system, std::string& shop,
                              std::string& where);

private:
    // Where a terminal is: its system, and its station, city, outpost, orbit,
    // moon and planet as far as UEX names them
    struct Spot {
        std::string system;
        std::vector<std::string> names;
    };
    static Spot spotOf(const JsonValue& row);
    std::map<std::string, std::vector<ShopOffer>> byItem_;
    std::map<int, Spot> terminals_;   // by UEX's id
};

// A shop in a list of an item's shops, seen from where the player is
struct ShopInOrder {
    ShopOffer offer;
    bool home = false;     // in the player's system
    double metres = -1;    // how far from the player; -1 where that is not known
};

// The order an item's shops are listed in: nearest first from where the
// player is (NavPlaces), whatever the system - into another by the way
// through the gateway -, and those that cannot be measured after them.
// Where the player is not at a place with a point (open space, nothing in
// the log yet), the player's system (where known) first and then by price.
// Of two as far as each other to a tenth of a Gm - as a distance is shown
// -, the cheaper first.
std::vector<ShopInOrder> nearestFirst(const std::vector<ShopOffer>& offers, const std::string& system,
                                      const std::string& place);

// ...one per place, as the Gear page lists them: the first of each place in
// that order - the nearest, and of one place's shops the cheaper
std::vector<ShopInOrder> onePerPlace(const std::vector<ShopInOrder>& shops);

// A shop's place by the name a list gives it: a gateway with the system it
// stands in, as UEX names it - Pyro and Nyx each have a Stanton Gateway
std::string shopPlace(const ShopOffer& offer);

// How far, as a list shows it: "28.0 Gm"; "" where that is not known
std::string gigametres(double metres);

// The line under an item: its nearest places and how far each is, as many
// as `fits` lets through, and then how many more there are - "Orbituary
// 28.0 Gm  ·  Stanton Gateway (Pyro) 47.8 Gm  ·  11 more"; where nothing
// is measured, the places alone. The nearest at least, however narrow;
// `named`: how many it names. "" for no shops.
std::string shopLine(const std::vector<ShopInOrder>& shops, const std::function<bool(const std::string&)>& fits,
                     size_t* named = nullptr);

}  // namespace SCMiner
