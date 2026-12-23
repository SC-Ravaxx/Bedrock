"""Generates include/GameTextMarks.h: what Bedrock adds to the game's own
contract texts when the player asks for it - the missions that pay out
blueprints marked, their blueprints listed, what the player still lacks in
blue and what they own plain. GameTexts.cpp puts it together with the game's global.ini at
run time; this script decides everything that does not depend on the player.

    gen_game_texts.py <global.ini> <bp_contract_keys.json> <all_contract_keys.json>
                      <bp.json> include/CraftingData.h include/GameTextMarks.h
                      <reputation.json>

The two key files and reputation.json come out of one run of
gen_contracts_from_p4k.py (BP_CONTRACT_KEYS, ALL_CONTRACT_KEYS,
REPUTATION_JSON), bp.json out of the blueprint chain; global.ini is the one
of the same game build, for the spelling of its keys.

What gets added, and only this, at the end of the game's values:
  - a mission TITLE that pays out blueprints gets  <EM4>[BP]</EM4>, or
    <EM4>[BP*]</EM4> when the same title is also used by variants that pay
    out none; plain instead of blue once every blueprint it pays is owned
  - its DESCRIPTION gets the list, below an empty line, one blueprint per
    line - the mobiGlas panel holds about sixty characters, and a line of
    several names would break in the middle of one:
        BLUEPRINTS · Depends on region

        Pyro I · Monox · one of 7 · 6 owned
        • 9-Series Longsword Cannon S1
    Groups are named by what sets them apart in the game data: the Pyro
    region (in planet names, the way CraftingData's system column has them),
    the system, the title, the rank, the ore or item in the contract's name,
    the outfit, or the pool's own name (Easy / Medium / Hard+, Rank 0–1).
    A rank has the reputation it starts at behind it ('Sr. Contractor
    (1,650)'), and a list the contract pays out of before it is completed
    says so ('Given while the contract runs')
  - a variant that pays nothing under a [BP*] title says so, and which
    variant does ('They Will Be Missed': the Neutral contract is not the
    Veteran one)
  - every contract's DESCRIPTION gets how hard it is, in the game's words,
    how many enemy ships it puts up at once, what it brings and the terms it
    comes with, above the blueprints where it has them - each line only where
    it says something:
        DIFFICULTY Hard · Up to 4 enemy ships at a time
        STANDING 200
        AFFINITY 50
        COOLDOWN 45 min
        RANK Jr. Contractor (350) to Contractor (750)
        REGION Pyro (Bloom)
        BUY-IN 13,500 aUEC
        CANNOT BE SHARED
        ONCE ONLY
  - every TITLE gets the word and what it brings, short - STD for Standing,
    AFF for Affinity, SEC, BH and HAUL for the Security, Bounty Hunting and
    Hauling careers, B&T for Wikelo's Barter & Trade - and a contract that
    brings something from one place to another where it goes, filled in by
    the game:
        ... Cargo Haul · Easy · 100 STD · 50 AFF · Lorville > Area18 [BP]
        Secure Site · Normal · 500 SEC
    - where the contracts sharing a text differ, the least and the most; in
      a title each rank's amount, lowest rank first, where every rank has one:
        Haul · Easy–Hard · 50–1,000 HAUL · 0–50 AFF · ...
        Recover Lost Cargo · Very easy · 100/400 STD · 100/200 GUILD

What depends on the player is left as a token for GameTexts.cpp to fill in:
    {S}                   a space, unless the game's value ends with one
    {I<b>|text}           a list line - blue while blueprint b is missing,
                          plain once owned (b = -1: no row, always missing)
    {O<n>:<b,b,...>}      ' · 3 owned' / ' · all owned' of n lines, or nothing
    {A<n>:<b,b,...>}      ' · all owned' when all n are, or nothing
    {T<n>:<b,b,...>|tag}  the title's tag, blue - or plain when all n are owned
b is the row of CRAFT_BLUEPRINTS whose name BlueprintLibrary counts as the one
owned (the first row of that name); a line with no row has no token and
counts as not owned. The literal text never holds a brace - checked below.

Markup: <EM4> is the highlight the game's English text uses (3,567 times,
light blue in the mobiGlas) - the one colour there is. Tried in the game:
of <EM0> to <EM9> only EM4 (blue) and EM3 (underlined) show;
<b>, <i>, <u>, <span style=color>, <color=> and <font color=...> print as
raw text, tags and all; the font has no tick, cross, dot, star or arrow
beyond the bullets and dashes the game's own text uses. Strikethrough
exists nowhere in the game's text styles. Bullets and dashes are characters
the game's own text uses.
"""
import io
import json
import re
import sys
from collections import OrderedDict, defaultdict, namedtuple

ini_path, bp_path, all_path, names_path, crafting_path, out_path, reputation_path = sys.argv[1:8]

NL = r"\n"   # a line break inside a global.ini value is the two characters \ and n


# --- the game's file, for the spelling of its keys ----------------------------
def read_ini(path):
    raw = open(path, "rb").read()
    text = (raw[3:] if raw.startswith(b"\xef\xbb\xbf") else raw).decode("utf-8")
    values = OrderedDict()
    for line in text.split("\r\n" if "\r\n" in text else "\n"):
        key, sep, value = line.partition("=")
        if sep:
            values[key] = value
    return values


game = read_ini(ini_path)
lower = {k.lower(): k for k in game}


def real_key(key):
    """The spelling the file uses for a key the contract files name: case and
    the ',P' some keys carry differ between the two"""
    if not key:
        return ""
    return lower.get(key.lower()) or lower.get((key + ",P").lower()) or ""


# --- what the game data says ------------------------------------------------
bp_records = json.load(open(bp_path, encoding="utf-8"))
blueprints = {b["tag"]: b for b in json.load(open(names_path, encoding="utf-8"))}
reputation = json.load(open(reputation_path, encoding="utf-8"))
entry_of = {c["key"]: c for c in reputation["contracts"]}    # "generator/debug" -> the rank it asks for, its terms
# Every contract the game offers, and those it had on offer once ("unreleased", but in reputation.json): logs from then
# name them, so the payout tables at the end go by them too
all_records = [r for r in json.load(open(all_path, encoding="utf-8"))
               if not r.get("unreleased") or r.get("contract") in entry_of]
facts_of = {r["contract"]: r for r in all_records if r.get("contract")}   # "generator/debug" -> its facts
offered_texts = {real_key(r[field]) for r in all_records if not r.get("unreleased") for field in ("titleKey", "descKey")}


def told_by(r, field):
    """The key of the title or description a contract has a say in, "" for
    none: one the game no longer offers has none in a text of one it offers.
    A text only such contracts use keeps its marks, should one come back"""
    k = real_key(r[field])
    return "" if r.get("unreleased") and k in offered_texts else k


usage = defaultdict(lambda: {"bp": 0, "none": 0})   # per title or description key
for r in all_records:
    for field in ("titleKey", "descKey"):
        k = told_by(r, field)
        if k:
            usage[k]["bp" if r["bp"] else "none"] += 1


