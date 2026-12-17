import json, io, sys, collections, datetime
# Generates include/MiningLocations.h from scmdb's mining_data JSON (game data extract)
# and, given a third file, a planet whose rocks spawn by the ground under them:
#   python gen_locations.py <mining_data-<version>.json> <out.h> [<planet ground .json>]
# The ground file (Nyx I, 5.0) holds what was worked out from the planet's
# ground map (nyx1_geo_soil_type.dds) and its rock distributions (nyx1.ale):
# planet, system, label (game build), grounds {ore: [soil or rock sets]},
# planet_share {ore: 0..1}, places [{name, kind, region, travel, near {ore:
# 0..1}, wide {ore: 0..1}}] - travel: a quantum target (its nav point shows on
# the starmap), near: the ship rocks within 5 km, wide: within 20 km. Where the
# planet's gems spawn in its caves, also caves {count, family {gem: FPS|ROC},
# planet_share {gem: 0..1}} and, on a quantum target, cave_km: to the nearest
# cave. Its ship rocks that spawn by tag, on no ground: loose {ore: [tag sets]}.
src = sys.argv[1]; out = sys.argv[2]
ground_src = sys.argv[3] if len(sys.argv) > 3 else None
d = json.load(io.open(src, encoding="utf-8"))
comps = d["compositions"]
FAMILY = {"SpaceShip_Mineables": "Ship", "SpaceShip_Mineables_Rare": "Ship",
          "GroundVehicle_Mineables": "ROC", "FPS_Mineables": "FPS"}
NOTES = {  # place lists as scmdb shows them; not in the game data itself
    "Lagrange A": "HUR-L1, HUR-L4", "Lagrange B": "ARC-L5, CRU-L4, MIC-L3",
    "Lagrange C": "HUR-L5, MIC-L1, MIC-L2, MIC-L5, CRU-L3", "Lagrange D": "ARC-L3, CRU-L5, MIC-L4",
    "Lagrange E": "CRU-L1, CRU-L2, HUR-L3", "Lagrange F": "HUR-L2, ARC-L1, ARC-L2, ARC-L4",
    "Aaron Halo": "all Mining Base locations", "Pyro Deep Space Asteroids": "all Cluster, RAB and RMB locations",
}
def base(name): return name.split(" (")[0]
# Curation, mirrored from scmdb's Resource Guide: presets that exist in
# the game files but have no place a player could find by that name are left
# out - the Pyro "warm"/"cool" belt recipes, the Akiro cluster, the Stanton
# asteroid-cluster yield variants, the duplicate Lagrange recipes, the salvage
# specials. A preset is only worth listing where the map has a name for it.
HIDDEN = {"Akiro Cluster", "Pyro Belt (Cool 1)", "Pyro Belt (Cool 2)", "Pyro Belt (Warm 1)",
          "Pyro Belt (Warm 2)", "Asteroid Cluster (Low Yield)", "Asteroid Cluster (Medium Yield)",
          "Lagrange (Occupied)", "Lagrange G", "Ship Graveyard", "Space Derelict"}
