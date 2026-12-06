"""Builds the ships' cargo grids out of the game files: each ship's grids, how
big they are inside and the biggest box each takes.

    gen_cargo_grids.py <extract-dir> <global.ini> <out.h>

Three places carry it:

  entities/spaceships/<ship>.xml
      the ship's default loadout: SItemPortLoadoutEntryParams with
      entityClassName - or entityClassReference, the item's record - = a
      cargo grid's item (hardpoint_cargogrid_*), or any item whose own
      default loadout holds grids, all the way down: a module (the Galaxy's cargo
      module, port hardpoint_cargo_grid_left), a lift (the Retaliator's
      cargo modules keep their grids on their lifts, the Galaxy's cargo
      lift has one); and vehicleName, the key of its name in global.ini.
      An entry that lists some of the item's ports under it overrides
      those: they are read where they stand, the item's own entries for
      them not (the F7C Mk II lists its cargo door's weapon ports, the
      door's grid stays)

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

Swappable modules (AttachDef Type="Module", the ones that share the fitted
module's Tags): the default loadout carries one - the Galaxy its Stock
Module, the Retaliator its Unladen ones -, the player may fit another. Each
other set of modules whose grids differ is written as one more line of the
same ship, after its default, named by the modules fitted (`module`, the
ship's model word off: "Cargo Module"); the default's line names its own.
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
    t = text_of(cls)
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


def entries(path):
    """(port, item class, the ports an entry lists under it) of every entry
    of an entity's default loadout"""
    try:
        x = ET.parse(path).getroot()
    except ET.ParseError:
        return []
    out = []
    for e in x.iter("SItemPortLoadoutEntryParams"):
        cls = e.attrib.get("entityClassName", "") or by_ref.get(e.attrib.get("entityClassReference", ""), "")
        if cls:
            listed = {c.attrib.get("itemPortName", "") for c in e.iter("SItemPortLoadoutEntryParams") if c is not e}
            out.append((e.attrib.get("itemPortName", ""), cls, listed))
    return out


TEXT = {}


def text_of(cls):
    p = entities.get(cls.lower())
    if not p:
        return ""
    if p not in TEXT:
        TEXT[p] = io.open(p, encoding="utf-8", errors="replace").read()
    return TEXT[p]


def attach_of(cls):
    m = re.search(r'AttachDef Type="([^"]+)"', text_of(cls))
    return m.group(1) if m else ""


GRIDS = {}
OPEN = set()


def grids_of_item(cls):
    """the grids an item's own default loadout brings, all the way down:
    (its port in the item, the grid's port, the grid's class, the grid)"""
    key = cls.lower()
    if key in GRIDS:
        return GRIDS[key]
    if key in OPEN:   # (an item that holds itself)
        return []
    OPEN.add(key)
    sub = entities.get(key)
    out = grids_in(sub) if sub else []
    OPEN.discard(key)
    GRIDS[key] = out
    return out


def grids_in(path, swap=None):
    """every cargo grid of an entity's default loadout, of what its items
    carry too; `swap`: port -> the item fitted there instead. An entry that
    lists ports of its item under it overrides those: they are read where
    they stand, the item's own entries for them not"""
    out = []
    for port, cls, listed in entries(path):
        if swap and port in swap:
            cls, listed = swap[port], set()
        g = grid_of(cls)
        if g:
            out.append((port, port, cls, g))
            continue
        for inner, leaf, sub_cls, sub_g in grids_of_item(cls):
            if inner not in listed:
                out.append((port, leaf, sub_cls, sub_g))
    return out


# ---- swappable modules -------------------------------------------------
MODULES = {}   # Tags -> the module items that carry them
for key, p in entities.items():
    t = text_of(key)
    m = re.search(r'AttachDef Type="Module"[^>]* Tags="([^"]*)"', t)
    if m and m.group(1) and not SKIP.search(key):
        MODULES.setdefault(m.group(1), []).append(head(p)[1])


def item_name(cls):
    m = re.search(r'Localization Name="@([^"]+)"', text_of(cls))
    return texts.get(m.group(1).lower(), "") if m else ""


def module_label(cls, ship_title):
    """a module's name without the ship's model word: "Cargo Module" """
    words = (item_name(cls) or cls).split()
    if words and words[0].lower() in ship_title.lower().split():
        words = words[1:]
    return " ".join(words)


