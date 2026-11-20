"""Builds the ships' cargo grids out of the game files: each ship's grids, how
big they are inside and the biggest box each takes.

    gen_cargo_grids.py <extract-dir> <global.ini> <out.h>

Three places carry it:

  entities/spaceships/<ship>.xml
      the ship's default loadout: SItemPortLoadoutEntryParams with
      entityClassName - or entityClassReference, the item's record - = a
      cargo grid's item (hardpoint_cargogrid_*), or a module whose own
      loadout holds grids (the Caterpillar's); and vehicleName, the key of
      its name in global.ini

  entities/scitem/**/<grid>.xml
      the grid's item: AttachDef Type="CargoGrid", and
      SCItemInventoryContainerComponentParams @containerParams, the record
      of its room

  inventorycontainers/**.xml
      that record: interiorDimensions (metres) and maxPermittedItemSize,
      the biggest box it takes. A SCU is 1.25 m on each side, so both come
      out in whole SCU: the Freelancer MAX's rear grid is 4 x 9 x 3 and takes
      boxes up to 2 x 8 x 2 (32 SCU)

z is up. The biggest box holds whichever way the box lies: the Zeus CL's
grid is 5 x 8 x 3 and says 2 x 2 x 8 - 3 high, its 32s lie along it - so
it is written smallest side first. An open grid outside the hull that says
1 x 1 x 1 (the Ironclad's holds) takes any box: the Ironclad carries 32s
there (Ratjack's cargo grid sheet, 4.1.0.2). A ship is written once per class; the AI's and the showroom's
copies (_pu_ai_, _display, ...) are left out. Its UUID (the record's __ref)
is the one UEX keeps for most; the name, as the game says it, finds the rest.
"""
import datetime
import io
import os
import re
import sys
import xml.etree.ElementTree as ET

if len(sys.argv) != 4:
    sys.exit(__doc__)
EXTRACT, INI, OUT = sys.argv[1], sys.argv[2], sys.argv[3]
texts = {}
for line in io.open(INI, encoding="utf-8-sig", errors="replace"):
    k, sep, v = line.partition("=")
    if sep:
        texts[k.strip().lower().split(",")[0]] = v.strip()
REC = os.path.join(EXTRACT, "Data", "libs", "foundry", "records")
SCU = 1.25
SKIP = re.compile(r"_pu_ai|_ai_|_display|_test|_tutorial|_unmanned|_s42|_template|_fw_|_wreck|_derelict|_hijacked|_boarded"
                  r"|_npc|_qig|_dummy|_drone|_derelict|_shipshowdown|_swarm|_arena|_ea_|_ab_|_microtech_|_crusader_"
                  r"|_hurston_|_arccorp_|_cdf|_cds|_kopion|_noloadout|_bis\d|_pir$|_crim$|_ninetails|_xenothreat")

HEAD = re.compile(r'<([A-Za-z]+)\.([^ >]+) [^>]*__ref="([^"]+)"')


def head(path):
    with io.open(path, encoding="utf-8", errors="replace") as f:
        line = f.readline()
    m = HEAD.search(line)
    return (m.group(1), m.group(2), m.group(3)) if m else (None, None, None)


# ---- the entities by class name, the rooms by record ----------------------
entities = {}
by_ref = {}
for root, _, files in os.walk(os.path.join(REC, "entities")):
    for n in files:
        if n.endswith(".xml"):
            p = os.path.join(root, n)
            kind, name, ref = head(p)
            if kind == "EntityClassDefinition" and name and ref:
                entities[name.lower()] = p
                by_ref[ref] = name
rooms = {}
for root, _, files in os.walk(os.path.join(REC, "inventorycontainers")):
    for n in files:
        if not n.endswith(".xml"):
            continue
        p = os.path.join(root, n)
        _, _, ref = head(p)
        if not ref:
            continue
        x = ET.parse(p).getroot()
        dim = x.find("interiorDimensions")
        top = x.find(".//maxPermittedItemSize")
        if dim is None:
            continue
        outside = any(e.attrib.get("isExternalContainer") == "1" for e in x.iter())
        rooms[ref] = (dim.attrib, top.attrib if top is not None else None, outside)


def cells(v):
    return int(round(float(v) / SCU))


OPENED = set()


def grid_of(cls):
    """(w, l, h, mw, ml, mh) of a cargo grid item, or None"""
    p = entities.get(cls.lower())
    if not p:
        return None
    t = io.open(p, encoding="utf-8", errors="replace").read()
    if 'AttachDef Type="CargoGrid"' not in t:
        return None
    m = re.search(r'SCItemInventoryContainerComponentParams containerParams="([^"]+)"', t)
    if not m or m.group(1) not in rooms:
        return None
    dim, top, outside = rooms[m.group(1)]
    w, l, h = cells(dim["x"]), cells(dim["y"]), cells(dim["z"])
    if min(w, l, h) <= 0:
        return None
    biggest = sorted([cells(top["x"]), cells(top["y"]), cells(top["z"])]) if top is not None else [0, 0, 0]
    if 0 in biggest or (outside and biggest == [1, 1, 1]):
        if outside and biggest == [1, 1, 1]:
            OPENED.add(cls)
        biggest = sorted([w, l, h])
    return (w, l, h, biggest[0], biggest[1], biggest[2])