# Places the game fills with another location's recipe, as scmdb lists them
ALIASES = [("Terminus Ring", "Pyro", "belt", "Yela Asteroid Belt", "same rocks as Yela Asteroid Belt")]
rows = []
for loc in d["locations"]:
    if loc["locationName"] in HIDDEN: continue
    fam_groups = collections.defaultdict(list)
    for g in loc["groups"]:
        fam = FAMILY.get(g["groupName"])
        if fam: fam_groups[fam].append(g)
    for fam, groups in fam_groups.items():
        dens = sum(g["groupProbability"] for g in groups) or 1.0
        # A rock type is named after its main mineral (the part with the biggest
        # share); the other parts are 2-5 % admixtures every such rock carries.
        # The chance to FIND a mineral is the share of rock types that have it
        # as their main one - counting the admixtures would make Daymar "100 %
        # Hephaestanite" (a trace in every Quartz rock) and list Pyro III, where
        # no Hephaestanite rock exists and none is found in game. Counting a main
        # part twice (the game files list it as a small and a large range) doubles
        # the rest: Lagrange A Aluminium 35.7 where scmdb shows 17.9.
        chance = collections.defaultdict(float)
        for g in groups:
            pg = g["groupProbability"] / dens
            deps = [x for x in g["deposits"] if x.get("compositionGuid")]
            tot = sum(x["relativeProbability"] for x in deps) or 1.0
            for dep in deps:
                comp = comps.get(dep["compositionGuid"])
                if not comp or not comp["parts"]: continue
                w = pg * dep["relativeProbability"] / tot
                main = max(comp["parts"], key=lambda part: part["maxPercent"])
                chance[base(main["elementName"]) if fam == "Ship" else main["elementName"]] += w
        for mineral, p in chance.items():
            if p * 100 < 0.05: continue
            rows.append((mineral, fam, loc["locationName"], loc["system"], loc["locationType"], NOTES.get(loc["locationName"], ""), min(100.0, p * 100)))
for alias, system, kind, source, note in ALIASES:
    rows += [(m, fam, alias, system, kind, note, p) for (m, fam, loc, _s, _k, _n, p) in list(rows) if loc == source]
# A planet whose ship rocks spawn by the ground under them (Nyx I, 5.0) has
# no deposit presets in the export. Its rows: note = the ground the ore
# spawns on, chance = the ore's share of all the planet's ship rocks. Its
# places: for each ore the quantum targets (the outposts the starmap shows)
# around which it is at least as common as on the whole planet, by its share
# of the rocks within 20 km, the best first; where two are as good, the one
# in a region not named yet, then the one with more of it close by.
GROUND_WORDS = {"arid_01": "arid", "semi_arid_01": "semi-arid", "balanced_01": "balanced",
                "limestone_02": "limestone", "granite_01": "granite", "granite_02": "granite"}
# A ship rock that spawns by tag, on no ground (5.0 RC1 13459838: Beryl on
# "LooseRock", where the planet's boulders lie): its row says the tag and has
# no share - the ground map does not say where a tag is (SHARE_UNKNOWN).
TAG_WORDS = {"LooseRock": "loose rock"}
SPELLING = {"Aluminum": "Aluminium"}   # the game's entity names; the tables spell it this way
GROUND_PLACES_PER_ORE = 5
ground = json.load(io.open(ground_src, encoding="utf-8")) if ground_src else None
ground_places = []
if ground:
    ship_minerals = {r[0] for r in rows if r[1] == "Ship"}
    if not all("travel" in p for p in ground["places"]):
        sys.exit("%s says of no place whether it is a quantum target (\"travel\")" % ground_src)
    for ore in sorted(ground["planet_share"]):
        name = SPELLING.get(ore, ore)
        if name not in ship_minerals:
            sys.exit("%s on %s is no ship ore of the tables" % (name, ground["planet"]))
        words = []
        for s in ground["grounds"][ore]:
            if GROUND_WORDS[s] not in words: words.append(GROUND_WORDS[s])
        rows.append((name, "Ship", ground["planet"], ground["system"], "planet", " / ".join(words) + " ground",
                     100.0 * ground["planet_share"][ore]))
        left = [p for p in ground["places"] if p["travel"] and p["wide"].get(ore, 0) >= ground["planet_share"][ore]]
        named = collections.Counter()
        while left and sum(1 for g in ground_places if g[0] == name) < GROUND_PLACES_PER_ORE:
            best = min(left, key=lambda p: (-round(100 * p["wide"][ore]), named[p["region"]], -p["near"].get(ore, 0),
                                            p["name"]))
            left.remove(best)
            named[best["region"]] += 1
            ground_places.append((name, ground["planet"], best["name"], best["region"], 100.0 * best["wide"][ore]))
    for ore, tags in sorted(ground.get("loose", {}).items()):
        name = SPELLING.get(ore, ore)
        if name not in ship_minerals:
            sys.exit("%s on %s is no ship ore of the tables" % (name, ground["planet"]))
        rows.append((name, "Ship", ground["planet"], ground["system"], "planet", " / ".join(TAG_WORDS[t] for t in tags),
                     None))