# --- the ranks contracts ask for ----------------------------------------------
Rank = namedtuple("Rank", "name least ladder top")   # least: the reputation it starts at; top: its ladder's highest
RANKS = {r["guid"]: Rank(r["name"], r["min"], ladder["name"], r is ladder["ranks"][-1])
         for ladder in reputation["ladders"].values() for r in ladder["ranks"]}


def rank_range(entry):
    """(lowest, highest) rank a contract of reputation.json is offered at,
    None for one it does not name"""
    _outfit, _ladder, lowest, highest = entry.get("need") or [""] * 4
    return RANKS.get(lowest), RANKS.get(highest)


def lowest_rank(r):
    """The rank a contract of the key files asks for, None for none"""
    return rank_range(entry_of.get(r.get("contract"), {}))[0]


def figure(n):
    return "{:,}".format(n)


def rank_text(rank):
    """'Sr. Contractor (1,650)'. Affinity's steps between Neutral, Liked and
    Exalted have no name in the game: 'Affinity (500)'"""
    return "%s (%s)" % (rank.name or rank.ladder, figure(rank.least))


def rank_alone(rank):
    """rank_text for a rank that stands by itself: the first of a ladder,
    everybody's, without its 0 - 'Applicant'"""
    return rank_text(rank) if rank.least else rank.name


# --- which CRAFT_BLUEPRINTS row stands for a blueprint -------------------------
def normalise(raw):
    """BlueprintLibrary::normalise: markup and [BP] gone, one case, letters and
    digits only, one space; 'Ind/1/B Guardian' is 'guardian'"""
    s = re.sub(r"<[^>]*>", "", raw).replace("[BP]", "")
    out = " ".join(re.findall(r"[0-9A-Za-z]+", s)).lower()
    if (len(out) > 8 and out[:3].isalpha() and out[3] == " " and out[4].isdigit() and out[5] == " "
            and out[6] in "abcd" and out[7] == " "):
        out = out[8:]
    return out


def crafting_names(path):
    text = io.open(path, encoding="utf-8").read()
    body = text[text.index("inline const CraftBlueprint CRAFT_BLUEPRINTS[] = {"):]
    body = body[:body.index("\n};")]
    rows = re.findall(r'^\s*\{"((?:[^"\\]|\\.)*)",', body, re.M)
    return [re.sub(r'\\(.)', r'\1', r) for r in rows]


row_of = {}
for i, name in enumerate(crafting_names(crafting_path)):
    row_of.setdefault(normalise(name), i)          # the first row wins, as in BlueprintLibrary


def row(tag):
    name = (blueprints.get(tag) or {}).get("name")
    return row_of.get(normalise(name)) if name else None


def rows_token(rows):
    return "%d:%s" % (len(rows), ",".join(str(r) for r in rows if r is not None))


# --- one line per blueprint ----------------------------------------------------
COMPONENT = {"PowerPlant": "Power Plant", "Cooler": "Cooler", "Shield": "Shield",
             "QuantumDrive": "Quantum Drive", "Radar": "Radar"}
COMPONENT_ORDER = ["PowerPlant", "Cooler", "Shield", "QuantumDrive", "Radar"]
ARMOR_PARTS = ["Helmet", "Helm", "Core", "Arms", "Legs", "Backpack"]
LATER = ["WeaponMining", "MiningModifier", "SalvageModifier", "TractorBeam", "DockingCollar", "Container", "Cargo"]


def size_of(b):
    s = b.get("size")
    return int(s) if s not in (None, "") else None


def shown_name(b):
    """The name as the list shows it: ship weapons and components with their
    size, components with what they are ('HeatSafe Cooler S1'), and no size
    twice ('Singe Cannon (S1)' is 'Singe Cannon S1')"""
    name, t, size = b["name"], b.get("type") or "", size_of(b)
    if t == "WeaponGun":
        base = re.sub(r"\s*\(S\d+\)", "", name).strip()
        return base + (" S%d" % size if size is not None else "")
    if t in COMPONENT:
        kind = COMPONENT[t]
        base = name if kind.lower() in name.lower() else name + " " + kind
        return base + (" S%d" % size if size is not None else "")
    if t == "WeaponMining" and not re.match(r"S\d", name):
        return name + (" S%d" % size if size is not None else "")
    return name


def armor_set(name):
    """'Antium Helmet Jet' -> ('Antium Jet', 0): the set it belongs to, and the
    part's place in helmet-core-arms-legs order"""
    words = name.split()
    for i, w in enumerate(words):
        if w in ARMOR_PARTS:
            return " ".join(words[:i] + words[i + 1:]), ARMOR_PARTS.index(w)
    return name, 9


def item_lines(tags):
    """The list's lines, one per blueprint, in an order that reads: personal
    weapons with their variants and magazines, armor set by set, ship weapons
    by size, components by kind and size, then everything else. Returns the
    lines and the CRAFT_BLUEPRINTS row of each (None for a line with none)."""
    items = []
    seen = set()
    for tag in tags:
        b = blueprints.get(tag)
        if not b or not b.get("name") or tag in seen:
            continue
        seen.add(tag)
        items.append((tag, b))
    weapons = OrderedDict()
    for tag, b in items:
        if (b.get("type") or "") == "WeaponPersonal":
            base = re.sub(r'\s*"[^"]+"', "", b["name"]).strip()
            weapons.setdefault(base, []).append((tag, b))
    keyed = []
    for tag, b in items:
        t, sub, name = b.get("type") or "", b.get("subType") or "", b["name"]
        size = size_of(b) or 0
        if t == "WeaponPersonal":
            base = re.sub(r'\s*"[^"]+"', "", name).strip()
            key = (0, list(weapons).index(base), 0 if name == base else 1, name)
        elif t == "WeaponAttachment" and sub == "Magazine":
            owner = next((i for i, base in enumerate(weapons) if name.startswith(base)), None)
            key = (0, owner, 2, name) if owner is not None else (1, 0, 0, name)
        elif t.startswith("Char_Armor_") and t not in ("Char_Armor_Undersuit", "Char_Armor_Backpack"):
            group, part = armor_set(name)
            key = (2, group, part, name)
        elif t in ("Char_Armor_Undersuit", "Char_Armor_Backpack") or t.startswith("Char_Clothing"):
            key = (3, t, 0, name)
        elif t == "WeaponGun":
            key = (4, size, 0, shown_name(b))
        elif t in COMPONENT:
            key = (5, COMPONENT_ORDER.index(t), size, name)
        elif t in LATER:
            key = (6, LATER.index(t), size, name)
        else:
            key = (7, t, size, name)
        keyed.append((tuple(str(k) if not isinstance(k, int) else "%06d" % k for k in key), tag, b))
    lines, rows = [], []
    for _k, tag, b in sorted(keyed, key=lambda x: x[0]):
        text = "• " + shown_name(b)
        r = row(tag)
        lines.append("{I%d|%s}" % (r if r is not None else -1, text))
        rows.append(r)
    return lines, rows