def grids_in(path, depth=0, seen=None):
    """every cargo grid of an entity's default loadout, its modules' too"""
    seen = seen if seen is not None else set()
    out = []
    try:
        x = ET.parse(path).getroot()
    except ET.ParseError:
        return out
    for e in x.iter("SItemPortLoadoutEntryParams"):
        cls = e.attrib.get("entityClassName", "") or by_ref.get(e.attrib.get("entityClassReference", ""), "")
        if not cls:
            continue
        g = grid_of(cls)
        if g:
            out.append((e.attrib.get("itemPortName", ""), cls, g))
        elif depth < 2 and cls.lower() not in seen:
            sub = entities.get(cls.lower())
            # a module that carries grids of its own (and nothing a ship's
            # every item would drag in: only what has a cargo hardpoint)
            if sub and "cargogrid" in io.open(sub, encoding="utf-8", errors="replace").read().lower():
                seen.add(cls.lower())
                out += grids_in(sub, depth + 1, seen)
    return out


ships = []
folder = os.path.join(REC, "entities", "spaceships")
for n in sorted(os.listdir(folder)):
    if not n.endswith(".xml") or SKIP.search(n[:-4].lower()):
        continue
    p = os.path.join(folder, n)
    kind, name, ref = head(p)
    if kind != "EntityClassDefinition":
        continue
    gs = grids_in(p)
    if gs:
        m = re.search(r'vehicleName="@([^"]+)"', io.open(p, encoding="utf-8", errors="replace").read())
        title = texts.get(m.group(1).lower(), "") if m else ""
        ships.append((name, ref, title.replace('"', "'"), gs))

total = sum(len(g) for _, _, _, g in ships)
lines = [
    "#pragma once",
    "// Ships' cargo grids - GENERATED by gen_cargo_grids.py, do not edit by hand.",
    "// Source: %s, pulled %s: %d ships, %d grids." % (os.path.basename(os.path.normpath(EXTRACT)),
                                                       datetime.date.today().isoformat(), len(ships), total),
    "//",
    "// Each grid inside, in SCU (1.25 m): w across, l along, h up; and the",
    "// biggest box it takes on each axis (maxPermittedItemSize). A ship's",
    "// grids are its default loadout's, a module's among them. uuid is the",
    "// ship's record, which UEX keeps for it too.",
    "#include <cstdint>",
    "",
    "namespace SCMiner {",
    "",
    "struct CargoGridSpec {",
    "    const char* port;         // where it sits: \"rear\", \"mid_left\" (its hardpoint, hardpoint_cargogrid_ off)",
    "    uint8_t w, l, h;          // inside, SCU",
    "    uint8_t small, mid, big;  // the biggest box, whichever way it lies: its sides, smallest first",
    "};",
    "",
    "struct ShipCargo {",
    "    const char* ship;   // class name, as Game Telemetry says it: \"MISC_Freelancer_MAX\"",
    "    const char* uuid;",
    "    const char* name;   // as the game says it: \"MISC Freelancer MAX\"",
    "    int first, count;   // its grids in CARGO_GRIDS",
    "};",
    "",
    "inline const CargoGridSpec CARGO_GRIDS[] = {",
]
at = 0
index = []
for name, ref, title, gs in ships:
    for port, cls, (w, l, h, mw, ml, mh) in gs:
        place = re.sub(r"^(hardpoint_)?(cargo_?grid_?|cargoinventory_?|cargo_)?", "", port.lower())
        place = re.sub(r"^cargo(\d*)$", r"main\1", place) or "main"
        place = re.sub(r"_(\d+)$", r" \1", place)
        lines.append('    {"%s", %d, %d, %d, %d, %d, %d},  // %s' % (place, w, l, h, mw, ml, mh, name))
    index.append('    {"%s", "%s", "%s", %d, %d},' % (name, ref, title, at, len(gs)))
    at += len(gs)
lines += ["};", "", "inline const ShipCargo SHIP_CARGO[] = {"] + index + ["};", "", "}  // namespace SCMiner"]
io.open(OUT, "w", encoding="utf-8", newline="\n").write("\n".join(lines) + "\n")
print("%s: %d ships, %d grids" % (OUT, len(ships), total))
print("outside grids saying 1 x 1 x 1, taken as any box:", ", ".join(sorted(OPENED)))
for name, ref, title, gs in ships:
    if re.search(r"freelancer|c2|caterpillar|cutlass_black$|hull_a|hull_c|taurus|raft|zeus_cl|ironclad$", name.lower()):
        print(" ", name, title, sum(w * l * h for _, _, (w, l, h, *_) in gs), [g for _, _, g in gs])