# ...and its gems, where they spawn in its caves (Nyx I): a row for each, note
# "caves", chance = its share of the gem slots of the caves, every cave alike.
# CAVE_PLACES: the quantum targets with a cave nearest them, within 20 km.
CAVE_PLACES_SHOWN, CAVE_KM = 5, 20.0
cave_places = []
if ground and ground.get("caves"):
    caves = ground["caves"]
    for gem in sorted(caves["planet_share"]):
        fam = caves["family"][gem]
        if gem not in {r[0] for r in rows if r[1] == fam}:
            sys.exit("%s in %s's caves is no %s gem of the tables" % (gem, ground["planet"], fam))
        rows.append((gem, fam, ground["planet"], ground["system"], "planet", "caves", 100.0 * caves["planet_share"][gem]))
    near = sorted((p for p in ground["places"] if p["travel"] and p.get("cave_km", CAVE_KM + 1) <= CAVE_KM),
                  key=lambda p: (p["cave_km"], p["name"]))
    cave_places = [(ground["planet"], p["name"], p["region"], p["cave_km"]) for p in near[:CAVE_PLACES_SHOWN]]
rows.sort(key=lambda r: (r[0], r[1], -r[6] if r[6] is not None else 1.0, r[2]))   # (no share: last)
def esc(s): return s.replace("\\", "\\\\").replace('"', '\\"')
def pct(p): return "no share" if p is None else f"{p:.1f}%"
lines = []
lines.append("#pragma once")
lines.append("// Where each mineral is found, and how likely a rock there is to carry it.")
lines.append("//")
lines.append("// GENERATED by gen_locations.py from scmdb.net's")
lines.append(f"// game-data extract mining_data-{d['version']}.json (locations, deposit")
lines.append("// groups, compositions). Do not edit by hand - regenerate for a new build.")
lines.append("//")
lines.append("// chance = share of the rocks of that family (ship / ROC / FPS) at the")
lines.append("// location whose MAIN mineral it is, in percent: every rock type is named")
lines.append("// after its biggest part, and the chance to find a mineral is the share of")
lines.append("// rock types carrying it as that part. The 2-5 % admixtures every rock")
lines.append("// also holds are not counted - they once made Daymar '100 % Hephaestanite'.")
lines.append("// Matches scmdb's Resource Guide (Lagrange A: Aluminium 17.9).")
lines.append("// Harvestables and salvage are left out, and so are presets the map has no")
lines.append("// name for (see HIDDEN in the generator) - scmdb hides the same ones. Place")
lines.append("// lists (HUR-L1 ...) and the Terminus Ring alias come from scmdb's page.")
if ground:
    lines.append(f"// {ground['planet']} has no deposit presets: its ship rocks spawn by the ground")
    lines.append("// under them. Its rows come from the planet's ground map and its rock")
    lines.append(f"// distributions ({ground['label']}): note = the ground the ore spawns on,")
    lines.append("// chance = its share of all the planet's ship rocks, by the area of its")
    lines.append("// ground and the distributions' densities - not counted in the game. The")
    lines.append("// outposts to quantum to for an ore: GROUND_PLACES.")
    if ground.get("loose"):
        lines.append("// Its rocks that spawn by tag, on no ground, say the tag (loose rock) and")
        lines.append("// have no share (SHARE_UNKNOWN): the ground map does not say where it is.")
    if ground.get("caves"):
        lines.append(f"// Its gems spawn in its {ground['caves']['count']} caves: note = caves, chance = the gem's")
        lines.append("// share of the gem slots of the caves' modules, every cave counted alike.")
        lines.append("// The outposts with a cave nearest them: CAVE_PLACES.")