def owned_phrase(rows):
    return "{O%s}" % rows_token(rows) if rows else ""


def count_phrase(n, chance):
    parts = []
    if n > 1:
        parts.append("One of %d" % n)
    if chance < 0.999:
        parts.append("%d %% chance" % round(chance * 100))
    return (" · " + " · ".join(parts)) if parts else ""


def ranks_phrase(names):
    return names[0] if len(names) == 1 else ", ".join(names[:-1]) + " and " + names[-1]


def only_these_pay(ranks):
    """'Only the Contractor (750) variant pays out'"""
    return ("Only the %s variants pay out" if len(ranks) > 1 else "Only the %s variant pays out") \
        % ranks_phrase([rank_alone(r) for r in ranks])


# --- what tells variants apart ---------------------------------------------------
# Pyro's contract regions, in the planets' names: the location tags a region's
# contracts search for are carried by these starmap objects (4.10) -
# the same places CraftingData's system column names
REGION_PLACES = {"A": ["Pyro I", "Monox"], "B": ["Bloom"], "C": ["Pyro IV", "Pyro V"], "D": ["Terminus"]}
SYSTEMS = ("Stanton", "Pyro", "Nyx")


def places_of(regions):
    return " · ".join(p for x in sorted(regions) for p in REGION_PLACES[x])


def disjoint(sets):
    return all(s for s in sets) and all(not (a & b) for i, a in enumerate(sets) for b in sets[i + 1:])


def split_camel(token):
    return re.sub(r"(?<=[a-z])(?=[A-Z])", " ", token)


def title_labels(groups):
    """The titles, where each group of contracts goes by one title of its own
    - what the player sees - less the words all of them start with"""
    titles = [{r["title"] for r in g} for g in groups]
    if not all(len(t) == 1 for t in titles) or not disjoint(titles):
        return None
    titles = [next(iter(t)) for t in titles]
    if any("~mission(" in t or not t.strip() for t in titles):
        return None
    head = titles[0]
    for t in titles[1:]:
        while not t.startswith(head):
            head = head[:-1]
    cut = head.rfind(": ") + 2 if ": " in head else 0
    return [t[cut:].strip() for t in titles]


def systems_of(r):
    return {s for s in SYSTEMS if re.search(r"(^|_|/)%s(_|/|$)" % s, r["debug"])}


def contract_words(group, everyone):
    """Who offers these contracts and where, in names the player knows, as
    far as it sets them apart from the description's other contracts:
    'BitZeros · Dead Saints in Nyx'"""
    parts = []
    facs = sorted({r["faction"] for r in group if r["faction"]})
    if facs and len({r["faction"] for r in everyone}) > 1:
        parts.append(" · ".join(facs))
    regs = {m for r in group for m in re.findall(r"Pyro_Region([A-D])", r["debug"])}
    if regs and len({m for r in everyone for m in re.findall(r"Pyro_Region([A-D])", r["debug"])}) > 1:
        place = places_of(regs)
    else:
        found = set().union(*[systems_of(r) for r in group])
        place = " · ".join(s for s in SYSTEMS if s in found) \
            if found and len(set().union(*[systems_of(r) for r in everyone])) > 1 else ""
    if place:
        parts.append(("in " + place) if parts else place)
    return " ".join(parts)


LABEL_MAX = 36     # a group's label, so that its line stays whole in the mobiGlas panel

OFFERED_WORDS = {"board": "Board", "mobiglas": "mobiGlas", "notice": "Notice board"}
PLACES = ("Planet", "Space")
# How a group names a part its contracts differ in: the goods as a list, the
# way one order lists its own ('Quantainium · Riccite · Stileron'), the rest
# as alternatives ('HRT/VHRT')
PART_JOINS = (" · ", "/", "/", "/")
GRADE = re.compile(r"\s*\(Grade \w+\)$")     # 'Irradiated Valakkar Pearl (Grade AAA)': one thing to a player


def risk_word(key):
    """A bounty's risk as its title and briefing show it (~mission(Danger)),
    short the way players write it: 'Very High-Risk Target' is VHRT; the
    plain words of other contracts ('High') are 'High risk'"""
    text = game.get(real_key(key), "").strip()
    if text.endswith("Target"):
        return "".join(w[0] for w in re.split(r"[\s-]+", text) if w)
    return text + " risk" if text else ""


def seen_parts(r):
    """What the player sees of a contract, in the order a label names it:
    what it asks for, where it is taken up (a guild's board or the mobiGlas),
    its risk, and whether its target is on a planet or in space (the
    contract's name: the game names neither in a title)"""
    facts = facts_of.get(r.get("contract"), {})
    tokens = set(re.split(r"[_/]", r["debug"]))
    return [" · ".join(dict.fromkeys(GRADE.sub("", w) for w in facts.get("wants", []))),
            OFFERED_WORDS.get(facts.get("offered", ""), ""),
            "/".join(dict.fromkeys(w for w in (risk_word(k) for k in facts.get("danger", [])) if w)),
            next((p for p in PLACES if p in tokens), "")]


def seen_labels(groups):
    """Labels out of seen_parts, each part named only where groups would
    share a label without it: 'Board · HRT · Planet', 'mobiGlas · VLRT',
    'Pouchweed'. None where groups still share one, or one runs long"""
    parts = []
    for g in groups:
        per_part = zip(*[seen_parts(r) for r in g])
        parts.append([join.join(sorted(set(values) - {""})) for join, values in zip(PART_JOINS, per_part)])
    labels = [[] for _ in groups]
    for f in range(len(parts[0])):
        sharing = defaultdict(list)          # the label so far -> the groups with it
        for i, label in enumerate(labels):
            sharing[tuple(label)].append(i)
        for members in sharing.values():
            if len(members) > 1 and len({parts[i][f] for i in members}) > 1:
                for i in members:
                    if parts[i][f]:
                        labels[i].append(parts[i][f])
    texts = [" · ".join(label) for label in labels]
    if any(not t or len(t) > LABEL_MAX for t in texts) or len(set(texts)) < len(texts):
        return None
    return texts


def token_labels(groups):
    """The words of the contracts' own names that only one group has - the
    ore of a mining order, the item a recovery is after - with the system
    names left out (they are not what sets such groups apart)"""
    def tokens(r):
        return {t for t in re.split(r"[_/]", r["debug"]) if t and t not in SYSTEMS and not t.isdigit()}
    unions = [set().union(*[tokens(r) for r in g]) for g in groups]
    labels = []
    for i, u in enumerate(unions):
        own = u - set().union(*[v for j, v in enumerate(unions) if j != i])
        if not own or len(own) > 4:
            return None
        labels.append(" · ".join(split_camel(x) for x in sorted(own)))
    if any(len(x) > LABEL_MAX for x in labels):
        return None
    return labels if len(set(labels)) == len(labels) else None