def grid_key(gs):
    return sorted(g[-1] for g in gs)


def variants(path, title):
    """[(label, swap)] - the default first (swap None), then each other set
    of modules whose grids differ"""
    ports = []   # (port, default, [other modules, distinct grids])
    for port, cls, listed in entries(path):
        if listed or attach_of(cls) != "Module":
            continue
        m = re.search(r'AttachDef Type="Module"[^>]* Tags="([^"]*)"', text_of(cls))
        if not m:
            continue
        mine = grid_key(grids_of_item(cls))
        seen = [mine]
        others = []
        for alt in sorted(MODULES.get(m.group(1), [])):
            k = grid_key(grids_of_item(alt))
            if alt.lower() != cls.lower() and item_name(alt) and not item_name(alt).startswith("<") and k not in seen:
                seen.append(k)
                others.append(alt)
        if others:
            ports.append((port, cls, others))
    if not ports:
        return [("", None)]
    out = [(" + ".join(module_label(d, title) for _, d, _ in ports), None)]
    combos = [{}]
    for port, _, others in ports:
        combos = [dict(c) for c in combos] + [dict(c, **{port: o}) for c in combos for o in others]
    for swap in combos:
        if swap and len(out) < 16:
            out.append((" + ".join(module_label(swap[p], title) for p, _, _ in ports if p in swap), swap))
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
    m = re.search(r'vehicleName="@([^"]+)"', io.open(p, encoding="utf-8", errors="replace").read())
    title = texts.get(m.group(1).lower(), "").replace('"', "'") if m else ""
    lines = variants(p, title)
    for label, swap in lines:
        gs = grids_in(p, swap)
        if gs or (swap is None and len(lines) > 1):
            ships.append((name, ref, title, gs, label.replace('"', "'")))

total = sum(len(g) for _, _, _, g, _ in ships)
lines = [
    "#pragma once",
    "// Ships' cargo grids - GENERATED by gen_cargo_grids.py, do not edit by hand.",
    "// Source: %s, pulled %s: %d ships, %d grids." % (os.path.basename(os.path.normpath(EXTRACT)),
                                                       datetime.date.today().isoformat(), len(ships), total),
    "//",
    "// Each grid inside, in SCU (1.25 m): w across, l along, h up; and the",
    "// biggest box it takes on each axis (maxPermittedItemSize). A ship's",
    "// grids are its default loadout's, a module's among them. uuid is the",
    "// ship's record, which UEX keeps for it too. A ship that takes other",
    "// modules has one line more for each other set of them, after its",
    "// default's, the same class and name.",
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
    "    const char* module; // the modules fitted, where it takes others: \"Cargo Module\"; \"\" where not",
    "};",
    "",
    "inline const CargoGridSpec CARGO_GRIDS[] = {",
]
at = 0
index = []
for name, ref, title, gs, label in ships:
    for _, port, cls, (w, l, h, mw, ml, mh) in gs:
        place = re.sub(r"^(hardpoint_)?(cargo_?grid_?|cargoinventory_?|cargo_)?", "", port.lower())
        place = re.sub(r"^cargo(\d*)$", r"main\1", place) or "main"
        place = re.sub(r"_(\d+)$", r" \1", place)
        lines.append('    {"%s", %d, %d, %d, %d, %d, %d},  // %s' % (place, w, l, h, mw, ml, mh, name))
    index.append('    {"%s", "%s", "%s", %d, %d, "%s"},' % (name, ref, title, at, len(gs), label))
    at += len(gs)
lines += ["};", "", "inline const ShipCargo SHIP_CARGO[] = {"] + index + ["};", "", "}  // namespace SCMiner"]
io.open(OUT, "w", encoding="utf-8", newline="\n").write("\n".join(lines) + "\n")
print("%s: %d ships, %d grids" % (OUT, len(ships), total))
print("outside grids saying 1 x 1 x 1, taken as any box:", ", ".join(sorted(OPENED)))
for name, ref, title, gs, label in ships:
    if label or re.search(r"freelancer|c2|caterpillar|cutlass_black$|hull_a|hull_c|taurus|raft|zeus_cl|ironclad$", name.lower()):
        print(" ", name, title, "[%s]" % label if label else "", sum(g[-1][0] * g[-1][1] * g[-1][2] for g in gs), [g[-1] for g in gs])