lines.append("#include <string>")
lines.append("#include <vector>")
lines.append("#include <algorithm>")
lines.append("#include <cstring>   // _stricmp, for matching a place name as it was typed")
lines.append("")
lines.append("namespace SCMiner {")
lines.append("")
lines.append("enum class MiningFamily { Ship, ROC, FPS };")
lines.append("")
lines.append("struct OreLocation {")
lines.append("    const char* mineral;")
lines.append("    MiningFamily family;")
lines.append("    const char* location;")
lines.append("    const char* system;     // Stanton / Pyro / Nyx")
lines.append("    const char* kind;       // planet / moon / belt / lagrange / cluster / cave / event / special")
lines.append("    const char* note;       // the places behind a generic name, if scmdb lists them; on a planet")
lines.append("                            // whose rocks spawn by the ground, that ground;")
lines.append("                            // \"caves\" for the gems of its caves")
lines.append("    double chance;          // 0..100, or SHARE_UNKNOWN")
lines.append("};")
lines.append("")
lines.append("// A rock that spawns by tag, on no ground (Nyx I's Beryl on loose rock, 5.0")
lines.append("// RC1), has no share: the ground map does not say where the tag is")
lines.append("constexpr double SHARE_UNKNOWN = -1.0;")
lines.append("inline bool shareKnown(const OreLocation& row) { return row.chance >= 0; }")
lines.append("")
nlocs = len(d["locations"]) + (1 if ground else 0)
lines.append(f"// {len(rows)} rows, {nlocs} locations, game build {d['version']}" +
             (f"; {ground['planet']}: {ground['label']}" if ground else ""))
lines.append("inline const std::vector<OreLocation> ORE_LOCATIONS = {")
for m, fam, loc, sysn, kind, note, p in rows:
    share = "SHARE_UNKNOWN" if p is None else f"{p:.1f}"
    lines.append(f'    {{"{esc(m)}", MiningFamily::{fam}, "{esc(loc)}", "{sysn}", "{kind}", "{esc(note)}", {share}}},')
lines.append("};")
lines.append("")
lines.append("// Every location where the mineral occurs in this family, best chance first")
lines.append("inline std::vector<OreLocation> locationsFor(const std::string& mineral, MiningFamily family) {")
lines.append("    std::vector<OreLocation> out;")
lines.append("    for (const auto& row : ORE_LOCATIONS) {")
lines.append("        if (row.family == family && mineral == row.mineral) out.push_back(row);")
lines.append("    }")
lines.append("    std::sort(out.begin(), out.end(), [](const OreLocation& a, const OreLocation& b) { return a.chance > b.chance; });")
lines.append("    return out;")
lines.append("}")
lines.append("")
# oresAt and placeNamed are called by the app; the header this writes
# must keep them.
lines.append("// The other way round: everything mined at one place, best chance first.")
lines.append("// A note that says [[Daymar]] wants this list, not the places for an ore.")
lines.append("inline std::vector<OreLocation> oresAt(const std::string& place, MiningFamily family) {")
lines.append("    std::vector<OreLocation> out;")
lines.append("    for (const auto& row : ORE_LOCATIONS) {")
lines.append("        if (row.family == family && _stricmp(row.location, place.c_str()) == 0) out.push_back(row);")
lines.append("    }")
lines.append("    std::sort(out.begin(), out.end(),")
lines.append("              [](const OreLocation& a, const OreLocation& b) { return a.chance > b.chance; });")
lines.append("    return out;")
lines.append("}")
lines.append("")
lines.append("// The place as the table spells it, or \"\" when it knows no such place")
lines.append("inline std::string placeNamed(const std::string& name) {")
lines.append("    for (const auto& row : ORE_LOCATIONS) {")
lines.append("        if (_stricmp(row.location, name.c_str()) == 0) return row.location;")
lines.append("    }")
lines.append("    return \"\";")
lines.append("}")
lines.append("")
lines.append("// The best mineral of a family at every location that has the family at all")
lines.append("inline std::vector<OreLocation> bestOfFamily(MiningFamily family) {")
lines.append("    std::vector<OreLocation> out;")
lines.append("    for (const auto& row : ORE_LOCATIONS) {")
lines.append("        if (row.family != family) continue;")
lines.append("        auto it = std::find_if(out.begin(), out.end(), [&](const OreLocation& o) { return std::string(o.location) == row.location; });")
lines.append("        if (it == out.end()) out.push_back(row);")
lines.append("        else if (row.chance > it->chance) *it = row;")
lines.append("    }")
lines.append("    std::sort(out.begin(), out.end(), [](const OreLocation& a, const OreLocation& b) { return a.chance > b.chance; });")
lines.append("    return out;")
lines.append("}")
lines.append("")
lines.append("// Quantum targets on a planet whose rocks spawn by the ground (see note in")
lines.append("// OreLocation): for each ore, the outposts the starmap shows around which")
lines.append("// it is at least as common as on the whole planet - the best first; where")
lines.append("// two are as good, the one in a region not named yet, then the one with")
lines.append("// more of it close by.")
lines.append("struct GroundPlace {")
lines.append("    const char* mineral;")
lines.append("    const char* location;   // the planet, as ORE_LOCATIONS names it")
lines.append("    const char* name;       // as the game names the place (Game.log, inventory)")
lines.append("    const char* region;     // the region it lies in")
lines.append("    double share;           // the ore's part of the ship rocks within 20 km, 0..100")
lines.append("};")
lines.append("")
if ground:
    lines.append(f"// {len(ground_places)} places, {ground['planet']}: {ground['label']}")