def variant_labels(groups):
    """(header phrase, one label per group) for lists that depend on the
    variant: the Pyro region, the system, the title, the rank, what the player
    sees of each (seen_labels) - whatever the game data shows to set the
    groups of contracts apart - or the words of the contract names"""
    regions = [{m for r in g for m in re.findall(r"Pyro_Region([A-D])", r["debug"])} for g in groups]
    if disjoint(regions):
        return "Depends on region", [places_of(s) for s in regions]
    systems = [set().union(*[systems_of(r) for r in g]) for g in groups]
    if disjoint(systems):
        return "Depends on system", [" · ".join(s for s in SYSTEMS if s in x) for x in systems]
    titles = title_labels(groups)
    if titles:
        return "Depends on contract", titles
    ranks = [{lowest_rank(r) for r in g} - {None} for g in groups]
    if disjoint(ranks):
        order = [lowest_rank(r) for g in groups for r in g]
        return "Depends on rank", [ranks_phrase([rank_alone(r) for r in sorted(s, key=order.index)]) for s in ranks]
    seen = seen_labels(groups)
    if seen:
        return "Depends on variant", seen
    tokens = token_labels(groups)
    if tokens:
        return "Depends on contract", tokens
    everyone = [r for g in groups for r in g]
    words = [contract_words(g, everyone) for g in groups]
    if all(words) and len(set(words)) == len(words):
        return "Depends on contract", words
    return "Depends on variant", None


KIND_WORD = [("WeaponPersonal", "Weapons"), ("WeaponAttachment", "Weapons"), ("Char_Armor_Undersuit", "Suits"),
             ("Char_Armor_Backpack", "Backpacks"), ("Char_Armor_", "Armor"), ("Char_Clothing", "Clothing"),
             ("WeaponGun", "Ship Weapons"), ("PowerPlant", "Power Plants"), ("Cooler", "Coolers"),
             ("Shield", "Shields"), ("QuantumDrive", "Quantum Drives"), ("Radar", "Radars"),
             ("WeaponMining", "Mining Lasers"), ("MiningModifier", "Mining Modules"),
             ("SalvageModifier", "Scraper Modules"), ("DockingCollar", "Fuel Nozzles"), ("Container", "Cargo"),
             ("Cargo", "Cargo")]
KIND_ORDER = ["Weapons", "Armor", "Suits", "Backpacks", "Clothing", "Ship Weapons", "Power Plants", "Coolers",
              "Shields", "Quantum Drives", "Radars", "Mining Lasers", "Mining Modules", "Scraper Modules",
              "Fuel Nozzles", "Cargo", "Other"]


def kinds_label(tags):
    """What a list is made of, in the player's words and in the order its
    lines come: 'Weapons · Armor', 'Radars · Mining Lasers'"""
    words = set()
    for tag in tags:
        t = (blueprints.get(tag) or {}).get("type") or ""
        words.add(next((w for p, w in KIND_WORD if t.startswith(p)), "Other"))
    words = sorted(words, key=KIND_ORDER.index)
    label = " · ".join(words)
    return label if len(words) <= 3 and len(label) <= 30 else "Mixed"


GENERIC = {"BP", "REWARDS", "REWARD", "MISSIONREWARD", "MISSIONREWARDS"}


def pool_words(name, others):
    """The words of a pool's name the other pools' names do not have:
    'BP_REWARDS_EckhartSecurityEscortShipsMed' among its siblings is 'Medium'"""
    def words(s):
        return re.findall(r"[A-Z]+(?![a-z])|[A-Z]?[a-z]+|\d+", s)
    everyone = set.intersection(*[set(words(o)) for o in others])
    own = [w for w in words(name) if w not in everyone and w not in GENERIC]
    text = " ".join({"Med": "Medium", "Plus": "+"}.get(w, w) for w in own)
    text = re.sub(r"\b(%s) (?=%s\b)" % ("|".join(SYSTEMS), "|".join(SYSTEMS)), r"\1 · ", text)   # 'Pyro · Nyx'
    text = re.sub(r"(\d+) to (\d+)", r"\1–\2", text).replace(" +", "+")
    return text[:1].upper() + text[1:]          # 'arms' of kap_combat_heavy_arms: 'Arms'


# The words of pool names a player knows: systems, difficulty, rank, the parts
# of an armor set. The others are the game's own names for its lists ('NYX
# Missionboard 32', 'RDC Generic') and never make a label
PLAIN_POOL_WORDS = set(SYSTEMS) | {"Easy", "Normal", "Medium", "Hard", "Very", "Extreme", "Rank",
                                   "Helmet", "Core", "Arms", "Legs", "Backpack"}


def plain(label):
    """Whether a label of a pool name's words (pool_words) says only what a
    player knows (PLAIN_POOL_WORDS, and figures)"""
    words = re.findall(r"[A-Za-z]+|\d+", label)
    return bool(words) and all(w in PLAIN_POOL_WORDS or w.isdigit() for w in words)


def distinct_labels(labels, names, context):
    """Labels made unique: lists made of the same kinds go by the words of
    their pool names ('Easy', 'Medium', 'Hard+', 'Rank 0–1'), and failing
    that, a number. context: the pool names to tell them apart from"""
    if len(set(labels)) == len(labels):
        return labels
    words = [pool_words(name, context) for name in names]
    words = [w if plain(w) else "" for w in words]
    out = [w if w and labels.count(label) > 1 else label for label, w in zip(labels, words)]
    if len(set(out)) == len(out):
        return out
    return ["%s %d" % (label, i) for i, label in enumerate(labels, 1)]


def paid_while_running(records):
    """Whether these contracts hand their blueprint out before they are
    completed, for the thing they want made: Wikelo's vehicle trades,
    Orison's large relief order"""
    return all(r["contract"] in entry_of and entry_of[r["contract"]]["mission"]["bpWhileRunning"] for r in records)