lines.append("inline const std::vector<GroundPlace> GROUND_PLACES = {")
for m, planet, name, region, share in ground_places:
    lines.append(f'    {{"{esc(m)}", "{esc(planet)}", "{esc(name)}", "{esc(region)}", {share:.1f}}},')
lines.append("};")
lines.append("")
lines.append("// The places for one ore on one planet, best first; none where the planet")
lines.append("// has its rocks from presets")
lines.append("inline std::vector<GroundPlace> groundPlacesFor(const std::string& mineral, const std::string& location) {")
lines.append("    std::vector<GroundPlace> out;")
lines.append("    for (const auto& row : GROUND_PLACES) {")
lines.append("        if (mineral == row.mineral && _stricmp(row.location, location.c_str()) == 0) out.push_back(row);")
lines.append("    }")
lines.append("    return out;")
lines.append("}")
lines.append("")
lines.append("// Quantum targets on a planet whose gems spawn in its caves (note \"caves\" in")
lines.append("// OreLocation): the outposts the starmap shows with a cave nearest them,")
lines.append("// nearest first, each within 20 km of one.")
lines.append("struct CavePlace {")
lines.append("    const char* location;   // the planet, as ORE_LOCATIONS names it")
lines.append("    const char* name;       // as the game names the place (starmap, Game.log)")
lines.append("    const char* region;     // the region it lies in")
lines.append("    double caveKm;          // to the nearest cave")
lines.append("};")
lines.append("")
if ground and ground.get("caves"):
    lines.append(f"// {len(cave_places)} places, {ground['planet']}: {ground['label']}")
lines.append("inline const std::vector<CavePlace> CAVE_PLACES = {")
for planet, name, region, km in cave_places:
    lines.append(f'    {{"{esc(planet)}", "{esc(name)}", "{esc(region)}", {km:.1f}}},')
lines.append("};")
lines.append("")
lines.append("// The places on one planet, nearest first; none where no caves were counted")
lines.append("inline std::vector<CavePlace> cavePlacesFor(const std::string& location) {")
lines.append("    std::vector<CavePlace> out;")
lines.append("    for (const auto& row : CAVE_PLACES) {")
lines.append("        if (_stricmp(row.location, location.c_str()) == 0) out.push_back(row);")
lines.append("    }")
lines.append("    return out;")
lines.append("}")
lines.append("")
# Each ship ore's density, by the name the signature table spells it: every
# element that is part of a ship rock's composition
ship_elements = {}
for comp in comps.values():
    for part in comp["parts"]:
        el = d["mineableElements"].get(part["elementGuid"])
        if not el or not el.get("density"): continue
        if "scanSignature" not in el and "groundScanSignature" not in el: continue
        ship_elements[base(el["name"])] = el["density"]