def block_from_data(key, records):
    """The description's list, from the contracts that use the description"""
    pools = OrderedDict()        # pool name -> {tags, chance}
    combos = OrderedDict()       # the pools one contract pays out of, together
    for r in records:
        combo = []
        for p in r["pools"]:
            pools.setdefault(p["poolName"], {"tags": p["items"], "chance": p["chance"], "ranks": []})
            if lowest_rank(r) and lowest_rank(r) not in pools[p["poolName"]]["ranks"]:
                pools[p["poolName"]]["ranks"].append(lowest_rank(r))
            combo.append(p["poolName"])
        combos.setdefault(tuple(combo), []).append(r)
    only_some = usage[key]["none"] > 0
    given = ["Given while the contract runs"] if paid_while_running(records) else []
    lines = []
    each = len(combos) == 1          # every contract pays out of all of them
    singles = each and len(pools) > 1 and all(len(p["tags"]) == 1 and p["chance"] >= 0.999 for p in pools.values())
    if len(pools) == 1 or singles:
        tags = [t for p in pools.values() for t in p["tags"]]
        body, rows = item_lines(tags)
        chance = min(p["chance"] for p in pools.values())
        head = " · All of these" if singles else count_phrase(len(rows), chance)
        if not rows:
            # 5.0: a pool can name a blueprint the game files do not have
            head = " · Unknown" + count_phrase(0, chance)
        lines.append("<EM4>BLUEPRINTS</EM4>" + head + owned_phrase(rows))
        lines += given
        if only_some:
            ranks = [x for p in pools.values() for x in p["ranks"]]
            lines.append(only_these_pay(ranks) if ranks else "Only some variants pay out")
        lines += body
        return NL + NL + NL.join(lines)
    names = list(pools)
    if each:
        # one contract, several lists: a blueprint out of each
        header = "One from each group"
        labels = distinct_labels([kinds_label(pools[p]["tags"]) for p in names], names, names)
        groups = [(label, pools[p]["tags"], pools[p]["chance"]) for label, p in zip(labels, names)]
    elif all(len(c) == 1 for c in combos):
        # one list per contract, which one depends on the variant
        header, labels = variant_labels(list(combos.values()))
        if not labels:
            labels = distinct_labels(["Variant"] * len(combos), [c[0] for c in combos], [c[0] for c in combos])
        groups = [(label, pools[c[0]]["tags"], pools[c[0]]["chance"]) for label, c in zip(labels, combos)]
    else:
        # several lists per contract, some of them only in some variants:
        # those named for the contracts that pay out of them, the ones every
        # variant pays out of for what they are made of
        header = "One per group that fits"
        shared = [p for p in names if all(p in c for c in combos)]
        varying = [p for p in names if p not in shared]
        sets = OrderedDict()             # which combos a varying list belongs to -> its lists
        for p in varying:
            sets.setdefault(tuple(c for c in combos if p in c), []).append(p)
        record_groups = [[r for c in s for r in combos[c]] for s in sets]
        if all(not (set(a) & set(b)) for i, a in enumerate(sets) for b in list(sets)[i + 1:]):
            vlabels = variant_labels(record_groups)[1]
        else:
            # a contract pays out of more than one of them: say who pays what
            vlabels = [contract_words(g, records) for g in record_groups]
            if not all(vlabels) or len(set(vlabels)) < len(vlabels):
                vlabels = variant_labels(record_groups)[1]
        if not vlabels:
            # the lists' own names ('Stanton', 'Pyro · Nyx'), where one list stands for each
            firsts = [ps[0] for ps in sets.values()]
            vlabels = distinct_labels(["Variant"] * len(sets), firsts, firsts)
        groups = []
        for vlabel, (s, ps) in zip(vlabels, sets.items()):
            # several lists in the same variants: by their own names ('Easy', 'Hard'), else by kinds
            inner = [""]
            if len(ps) > 1:
                inner = [pool_words(p, ps) for p in ps]
                if not all(plain(x) for x in inner) or len(set(inner)) < len(inner):
                    inner = distinct_labels([kinds_label(pools[p]["tags"]) for p in ps], ps, ps)
            for p, extra in zip(ps, inner):
                groups.append((vlabel + (" · " + extra if extra else ""), pools[p]["tags"], pools[p]["chance"]))
        for label, p in zip(distinct_labels([kinds_label(pools[p]["tags"]) for p in shared], shared, names), shared):
            groups.append((label, pools[p]["tags"], pools[p]["chance"]))
    rendered = [(label, item_lines(tags), chance) for label, tags, chance in groups]
    every_row = [r for _l, (_b, rows), _c in rendered for r in rows]
    lines.append("<EM4>BLUEPRINTS</EM4> · " + header + ("{A%s}" % rows_token(every_row) if every_row else ""))
    lines += given
    if only_some:
        lines.append("Only some variants pay out")
    for label, (body, rows), chance in rendered:
        lines.append("")                 # an empty line before each group
        if not rows:
            lines.append("<EM4>%s</EM4> · Unknown%s" % (label, count_phrase(0, chance)))
            continue
        lines.append("<EM4>%s</EM4>%s%s" % (label, count_phrase(len(rows), chance), owned_phrase(rows)))
        lines += body
    return NL + NL + NL.join(lines)


# --- the marks ----------------------------------------------------------------
marks = OrderedDict()                     # the game's key -> what is added to its value
report = defaultdict(int)
bp_by_title, bp_by_desc = defaultdict(list), defaultdict(list)
for r in bp_records:
    if told_by(r, "titleKey"):
        bp_by_title[told_by(r, "titleKey")].append(r)
    if told_by(r, "descKey"):
        bp_by_desc[told_by(r, "descKey")].append(r)

for key, records in bp_by_title.items():
    tags = sorted({t for r in records for p in r["pools"] for t in p["items"] if (blueprints.get(t) or {}).get("name")})
    tag = "[BP*]" if usage[key]["none"] > 0 else "[BP]"
    marks[key] = "{S}{T%s|%s}" % (rows_token([row(t) for t in tags]), tag)
    report["titles"] += 1
for key, records in bp_by_desc.items():
    marks[key] = block_from_data(key, records)
    report["descriptions"] += 1

# A [BP*] title over a variant that pays nothing: its own description says so,
# and which variant does ('They Will Be Missed [BP*]': its Neutral contract
# pays nothing, the Veteran one pays). Only where every contract using the
# description goes by such a title.
star_titles = {k for k in bp_by_title if usage[k]["none"] > 0}
desc_users = defaultdict(list)
for r in all_records:
    if told_by(r, "descKey"):
        desc_users[told_by(r, "descKey")].append(r)
for key, users in desc_users.items():
    if key in marks or usage[key]["bp"] > 0:
        continue
    titles = {real_key(r["titleKey"]) for r in users}
    if not titles or not titles <= star_titles:
        continue
    payers = [b for t in titles for b in bp_by_title[t]]
    ranks = [r for r in OrderedDict.fromkeys(lowest_rank(b) for b in payers) if r]
    mine = {lowest_rank(r) for r in users}
    if ranks and not mine & set(ranks):
        note = only_these_pay(ranks)
    else:
        note = "Another variant of this contract pays out"
    marks[key] = NL + NL + "<EM4>BLUEPRINTS</EM4> · None in this variant" + NL + note
    report["variants that pay nothing"] += 1

# --- what a contract is like: how hard, what it brings, where it goes --------
# How hard, in the game's own words: the step of a contract's mechanical-skill
# axis (<ContractDifficulty mechanicalSkill="Easy_PvE_only_action_3">), the one
# axis the game names in plain words - and the word community sites show for
# it (sccraftlab.com: Easy, Normal, Hard, VeryHard; 723 of 723 contracts the
# same). Where the contracts sharing a text differ, the easiest and the
# hardest ('Easy–Hard'). Only what has been released counts.
LEVEL_WORDS = {1: "Very easy", 2: "Very easy", 3: "Easy", 4: "Normal", 5: "Hard", 6: "Very hard", 7: "Extreme"}
LEVEL_ORDER = ["Very easy", "Easy", "Normal", "Hard", "Very hard", "Extreme"]


def level_words(users):
    words = sorted({LEVEL_WORDS[r["level"]] for r in users if r.get("level") in LEVEL_WORDS}, key=LEVEL_ORDER.index)
    if not words:
        return ""
    return words[0] if len(words) == 1 else words[0] + "–" + words[-1]


# What completing it brings, as the contract states it (gen_contracts_from_p4k.py,
# reputation_of, by the names the mobiGlas gives them) - three things the game
# keeps apart: Standing with the outfit, whose ranks a player climbs (Jr.
# Contractor, Sr. Contractor ...); a career's own ladder (Security, Hauling
# ...), which opens more of that career's contracts and no rank with the
# outfit; and Affinity with whoever gave it (Neutral, Liked, Exalted). Where
# the contracts sharing a text differ, the least and the most, 0 for those
# without it. A contract that states nothing (a career's names the ladder,
# not how much) leaves the text without it.
def stated_reps(users):
    reps = [r.get("rep") or {} for r in users]
    return reps if reps and all(reps) else []


def span(values):
    lo, hi = min(values), max(values)
    return figure(lo) if lo == hi else figure(lo) + "–" + figure(hi)


# Wikelo's own ladder, which the game calls Barter & Trade (New Customer to
# Very Best Customer), is his alone and no career: it goes by its name, as
# Standing and Affinity do - and from 5.0 a guild's own (Mercenary Guild,
# United Resource Workers ...), which a guild's contracts award beside the
# outfit's Standing. A title has each short beside the figure, careers too, as
# the description has them spelled out above it; a career missing here keeps
# its name in the title.
OWN_LADDERS = ("Standing", "Guild", "Barter & Trade", "Affinity")
TITLE_WORDS = {"Standing": "STD", "Guild": "GUILD", "Affinity": "AFF", "Barter & Trade": "B&T",
               "Security": "SEC", "Bounty Hunting": "BH", "Hauling": "HAUL"}


def what_it_brings(users):
    """[(heading, name, word, values)], Standing first, Affinity last: the
    description's heading and the name after the figure there, and the
    title's word - STD, AFF, SEC and the like, Career where the game gives
    the career no name"""
    reps = stated_reps(users)
    scopes = []
    for rep in reps:
        scopes += [scope for scope in rep if scope not in scopes]
    out = []
    for scope in ["Standing", "Guild", "Barter & Trade"] + sorted(s for s in scopes if s not in OWN_LADDERS) + ["Affinity"]:
        values = [rep.get(scope, 0) for rep in reps]
        if not any(values):
            continue
        if scope in OWN_LADDERS:
            out.append((scope.upper(), "", TITLE_WORDS.get(scope, scope), values))
        else:
            name = "" if "_" in scope else scope
            out.append(("CAREER", name, TITLE_WORDS.get(name, name) or "Career", values))
    return out


# The amounts a title names one by one. The game's list shows four lines of
# some 32 characters of a title and cuts the rest.
RANK_AMOUNTS_MAX = 4


def by_rank(users, values):
    """'100/400': what each rank's contracts bring (values: one per contract
    of `users`), lowest rank first, an amount said once - where every rank
    has one amount. The span where one has several, or they are too many"""
    of_rank = defaultdict(set)
    for r, value in zip(users, values):
        rank = lowest_rank(r)
        of_rank[rank.least if rank else 0].add(value)
    amounts = list(OrderedDict.fromkeys(min(own) for _least, own in sorted(of_rank.items())))
    if all(len(own) == 1 for own in of_rank.values()) and 1 < len(amounts) <= RANK_AMOUNTS_MAX:
        return "/".join(figure(v) for v in amounts)
    return span(values)


# In a title: STD for Standing, SEC for Security and so on, AFF for Affinity
def title_reps(users):
    return [by_rank(users, values) + " " + word for heading, name, word, values in what_it_brings(users)]


# In a description, a line each: STANDING 25, CAREER 500 Security, AFFINITY 50
def reputation_lines(users):
    return ["<EM4>%s</EM4> %s%s" % (heading, span(values), " " + name if name else "")
            for heading, name, word, values in what_it_brings(users)]


# --- the terms a contract comes with ---------------------------------------------
# A line each in a description, from what reputation.json says of the
# contracts sharing it (`entries`), "" where there is nothing to say. Where
# they differ, the least and the most, as above.
#
# COOLDOWN is the wait after completing one. The files have a wait after
# abandoning one too, but the game does not keep it, so nothing is said of it:
# in logs from before 5.0, 97 of 145 abandoned contracts were taken again
# before that wait was over, and none of 145 completed ones.
HOURS_FROM = 2 * 60           # minutes from which a wait is said in hours ...
DAYS_FROM = 2 * 24 * 60       # ... and in days