# Densities the rocks in the game weigh by where scmdb's export says
# otherwise: fitted to the rocks players shared with a list read whole
# (12-14 November 2026, game 4.10.3 LIVE 13165946; 501 rocks of 1 SCU and
# more, all ores at once, mass / (SCU x 142.857) = parts' densities by
# share, inert 1.0). Only ores in enough rocks to tell, off by more than
# 1.5 %; every other ore of those rocks came back within 1.1 % of the
# export. The export said the same for 4.10.2 and 4.10.3.
MEASURED = {
    "Gold": 19.46,       # 21 rocks, export 21.07 (-7.7 %)
    "Silicon": 2.34,     # 41 rocks, export 2.49 (-6.1 %)
    "Aslarite": 2.3,     # 57 rocks, export 2.47 (-6.8 %)
    "Quartz": 2.65,      # 6 rocks, export 2.53 (+4.9 %)
    "Tin": 5.77,         # 8 rocks, export 5.54 (+4.1 %)
}
for name, density in MEASURED.items():
    if name not in ship_elements:
        sys.exit("MEASURED names %s, which no ship rock holds" % name)
    ship_elements[name] = density
lines.append("// Each ore's density as the game weighs a rock: its mass is its volume")
lines.append("// times its parts' densities by their shares, the inert rest at 1.0. So")
lines.append("// a rock weighs its volume in kg until the game knows what it holds -")
lines.append("// a Lindinium of 54.75 SCU showed 7,822 kg for seven seconds, and then")
lines.append("// 44,059 kg (30 October 2026).")
lines.append("struct OreDensity {")
lines.append("    const char* ore;")
lines.append("    double density;")
lines.append("};")
lines.append("")
lines.append(f"// {len(ship_elements)} ores, game build {d['version']}; " +
             ", ".join(sorted(MEASURED)) + " as the rocks weigh")
lines.append("// (MEASURED in gen_locations.py: scmdb's export says otherwise)")
lines.append("inline const OreDensity ORE_DENSITIES[] = {")
for name in sorted(ship_elements):
    lines.append(f'    {{"{esc(name)}", {ship_elements[name]:g}}},')
lines.append("};")
lines.append("")
lines.append("// The ore's density, or 0 for a name the table does not have")
lines.append("inline double oreDensity(const std::string& ore) {")
lines.append("    for (const auto& row : ORE_DENSITIES) {")
lines.append("        if (ore == row.ore) return row.density;")
lines.append("    }")
lines.append("    return 0.0;")
lines.append("}")
lines.append("")
lines.append("} // namespace SCMiner")
io.open(out, "w", encoding="utf-8", newline="\n").write("\n".join(lines) + "\n")
print(f"{out}: {len(rows)} rows")
# Spot checks
for m in ("Quantainium", "Bexalite", "Gold", "Iron"):
    ship = [r for r in rows if r[0] == m and r[1] == "Ship"][:5]
    print(f"  {m}: " + "; ".join(f"{r[2]} ({r[3]}) {pct(r[6])}" for r in ship))
mins = sorted({r[0] for r in rows if r[1] == "Ship"}); print("  Schiffserze:", len(mins), mins)
print("  ROC:", sorted({r[0] for r in rows if r[1] == "ROC"})); print("  FPS:", sorted({r[0] for r in rows if r[1] == "FPS"}))
if ground:
    for m in sorted({g[0] for g in ground_places} | {r[0] for r in rows if r[2] == ground["planet"]}):
        row = next(r for r in rows if r[0] == m and r[2] == ground["planet"])
        print(f"  {ground['planet']} {m}: {row[5]} {pct(row[6])} | " +
              "; ".join(f"{g[2]} ({g[3]}) {g[4]:.1f}%" for g in ground_places if g[0] == m))
    if cave_places:
        print(f"  {ground['planet']} by a cave: " + "; ".join(f"{c[1]} ({c[2]}) {c[3]:.1f} km" for c in cave_places))