def wait_span(minutes):
    """'45 min', '2 h', '0–7 days': the least and the most of `minutes`, in
    the biggest unit both of them come out even in"""
    least, most = min(minutes), max(minutes)
    for limit, unit, word in ((DAYS_FROM, 24 * 60, "days"), (HOURS_FROM, 60, "h")):
        if most >= limit and least % unit == 0 and most % unit == 0:
            return "%s %s" % (span([least // unit, most // unit]), word)
    return span(minutes) + " min"


def cooldown_line(entries):
    minutes = [e["mission"]["cooldown"] for e in entries]
    return "<EM4>COOLDOWN</EM4> " + wait_span(minutes) if any(minutes) else ""


def rank_line(entries):
    """From the lowest rank one of them is offered at to the highest: 'and
    up' where the highest is the top of its ladder, else 'only' where the
    two are the same; nothing where everyone can take one"""
    ranges = [rank_range(e) for e in entries]
    lowest = min((low for low, _high in ranges), key=lambda r: r.least if r else 0, default=None)
    highest = max((high for _low, high in ranges if high), key=lambda r: r.least, default=None)
    everyone = not lowest or not lowest.least
    open_ended = highest is None or highest.top or not all(high for _low, high in ranges)
    if everyone and open_ended:
        return ""
    if open_ended:
        asked = rank_text(lowest) + " and up"
    elif highest == lowest or not highest.least:      # at 0: the first rank, also where no lowest is named
        asked = rank_alone(highest) + " only"
    elif everyone:
        asked = "Up to " + rank_text(highest)
    else:
        asked = "%s to %s" % (rank_text(lowest), rank_text(highest))
    return "<EM4>RANK</EM4> " + asked


def region_line(entries):
    """Pyro's regions they run in; nothing where they name all four, whatever
    the other variants say"""
    regions = {e["mission"]["region"] for e in entries}
    named = regions - {""}
    if not named or named == set(REGION_PLACES):
        return ""
    return "<EM4>REGION</EM4> Pyro (%s)%s" % (places_of(named), " (some variants)" if "" in regions else "")


def buy_in_line(entries):
    prices = [e["mission"]["buyIn"] for e in entries]
    return "<EM4>BUY-IN</EM4> %s aUEC" % span(prices) if any(prices) else ""


def sharing_line(entries):
    kept = sum(e["mission"]["shareable"] is False for e in entries)      # None: the files do not say
    if not kept:
        return ""
    return "<EM4>CANNOT BE SHARED</EM4>" + (" %d of %d variants" % (kept, len(entries)) if kept < len(entries) else "")


def once_line(entries):
    return "<EM4>ONCE ONLY</EM4>" if entries and all(e["mission"]["onceOnly"] for e in entries) else ""


def term_lines(users):
    """The lines that apply, in the order they stand. (all_contract_keys.json
    lists each handler beside its contracts; it has no entry and no terms.)"""
    entries = [entry_of[r["contract"]] for r in users if r.get("contract") in entry_of]
    kinds = (cooldown_line, rank_line, region_line, buy_in_line, sharing_line, once_line)
    return [line for line in (kind(entries) for kind in kinds) if line]


# Every description of a contract gets a few lines above its
# blueprints where it has them: the word and the most enemy ships any of the
# contracts using it puts up at once (enemy groups only), then what it brings
# and its terms.
def difficulty_lines(users):
    words = level_words(users)
    ships = max([r.get("ships") or 0 for r in users] or [0])
    lines = []
    if words:
        line = "<EM4>DIFFICULTY</EM4> " + words
        if ships:
            line += " · Up to %d enemy ship%s at a time" % (ships, "" if ships == 1 else "s")
        lines.append(line)
    elif ships:
        lines.append("<EM4>ENEMY SHIPS</EM4> Up to %d at a time" % ships)
    lines += reputation_lines(users) + term_lines(users)
    return NL.join(lines)


title_users = defaultdict(list)
for r in all_records:
    if told_by(r, "titleKey"):
        title_users[told_by(r, "titleKey")].append(r)
for key, users in desc_users.items():
    line = difficulty_lines(users)
    # (Hockrow's hard black box runs name their title as their description too)
    if not line or not game[key].strip() or key in title_users:
        continue
    marks[key] = NL + NL + line + marks.get(key, "")
    report["descriptions with difficulty, reputation or terms"] += 1


# Where a contract goes: where it picks something up - or finds what it brings
# away - and where it drops it off, by the tokens the contract names its stops
# with (gen_contracts_from_p4k.py, stop_tokens); the game fills the places in
# ('Lorville > Area18'). Where it has more stops than the one named, ', ...'
# says so - its briefing lists them all. The token has to be one every
# contract going by the title names; where the title names one end already
# ('Inter-Outpost Delivery at ~mission(Destination)'), only the other.
def stop_token(lists, first):
    if all(first in stops for stops in lists):
        return first
    shared = set(lists[0]).intersection(*lists[1:])
    return sorted(shared)[0] if shared else ""


def route_of(key, users):
    drops = [r.get("to") or [] for r in users]
    picks = [r.get("from") or [] for r in users]
    if not all(drops):
        return ""
    drop = stop_token(drops, "Destination")
    if not drop:
        return ""
    to = "~mission(%s|Name)" % drop + (", ..." if any(len(d) > 1 for d in drops) else "")
    title = game[key].lower()
    named_drop = "~mission(%s" % drop.lower() in title
    if not any(picks):
        # nothing picked up on the way: the player brings it (a refined-ore order)
        return "" if named_drop else "to " + to
    if not all(picks):
        return ""
    pick = stop_token(picks, "Location")
    if not pick:
        return ""
    frm = "~mission(%s|Name)" % pick + (", ..." if any(len(p) > 1 for p in picks) else "")
    named_pick = "~mission(%s" % pick.lower() in title
    if named_drop and named_pick:
        return ""
    if named_drop:
        return "from " + frm
    if named_pick:
        return "to " + to
    return frm + " > " + to


ROUTE_TOKEN = re.compile(r"~mission\((?:Location|Destination|Pickup|Dropoff)\w*\|Name\)")
for key, users in title_users.items():
    if not game[key].strip():
        continue
    parts = []
    words = level_words(users)
    if words:
        parts.append(words)
        report["titles with difficulty"] += 1
    reps = title_reps(users)
    if reps:
        parts += reps
        report["titles with reputation or affinity"] += 1
        report["  ... by rank"] += any("/" in rep for rep in reps)
    route = route_of(key, users)
    if route:
        parts.append(route)
        report["titles with where they go"] += 1
        if " > " in route:
            report["  ... from and to"] += 1
        if ", ..." in route:
            report["  ... with more stops"] += 1
    if not parts:
        continue
    tag = marks.get(key, "")
    marks[key] = "{S}· " + " · ".join(parts) + (" " + tag[3:] if tag.startswith("{S}") else tag)


# --- what a contract is sure to pay out of ---------------------------------------
# For BlueprintLibrary: while one of its blueprints is missing, a contract that
# pays out blueprints gives one every time it is completed, and once it has
# none left it gives nothing - so completing one and getting nothing says
# everything it could have given is owned already. Measured on 4.10 logs:
# 42 of 42 such completions paid, and the ones that paid nothing had nothing
# left to give. Before 4.10 it did not hold.
#
# Only where it is sure, by the English title the log shows: every contract
# going by that title pays out blueprints (a Neutral variant that pays
# nothing would make "nothing" mean nothing), every pool of every variant
# rolls at 100 % (Additional Resources For Research rolls 25 %), and the
# variant being unknown - a region's pool, a rank's - what is certain is only
# what every variant pays out of: their overlap.
bp_by_key = defaultdict(list)
for r in bp_records:
    if real_key(r["titleKey"]):
        bp_by_key[real_key(r["titleKey"])].append(r)
users_of_text = defaultdict(list)
for r in all_records:
    k = real_key(r["titleKey"])
    if k and game[k].strip():
        users_of_text[game[k].strip()].append(r)
payouts = OrderedDict()
payout_source = {}                       # pattern -> the title text it stands for
for text in sorted(users_of_text):
    users = users_of_text[text]
    if "%" in text or any(not r["bp"] for r in users):
        continue
    variants = [b for k in sorted({real_key(r["titleKey"]) for r in users}) for b in bp_by_key.get(k, [])]
    sure = None
    for v in variants:
        if not v["pools"] or any(abs(float(pool.get("chance", 0)) - 1.0) > 1e-6 for pool in v["pools"]):
            sure = None
            break
        rows = {row(t) for pool in v["pools"] for t in pool["items"]} - {None}
        sure = rows if sure is None else sure & rows
    if sure:
        # the places and people the game fills in at run time match anything
        pattern = re.sub(r"~\w+\([^)]*\)", "{*}", text)
        payouts[pattern] = sorted(sure)
        payout_source[pattern] = text


def pattern_matches(pattern, title):
    """ContractScan::titleMatches: {*} stands for anything, case aside"""
    pat, tit = pattern.lower(), title.lower()
    parts = pat.split("{*}")
    if len(parts) == 1:
        return pat == tit
    if not tit.startswith(parts[0]):
        return False
    at = len(parts[0])
    for middle in parts[1:-1]:
        k = tit.find(middle, at)
        if k < 0:
            return False
        at = k + len(middle)
    return len(tit) >= at + len(parts[-1]) and tit.endswith(parts[-1])


# A title with a place or a name in it has to be one the log cannot mistake
# for another contract's: eight letters of its own at least ("{*}" alone
# stood for every title there is), and no other title, its own places filled
# in, that it would match ("{*} needs help" and a contract of that name that
# pays nothing would make the guess wrong)
rendered = {t: re.sub(r"~\w+\([^)]*\)", "X", t) for t in users_of_text}
for pattern in list(payouts):
    if "{*}" in pattern and len(re.sub(r"[^0-9A-Za-z]", "", pattern.replace("{*}", ""))) < 8:
        del payouts[pattern]
        report["payouts too vague"] += 1
        continue
    if "{*}" in pattern and any(other != payout_source[pattern] and pattern_matches(pattern, shown)
                                for other, shown in rendered.items()):
        del payouts[pattern]
        report["payouts matching another title"] += 1
report["sure payouts"] = len(payouts)

# --- ...and by the very contract --------------------------------------------------
# The log names the contract a mission runs on when it is taken:
#   Creating objective marker: missionId [..], generator name
#   [CitizensForProsperity_DestroyItems], contract
#   [CFP_Pyro_RegionA_Rank0_VE_1AsteroidBase_Criminals_Sabotage], ...
# With the variant known, what is sure is all of its own pools, not the
# overlap of every variant of the title. Disable Outlaw Stronghold at ... pays
# out of one pool in Pyro I, Monox and Bloom and out of another in Pyro IV,
# Pyro V and Terminus, with nothing in common: by the title nothing is sure,
# by the variant its whole pool is. The other rules stay: every pool at
# 100 %, and a name the log cannot tell from one that pays nothing (the same
# generator and debug name twice in a file) is not sure.
records_of_contract = defaultdict(list)
for r in all_records:
    if r.get("contract"):
        records_of_contract[r["contract"]].append(r)
bp_of_contract = defaultdict(list)
for r in bp_records:
    if r.get("contract"):
        bp_of_contract[r["contract"]].append(r)
variant_payouts = OrderedDict()
for key in sorted(bp_of_contract):
    if any(not r["bp"] for r in records_of_contract.get(key, [])):
        continue
    sure = None
    for v in bp_of_contract[key]:
        if not v["pools"] or any(abs(float(pool.get("chance", 0)) - 1.0) > 1e-6 for pool in v["pools"]):
            sure = None
            break
        rows = {row(t) for pool in v["pools"] for t in pool["items"]} - {None}
        sure = rows if sure is None else sure & rows
    if sure:
        variant_payouts[key] = sorted(sure)
report["sure payouts by contract"] = len(variant_payouts)


# --- only additions of these kinds, and tokens GameTexts.cpp can read -------------
HEADINGS = ("DIFFICULTY", "ENEMY SHIPS", "STANDING", "GUILD", "BARTER & TRADE", "CAREER", "AFFINITY", "COOLDOWN",
            "RANK", "REGION", "BUY-IN", "CANNOT BE SHARED", "ONCE ONLY", "BLUEPRINTS")
TOKEN = re.compile(r"\{S\}|\{I-?\d+\|[^{}]*\}|\{[OA]\d+:[\d,]*\}|\{T\d+:[\d,]*\|[^{}]*\}")
for key, text in marks.items():
    literal = TOKEN.sub("", text)
    assert "{" not in literal and "}" not in literal, key
    assert text.startswith("{S}· ") or "[BP" in text or any("<EM4>%s</EM4>" % h in text for h in HEADINGS), key
    # the game's tokens only as the stops of a route, and nothing of a pack's
    assert "Rep]" not in text and "Reputation" not in text, key
    assert "~mission(" not in ROUTE_TOKEN.sub("", text), key
for heading in HEADINGS:
    report["with " + heading] = sum("<EM4>%s</EM4>" % heading in text for text in marks.values())


def esc(s):
    return s.replace("\\", "\\\\").replace('"', '\\"')


with io.open(out_path, "w", encoding="utf-8", newline="\n") as f:
    w = f.write
    w("#pragma once\n")
    w("// The marks Bedrock adds to the game's contract texts - GENERATED by\n")
    w("// gen_game_texts.py, do not edit by hand. See GameTexts.h for what the\n")
    w("// tokens in them mean and how they come together with the game's global.ini.\n\n")
    w("namespace SCMiner {\n\n")
    w("struct GameTextMark {\n")
    w("    const char* key;      // the game's key, as its global.ini spells it\n")
    w("    const char* text;     // what is added to its value, with tokens\n")
    w("};\n\n")
    w("inline const GameTextMark GAME_TEXT_MARKS[] = {\n")
    for key, text in marks.items():
        w('    {"%s", "%s"},\n' % (esc(key), esc(text)))
    w("};\n")
    w("inline constexpr int GAME_TEXT_MARK_COUNT = %d;\n\n" % len(marks))
    w("// What a contract is sure to pay out of, by the English title the log\n")
    w("// gives it ({*} where the game fills in a place or a name): the rows of\n")
    w("// CRAFT_BLUEPRINTS every variant of it pays out of at 100 %. Completing it\n")
    w("// and getting no blueprint means they are all owned - see BlueprintLibrary.\n")
    w("struct ContractPayout {\n")
    w("    const char* title;    // in CONTRACT_VARIANT_PAYOUTS the contract, \"generator/debug\"\n")
    w("    const char* rows;     // \"12,57,300\"\n")
    w("};\n\n")
    w("inline const ContractPayout CONTRACT_PAYOUTS[] = {\n")
    for title, rows in payouts.items():
        w('    {"%s", "%s"},\n' % (esc(title), ",".join(str(r) for r in rows)))
    w("};\n")
    w("inline constexpr int CONTRACT_PAYOUT_COUNT = %d;\n\n" % len(payouts))
    w("// The same by the very contract, as the objective marker in Game.log names\n")
    w("// it when it is taken (\"generator/debug\", sorted byte by byte): the rows\n")
    w("// all of its own pools pay out of, every pool at 100 %. Where the log names\n")
    w("// the contract this counts, and the title only where it does not.\n")
    w("inline const ContractPayout CONTRACT_VARIANT_PAYOUTS[] = {\n")
    for key, rows in variant_payouts.items():
        w('    {"%s", "%s"},\n' % (esc(key), ",".join(str(r) for r in rows)))
    w("};\n")
    w("inline constexpr int CONTRACT_VARIANT_PAYOUT_COUNT = %d;\n\n" % len(variant_payouts))
    w("}  // namespace SCMiner\n")
print("%d marks: %s" % (len(marks), ", ".join("%d %s" % (v, k) for k, v in report.items())))
