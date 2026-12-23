"""Builds the "which contract drops this blueprint" table straight from the
game files, so nothing here depends on someone else's export.

    gen_contracts_from_p4k.py <extract-dir> <global.ini> <contracts.json> [reference.json]

The chain, all of it inside the unpacked game database:

    records/contracts/contractgenerator/<guild>/<faction>/*.xml
        <CareerContract debugName minStanding titleKey ...>
          <BlueprintRewards chance blueprintPool="POOL-GUID" />
    records/crafting/blueprintrewards/**/*.xml
        <BlueprintPoolRecord __ref="POOL-GUID">
          <BlueprintReward weight blueprintRecord="BP-GUID" />
    records/crafting/blueprints/**/*.xml
        <...Record.BP_CRAFT_xyz __ref="BP-GUID">          -> the tag we key on

A contract in there can be gigabytes long - 4.9 GB in 5.0, one list written
out over and over. Such a one is read by its two ends (see read_generator),
and the run needs under 200 MB.

Titles come from Data/Localization/english/global.ini - the game's own, out
of the same build's Data.p4k - where a key like
headhunters_eliminateall_cfp_M_title_001 reads

    ~mission(Location) has been greenlit

- a template with placeholders, cleaned up below. Not a community language
pack's in its place: a pack writes into the titles and briefings what the
game does not ("[150 Rep] [BP]*", "Reputation Awarded: 150", lists of
blueprint pools), names some items its own way, and does not know the
contracts of a build newer than itself. What a contract awards in
reputation is read out of the contracts themselves (see reputation_of).

Two more outputs, each written only when its environment variable names a
file - for gen_game_texts.py, which marks the game's own texts:
    BP_CONTRACT_KEYS   one record per contract with blueprints: its title and
                       description keys, debug name, rank, faction, pools
    ALL_CONTRACT_KEYS  one record per contract of every contract file, with
                       or without blueprints - a title shared with contracts
                       that pay nothing is told apart from one that always pays
and one for gen_crafting.py, which turns it into the planner's ranks:
    REPUTATION_JSON    the reputation ladders, the outfits, and per contract -
                       by the names Game.log knows it by - its title, the
                       rank it asks for, what completing it awards, for a
                       gathering order what it wants brought (see the end),
                       and the facts the Missions window and the game's own
                       texts tell of it ("mission", see mission_facts)
"""
import io, json, os, re, sys, collections, functools

extract, ini_path, out = sys.argv[1], sys.argv[2], sys.argv[3]
reference = sys.argv[4] if len(sys.argv) > 4 else None
records = os.path.join(extract, "Data", "libs", "foundry", "records")


def read(path):
    return io.open(path, encoding="latin-1", errors="replace").read()


def attribute(tag, name):
    m = re.search(r'\s%s="([^"]*)"' % name, tag)
    return m.group(1) if m else ""


def walk(sub):
    root = os.path.join(records, sub)
    for base, _dirs, files in os.walk(root):
        for f in files:
            if f.lower().endswith(".xml"):
                yield os.path.join(base, f)


# ---- difficulty profiles ---------------------------------------------------
# The game does not leave "how hard is this" to a guess: every contract names
# a profile that weights the four axes. Five of them exist; General is by far
# the most used. The weights of the others do not add up to one, so the score
# is the weighted average - which keeps it on the same 1 to 7 scale as the
# axes themselves.
difficulty_profiles = {}
for _dir, _sub, _files in os.walk(os.path.join(extract, "Data", "libs", "foundry", "records",
                                               "contracts", "contractdifficultyprofiles")):
    for _fn in _files:
        if not _fn.endswith(".xml"):
            continue
        _s = io.open(os.path.join(_dir, _fn), encoding="utf-8", errors="replace").read()
        _ref = re.search(r'__ref="([0-9a-f-]+)"', _s)
        if not _ref:
            continue
        _w = {}
        for _axis in ("mechanicalSkill", "mentalLoad", "riskOfLoss", "gameKnowledge"):
            _m = re.search(_axis + r'Weight="([\d.]+)"', _s)
            if _m:
                _w[_axis] = float(_m.group(1))
        if _w:
            difficulty_profiles[_ref.group(1)] = _w
print(f"{len(difficulty_profiles)} difficulty profiles")


def axis_words(raw):
    """"Ship_could_get_damaged_Could_lose_cargo_4" -> "ship could get damaged,
    could lose cargo". The game writes the meaning into the name; only the
    step number and the underscores have to go."""
    s = re.sub(r"_\d+$", "", raw or "").replace("_", " ").strip()
    # The name runs two clauses together, the second starting on a capital:
    # "Ship_could_get_damaged_Could_lose_cargo". Only the FIRST such boundary
    # is a clause break - "and Ship die" is one clause, not two - and an
    # all-caps word (PvE, FPS) is an abbreviation, not a new sentence.
    m = re.search(r"(?<=[a-z]) (?=[A-Z][a-z])", s)
    if m:
        s = s[:m.start()] + ", " + s[m.end():m.end() + 1].lower() + s[m.end() + 1:]
    # A plain capitalised word inside the sentence is just the game's file
    # naming ("and Ship die"); an all-caps one is an abbreviation and stays.
    s = " ".join(w.lower() if re.match(r"^[A-Z][a-z]+$", w) else w for w in s.split())
    return s[:1].lower() + s[1:] if s else ""


# ---- what a contract is like, for any contract -------------------------------
# A group of ships is on whichever side the mission variable it fills says:
# CargoShip_BP, EscortShip_BP, AlliedSpawnDescriptions_BP are the player's to
# protect or meet, SalvageSpawnDescription_BP is a wreck. The spawn tags name
# no side (they are GUIDs the dump does not resolve), so the variable is all
# there is to go by. A refuelling run's TargetSpawnDescriptions is the ship
# to refuel; an ambush's is the one to shoot.
NOT_ENEMIES = re.compile(r"^(CargoShip|RecipientShip\d*|EscortShip|AttackedShip\w*|Allied\w*|Friendly\w*|"
                         r"Salvage\w*|DecoyProbe|FakeShip|ShipToBoard|BoardedShip|HeistShip)$")


def enemy_ships(block):
    """How many enemy ships the contract puts up at once: the most any one of
    its hostile ship groups spawns together"""
    refuelling = "RecipientShip" in block
    most = 0
    for part in re.split(r"(?=<MissionProperty\s)", block):
        m = re.match(r'<MissionProperty\s+missionVariableName="([^"]*)"', part)
        if not m:
            continue
        role = re.sub(r"_BP$", "", m.group(1)).split("_")[-1]
        if NOT_ENEMIES.match(role) or (refuelling and role == "TargetSpawnDescriptions"):
            continue
        for amount in re.findall(r'<SpawnDescription_Ship concurrentAmount="(\d+)"', part):
            most = max(most, int(amount))
    return most


# Where a contract takes the player: every stop is a location property of its
# own, and its extendedTextToken is the name the game fills the place in by,
# in briefings and titles alike:
#   <MissionProperty missionVariableName="PickupLocation_BP1" extendedTextToken="Location">
# Things are picked up (or found and brought away) at PickupLocation...,
# MissionLocation... (a cargo recovery's wreck, a salvage job's field) and
# dropped off at DropoffLocation... / DropOffLocation... / EndingLocation. The
# first pick-up is Location nearly everywhere, the first drop-off Destination;
# more stops are Location1-3 / Destination1-3, as the game's own stop lists
# (HaulCargo_3_SingleToMultiToken) name them. A combat wave's location
# (BP_MissionLocation_Wave1) or a defended one is not a stop.
PICKUP_VAR = re.compile(r"^(?:BP_)?(?:Pickup|Mission)Location\d*(?:_BP\d*)?$")
DROPOFF_VAR = re.compile(r"^(?:Drop[oO]ffLocation\d*(?:_BP\d*)?|EndingLocation)$")


def stop_tokens(block):
    """The tokens of a contract's pick-ups and drop-offs, in file order"""
    picks, drops = [], []
    for part in re.split(r"(?=<MissionProperty\s)", block):
        m = re.match(r'<MissionProperty\s+missionVariableName="([^"]*)"\s+extendedTextToken="([^"]*)"', part)
        if not m or "<MissionPropertyValue_Location" not in part[:400]:
            continue
        var, token = m.group(1), m.group(2)
        if PICKUP_VAR.match(var) and token not in picks:
            picks.append(token)
        elif DROPOFF_VAR.match(var) and token not in drops:
            drops.append(token)
    return picks, drops


def contract_facts(block):
    """How hard the contract is - the four axes, the hardest of them, the
    game's own weighting of them into one figure, the mechanical-skill step the
    game's own words go by (Easy_PvE_only_action_3) and the risk axis in words -
    how many enemy ships it puts up at once, and where it picks up and drops off"""
    axes = {}
    dm = re.search(r"<ContractDifficulty[^>]*>", block)
    if dm:
        # <ContractDifficulty mechanicalSkill="Normal_PvE_only_action_4" ...>:
        # four axes, each ending in its step
        for axis in ("mechanicalSkill", "mentalLoad", "riskOfLoss", "gameKnowledge"):
            am = re.search(axis + r'="([^"]*)"', dm.group(0))
            if not am:
                continue
            step = re.search(r"_(\d+)$", am.group(1))
            if step:
                axes[axis] = int(step.group(1))
    score = 0.0
    risk_words = ""
    if dm and axes:
        pm = re.search(r'difficultyProfile="([0-9a-f-]+)"', dm.group(0))
        weights = difficulty_profiles.get(pm.group(1) if pm else "", {})
        total = sum(weights.get(a, 0.0) for a in axes)
        if total > 0:
            score = sum(axes[a] * weights.get(a, 0.0) for a in axes) / total
        else:
            score = sum(axes.values()) / float(len(axes))
        rm = re.search(r'riskOfLoss="([^"]*)"', dm.group(0))
        risk_words = axis_words(rm.group(1)) if rm else ""
    picks, drops = stop_tokens(block)
    return {"axes": axes, "difficulty": max(axes.values()) if axes else 0, "score": round(score, 1),
            "level": axes.get("mechanicalSkill", 0), "risk": risk_words, "ships": enemy_ships(block),
            "from": picks, "to": drops}


# ---- blueprint GUID -> readable name --------------------------------------
# (filled from the blueprint dump when one is passed in, so the pool siblings
# can be named rather than shown as BP_CRAFT_ tags)
contract_records = []   # one per contract with blueprints
all_records = []        # one per contract, with or without
tag_name = {}
names_file = os.environ.get("SIGCOMP_BLUEPRINT_NAMES", "")
if names_file and os.path.exists(names_file):
    for b in json.load(io.open(names_file, encoding="utf-8")):
        if b.get("tag") and b.get("name"):
            tag_name[b["tag"]] = b["name"]

# ---- blueprint GUID -> tag ------------------------------------------------
guid_to_tag = {}
for path in walk(os.path.join("crafting", "blueprints")):
    text = read(path)
    # (most are BP_CRAFT_..., a few are not: BP_HRST_LaserScatterGun_S2)
    m = re.search(r'<CraftingBlueprintRecord\.(\w+)[^>]*__ref="([0-9a-f-]{36})"', text)
    if m:
        guid_to_tag[m.group(2)] = m.group(1)
print(f"{len(guid_to_tag)} blueprints with a tag")

# ---- pool GUID -> [blueprint GUIDs with weight] --------------------------
pools = {}
for path in walk(os.path.join("crafting", "blueprintrewards")):
    text = read(path)
    m = re.search(r'__ref="([0-9a-f-]{36})"', text)
    if not m:
        continue
    entries = [(g, float(w or 1)) for w, g in
               re.findall(r'<BlueprintReward weight="([\d.]*)"\s+blueprintRecord="([0-9a-f-]{36})"', text)]
    if entries:
        name = re.search(r"<BlueprintPoolRecord\.(\w+)", text)
        pools[m.group(1)] = (entries, name.group(1) if name else "")
print(f"{len(pools)} blueprint pools")

# ---- contract templates: where a title hides when the contract has none --
# A contract can carry its own <ContractStringParam param="Title">, and most
# do. The ones that do not inherit it from the TEMPLATE they are built on,
# where it sits in the display block instead:
#   <contractDisplayInfo><ContractDisplayInfo ...>
#     <displayString><LocID value="@Hockrow_FacilityDelve_P3M1_title" />
# Without this, ten contracts fall back to their debug name
# ("Hockrow_FacilityDelve_P3MM_Repeat" instead of "Jorrit Dossier: Project
# Hyperion").
# A key is everything up to the closing quote: a few hold a hyphen
# (cfp_defend-criminals_title_001, CleanAir_Defense-Milestone1_title), and
# one cut at it matched nothing - the contract fell back to its
# template's title, and where that had none, to its debug name.
template_titles = {}
template_names = {}      # the record's own name: "ItemResourceGathering_Generic", "HaulCargo_AtoB_Override"


def template_files():
    """Every contract template: the folder of them, and the few that sit
    elsewhere - AssistShipInCombat in contracts/, SOO2_Intro in the records'
    own root, and from 5.0 ItemResourceGathering_Generic_NyxPlanet in
    contracts/ (Shubin's orders on Nyx I: without it they named nothing to
    gather)"""
    for path in walk(os.path.join("contracts", "contracttemplates")):
        yield path
    for sub in ("contracts", ""):
        root = os.path.join(records, sub)
        for f in sorted(os.listdir(root)):
            if f.lower().endswith(".xml"):
                yield os.path.join(root, f)


for path in template_files():
    text = read(path)
    ref = re.search(r'__ref="([0-9a-f-]{36})"', text)
    if not ref:
        continue
    root = re.match(r"\s*<\w+\.(\w+)", text)
    if root:
        template_names[ref.group(1)] = root.group(1)
    info = re.search(r"<contractDisplayInfo>.*?</contractDisplayInfo>", text, re.S)
    if not info:
        continue
    ids = [k for k in re.findall(r'<LocID value="@?([^"\s]+)"', info.group(0))
           if not k.startswith("LOC_")]
    if ids:
        template_titles[ref.group(1)] = ids[0]
print(f"{len(template_titles)} contract templates carry a title of their own")

# ---- titles --------------------------------------------------------------
titles = {}
# Keys sometimes carry a suffix after a comma (name,P=...), so both forms go in
for line in io.open(ini_path, encoding="utf-8", errors="replace"):
    key, _, value = line.partition("=")
    if _ and "," in key:
        titles.setdefault(key.split(",")[0].strip().lower(), value.rstrip("\n"))
    if _ and key:
        titles[key.strip().lower()] = value.rstrip("\n")


# ---- the contract manager's tab, and whether the contract is unlawful -------
# The game's contract manager files every offer under a tab - Mercenary,
# Bounty Hunter, Delivery, Salvage - and splits the lawful offers from the
# unlawful ones (its "Verified" / "Unverified" switch). Neither can be read
# off the debug name: going by "illegal" or "criminal" in it, as was done
# here before, called 537 of the 3,429 rows of 4.10.3 lawful that are not,
# and 128 unlawful that are lawful - Headhunters' "Deep space hit"
# (HH_..._Criminals_EliminateSpecific) hunts criminals and is lawful. Both are
# set in layers, each one overriding the one above it:
#
#   the template      <ContractDisplayInfo type="TYPE-GUID" illegal="0|1">
#   the handler       <contractParams missionTypeOverride="TYPE-GUID">
#                       <ContractBoolParam param="Illegal" value="0|1" />
#   the contract      <paramOverrides missionTypeOverride=...> and the same
#   a sub-contract    <SubContract missionTypeOverride=...> and the same in
#                     its own <boolParamOverrides>
#
# The template's tab alone would put 254 of the 739 contracts with blueprints
# under another tab than the game's - Shubin's mining orders under Collection
# rather than Ship Mining. The tab is named by the type's record,
# records/missiontype/**:
#   <MissionType.Mercenary LocalisedTypeName="@mobiglas_ui_Mercenary">
# A type with no text in global.ini (LOC_UNINITIALIZED) names no tab here.
mission_types = {}       # type GUID -> the tab as the game names it, "" when it has no words
for path in walk("missiontype"):
    text = read(path)
    ref = re.search(r'__ref="([0-9a-f-]{36})"', text)
    if not ref:
        continue
    key = re.search(r'LocalisedTypeName="@?([^"]*)"', text)
    key = key.group(1) if key else ""
    words = "" if not key or key.startswith("LOC_") else " ".join(titles.get(key.lower(), "").split())
    mission_types[ref.group(1)] = "" if "PLACEHOLDER" in words else words


template_display = {}    # template GUID -> (type GUID, illegal)
template_params = {}     # template GUID -> its <additionalParams canBeShared="1" ...>
for path in template_files():
    text = read(path)
    first_tag = re.match(r"\s*<[^>]*>", text)
    if not first_tag or '__type="ContractTemplate"' not in first_tag.group(0):
        continue
    ref = re.search(r'__ref="([0-9a-f-]{36})"', first_tag.group(0))
    if not ref:
        continue
    params = re.search(r"<additionalParams\b[^>]*>", text)
    template_params[ref.group(1)] = params.group(0) if params else ""
    shown = re.search(r"<ContractDisplayInfo\b[^>]*>", text)
    if not shown:
        continue
    kind_type = re.search(r'\stype="([0-9a-f-]{36})"', shown.group(0))
    kind_illegal = re.search(r'\sillegal="([01])"', shown.group(0))
    template_display[ref.group(1)] = (kind_type.group(1) if kind_type else "",
                                      kind_illegal.group(1) == "1" if kind_illegal else None)
print(f"{len(mission_types)} mission types ({sum(1 for w in mission_types.values() if w)} named), "
      f"{len(template_display)} templates that say how they are shown")


def override_layer(text, tag):
    """(attributes, body) of what a handler (`tag` contractParams) or a
    contract (paramOverrides) overrides, ("", "") when it has no such element.
    The first is its own: every contract has one <paramOverrides>, and a
    sub-contract none."""
    m = re.search(r"<%s\b([^>]*)>(.*?)</%s>" % (tag, tag), text, re.S)
    return m.groups() if m else ("", "")


def kind_layer(attributes, body):
    """What one layer says: (type GUID, "" when it leaves the type alone;
    True or False, None when it leaves legality alone)"""
    kind_type = re.search(r'missionTypeOverride="([0-9a-f-]{36})"', attributes or "")
    kind_illegal = re.search(r'<ContractBoolParam param="Illegal" value="([01])"', body or "")
    return (kind_type.group(1) if kind_type else "",
            kind_illegal.group(1) == "1" if kind_illegal else None)


def handler_kind(part):
    """The handler's layer - only handlers have a <contractParams>, so the
    first in the handler's text is its own"""
    return kind_layer(*override_layer(part, "contractParams"))


def contract_kinds(block, head, handler):
    """[(type GUID, illegal, which layer set the flag)] for the contract and
    each of its sub-contracts, all layers applied. A contract whose template
    says nothing is lawful and of no type, unless a layer below says
    otherwise."""
    tm = re.search(r'template="([0-9a-f-]{36})"', head)
    kind_type, illegal = template_display.get(tm.group(1) if tm else "", ("", None))
    source = "template" if illegal is not None else "nothing"
    own = kind_layer(*override_layer(block, "paramOverrides"))
    for layer_type, layer_illegal, layer_name in (handler + ("handler",), own + ("contract",)):
        if layer_type:
            kind_type = layer_type
        if layer_illegal is not None:
            illegal, source = layer_illegal, layer_name
    out = [(kind_type, bool(illegal), source)]
    for sub in re.finditer(r"<SubContract\b([^>]*)>(.*?)</SubContract>", block, re.S):
        sub_type, sub_illegal = kind_layer(sub.group(1), sub.group(2))
        out.append((sub_type or kind_type, bool(illegal) if sub_illegal is None else sub_illegal,
                    source if sub_illegal is None else "sub-contract"))
    return out


# ---- the outfit's own strings --------------------------------------------
# A title or a briefing can be nothing but a slot into the OUTFIT's strings:
#
#     blackbox_recover_title_E_001 = ~mission(Contractor|BlackBoxRecoverTitleEasy) [100 Rep] [BP]*
#
# The game fills that from the organization record -
# records/missiondata/pu_organizations/<outfit>.xml - which lists the outfit's
# strings, each under a tag:
#
#     <MissionStringVariant tag="4bf37fcf-..." string="@BitZeros_blackbox_E_Title_001" />
#
# The tag IS the slot's name, BlackBoxRecoverTitleEasy, by way of the tag
# database - and the tag database is the one record the extractor writes out
# empty. So the two are matched on what both say in their own words: the kind
# of contract (BlackBoxRecover / blackbox), whether it is a title or a
# briefing, and the difficulty tier (Easy / E). The tags then check the match:
# every key taken for one slot has to sit under one tag, and one slot has to
# sit under the same tag in every outfit that has it - which it does, for
# Bit Zeros as for Hockrow.
#
# An outfit writes some slots several times over - three titles under one tag
# - and the game draws one when it offers the contract. All of them are
# given, "Bleeding Edge Tech / Turning the Tables / Upgrade Grab", so that
# whichever the game shows can be found in this list.
#
# Without this, 193 of 3,410 contracts have no name and 131 no briefing.
TIERS = {"Intro": ("intro",), "VeryEasy": ("ve", "veryeasy"), "Easy": ("e", "easy"),
         "Medium": ("m", "medium"), "Hard": ("h", "hard"), "VeryHard": ("vh", "veryhard"),
         "Super": ("s", "super")}
TIER_TOKENS = {t for ts in TIERS.values() for t in ts}

organizations = []
for path in walk(os.path.join("missiondata", "pu_organizations")):
    text = read(path)
    variants = re.findall(r'<MissionStringVariant tag="([0-9a-f-]{36})" string="@?([^"]*)"', text)
    if not variants:
        continue
    fm = re.search(r'<MissionOrganization[^>]*?factionReputation="([0-9a-f-]{36})"', text)
    organizations.append({
        "file": os.path.basename(path),
        "faction": fm.group(1) if fm else "",
        "keys": {k.lower() for _t, k in variants},
        "variants": variants,
    })
print(f"{len(organizations)} organizations with strings of their own")


def organization_for(faction, contractor_key):
    """The outfit a handler's contracts belong to: the one of its faction that
    also carries the handler's own Contractor string, else any of its
    faction, else whichever carries that string."""
    key = (contractor_key or "").lstrip("@").lower()
    of_faction = [o for o in organizations if faction and o["faction"] == faction]
    for o in of_faction:
        if key and key in o["keys"]:
            return o
    if of_faction:
        return of_faction[0]
    for o in organizations:
        if key and key in o["keys"]:
            return o
    return None


slot_tags = {}                              # slot -> tag, the cross-outfit check
slot_log = collections.OrderedDict()        # (outfit, slot) -> keys, for the run's report
slot_warnings = []


def contractor_strings(org, slot):
    """The outfit's keys for one slot, "BlackBoxRecoverTitleEasy": matched on
    kind, role and tier, checked against the tags."""
    words = re.findall(r"[A-Z][a-z]*", slot)
    tier = None
    if len(words) >= 2 and words[-2] + words[-1] in TIERS:
        tier = words[-2] + words[-1]
        words = words[:-2]
    elif words and words[-1] in TIERS:
        tier = words.pop()
    role = None
    if words and words[-1] in ("Title", "Name"):
        role = "title"
        words = words[:-1]
    elif words and words[-1] in ("Description", "Desc"):
        role = "desc"
        words = words[:-1]
    if not words:
        return []
    # the kind, in the spellings an outfit's key may use: all of it, its
    # first two words, its first word - the longest that matches wins. A
    # slot that is neither a title nor a briefing - SignOff, the courier's
    # closing line; DestroyProbeAmount, a count - is matched on its whole
    # name and nothing shorter.
    kinds = ["".join(words).lower()]
    if role is not None:
        if len(words) > 2:
            kinds.append("".join(words[:2]).lower())
        if len(words) > 1 and len(words[0]) >= 6:
            kinds.append(words[0].lower())
    want_tier = TIERS[tier] if tier else ()

    def fits(key, kind, strict_tier):
        tokens = key.lower().split("_")
        flat = "".join(tokens)
        if kind not in flat:
            return False
        if role == "title" and not any(t in ("title", "name") for t in tokens):
            return False
        if role == "desc" and not any(t.startswith("desc") for t in tokens):
            return False
        has_tier = [t for t in tokens if t in TIER_TOKENS]
        if tier:
            return any(t in want_tier for t in has_tier)
        # a slot with no tier of its own: the outfit's untiered key, or
        # failing that whatever it has (Foxwell writes one probe title, and
        # names it for the middle tier)
        return not has_tier or not strict_tier

    chosen = []
    for kind in kinds:
        for strict in (True, False):
            chosen = [(t, k) for t, k in org["variants"] if fits(k, kind, strict)]
            if chosen:
                break
        if chosen:
            break
    if not chosen:
        return []
    # one tag per slot - keys under another tag are another slot's
    by_tag = collections.OrderedDict()
    for t, k in chosen:
        by_tag.setdefault(t, []).append(k)
    tag, keys = max(by_tag.items(), key=lambda item: len(item[1]))
    if len(by_tag) > 1:
        slot_warnings.append(f"{org['file']}: {slot} matched keys under {len(by_tag)} tags, took {keys}")
    if slot_tags.setdefault(slot, tag) != tag:
        slot_warnings.append(f"{org['file']}: {slot} sits under another tag than in the first outfit that had it")
    slot_log[(org["file"], slot)] = keys
    return keys


def contractor_strings_by_key(org, slot, hint):
    """A slot none of the outfit's keys is named like - Vaughn's
    BountyTitleEasy, whose keys say "assassination" - found by the key that
    asks for it: vaughn_assassination_title_E names the family, the slot its
    role and tier. Taken only when one tag holds every key found."""
    words = re.findall(r"[A-Z][a-z]*", slot)
    tier = None
    if len(words) >= 2 and words[-2] + words[-1] in TIERS:
        tier = words[-2] + words[-1]
    elif words and words[-1] in TIERS:
        tier = words[-1]
    if any(w in ("Title", "Name") for w in words):
        role = "title"
    elif any(w in ("Description", "Desc") for w in words):
        role = "desc"
    else:
        return []
    family = [t for t in (hint or "").lower().split("_")
              if t and t not in TIER_TOKENS and t not in ("title", "name", "desc", "description") and not t.isdigit()]
    if not family:
        return []
    want = set(TIERS[tier]) if tier else set()
    chosen = []
    for t, k in org["variants"]:
        tokens = k.lower().split("_")
        flat = "".join(tokens)
        if not all(f in flat for f in family):
            continue
        if role == "title" and not any(x in ("title", "name") for x in tokens):
            continue
        if role == "desc" and not any(x.startswith("desc") for x in tokens):
            continue
        tiers = {x for x in tokens if x in TIER_TOKENS}
        if (tier and not (tiers and tiers <= want)) or (not tier and tiers):
            continue
        chosen.append((t, k))
    if len({t for t, _k in chosen}) != 1:
        return []
    keys = [k for _t, k in chosen]
    slot_log[(org["file"], slot)] = keys
    return keys


def fill_contractor_slots(raw, org, depth=0, hint=None):
    """Every ~mission(Contractor|X) in a string, replaced by what the outfit
    writes there. Several strings under one tag are all given: titles side
    by side, briefings one after the other. `hint`: the key of the string,
    for slots its outfit names otherwise (contractor_strings_by_key)."""
    if not org or depth > 2 or "~mission(Contractor|" not in raw:
        return raw

    def one(m):
        slot = m.group(1)
        texts = []
        keys = contractor_strings(org, slot) or (contractor_strings_by_key(org, slot, hint) if hint else [])
        for k in keys:
            t = titles.get(k.lower(), "")
            if t:
                texts.append(fill_contractor_slots(t, org, depth + 1).strip())
        if not texts:
            return m.group(0)
        if "Desc" in slot:
            return "\\n\\n- or -\\n\\n".join(texts)       # the game's own line breaks
        if "Title" in slot or "Name" in slot:
            return " / ".join(texts)
        # a closing line, a count - one of them reads as the game reads;
        # eight couriers' sign-offs in a row do not
        return texts[0]

    return re.sub(r"~mission\(Contractor\|([A-Za-z0-9_]+)\)", one, raw)


def fill_word_slots(raw, words):
    """Every ~mission(X) in a string that the contract has words of its own
    for (`words`, word_slots), as the game puts them in: "Junior Rank - Direct
    Small Cargo Haul". Of several it draws one: all are given, side by side,
    where the slot is the whole string, else the slot stays."""
    def one(m):
        own = words.get(m.group(1), [])
        return own[0] if len(own) == 1 else " / ".join(own) if own and m.group(0) == raw.strip() else m.group(0)

    return re.sub(r"~mission\((\w+)\)", one, raw)


def clean_title(key, org=None, words=None):
    """The stored string is a template: placeholders like ~mission(Location)
    and a markup tail with the reward hints. Both go. Given the outfit, its
    own slots are filled first - see fill_contractor_slots -, given the
    contract's own words, theirs - see fill_word_slots."""
    raw = titles.get((key or "").lstrip("@").lower())
    if not raw:
        return ""
    raw = fill_contractor_slots(raw, org, hint=(key or "").lstrip("@"))
    raw = fill_word_slots(raw, words or {})
    # a name the outfit gives in game and the files do not: the slot's own
    # words, "[Prisoner Break]" for ~mission(Contractor|PrisonerBreakTitle);
    # a briefing the files do not have is none
    whole = re.fullmatch(r"\s*~mission\(Contractor\|([A-Za-z0-9_]+)\)\s*", raw)
    if whole:
        words = re.findall(r"[A-Z][a-z0-9]*", whole.group(1))
        if any(w in ("Desc", "Description") for w in words):
            return ""
        words = [w for w in words if w not in ("Title", "Name")]
        while words and (words[-1] in TIERS or (len(words) >= 2 and words[-2] + words[-1] in TIERS)):
            words = words[:-2] if len(words) >= 2 and words[-2] + words[-1] in TIERS else words[:-1]
        if words:
            return "[" + " ".join(words) + "]"
    raw = re.sub(r"<[^>]+>", "", raw)                       # <EM4>...</EM4>
    raw = re.sub(r"~mission\(([^)]*)\)", lambda m: "[" + m.group(1).upper() + "]", raw)
    raw = re.sub(r"\[[\d]+ Rep\]|\[BP\]\*?|\[BP\]", "", raw)
    return " ".join(raw.split()).strip()


# ---- who offers it, and at what standing ---------------------------------
# factions/factionreputation/*.xml : displayName is a localisation key
faction_names = {}
for path in walk(os.path.join("factions", "factionreputation")):
    text = read(path)
    ref = re.search(r'__ref="([0-9a-f-]{36})"', text)
    disp = re.search(r'displayName="@?([^"\s]+)"', text)
    if ref:
        name = clean_title(disp.group(1)) if disp else ""
        if not name:
            # fall back to the record name: FactionReputation_Unlawful_HeadHunters
            tag = re.search(r"<FactionReputation\.FactionReputation_\w+?_(\w+)", text)
            name = tag.group(1) if tag else ""
        faction_names[ref.group(1)] = name
print(f"{len(faction_names)} factions")


@functools.lru_cache(maxsize=None)
def outfit_named(key):
    """The faction a Contractor string names, "" for none: the one whose
    organization has the string (@mission_contractor_0003, "Covalex Independent
    Contractors": Covalex), else the one of that very name (@cfp_from, "Citizens
    for Prosperity"), else the one whose own name starts on the same word
    (@rayari_from, "Rayari Inc.": Rayari Incorporated)"""
    for o in organizations:
        if key.lower() in o["keys"] and faction_names.get(o["faction"]):
            return o["faction"]
    name = clean_title(key).lower()
    for same in (lambda other: other == name,
                 lambda other: name and other.split()[0] == name.split()[0] and key.lower().startswith(name.split()[0])):
        found = [guid for guid, other in faction_names.items() if " " in other and same(other.lower())]
        if len(found) == 1:
            return found[0]
    return ""

# reputation/standings/**/*.xml : the rank a contract asks for
standing_names = {}
for path in walk(os.path.join("reputation", "standings")):
    text = read(path)
    for m in re.finditer(r'displayName="@?([^"\s]+)"[^>]*?__ref="([0-9a-f-]{36})"', text):
        standing_names[m.group(2)] = clean_title(m.group(1))
    for m in re.finditer(r'__ref="([0-9a-f-]{36})"', text):
        standing_names.setdefault(m.group(1), "")
print(f"{len(standing_names)} reputation ranks")

# ---- reputation, as the contract awards it ---------------------------------
# A contract lists what its ends bring under <contractResults>; each
#   <ContractResult_LegacyReputation>
#     <missionResults> five flags, the ends it is for - the first a mission
#                      completed, the third one abandoned (with a negative
#                      amount, on 11 of the 14 that have it)
#     <contractResultReputationAmounts factionReputation=".." reputationScope=".."
#                                      reward="GUID" />
# and the reward GUID names a record under reputation/rewards whose
# reputationAmount is the figure. A completed contract awards in one scope or
# two: the outfit's Standing - which decides the contracts it offers - and on
# some Affinity with whoever gave it, or a career's own (Hauling, Security).
# Of the 786 contracts with blueprints in 4.10.0, 601 award once, 149 twice.
rep_amount = {}
for path in walk(os.path.join("reputation", "rewards")):
    for m in re.finditer(r'<SReputationRewardAmount\.\w+[^>]*?reputationAmount="(-?\d+)"[^>]*?__ref="([0-9a-f-]{36})"',
                         read(path)):
        rep_amount[m.group(2)] = int(m.group(1))
rep_scope = {}
for path in walk(os.path.join("reputation", "scopes")):
    text = read(path)
    ref = re.search(r'__ref="([0-9a-f-]{36})"', text)
    if not ref:
        continue
    # the name the mobiGlas gives it - Standing, Affinity, Hauling - else the
    # files' own, where the game has none in words
    disp = re.search(r'displayName="@?([^"\s]+)"', text)
    label = clean_title(disp.group(1)) if disp else ""
    own = re.search(r'scopeName="([^"]*)"', text)
    if not label or "PLACEHOLDER" in label:
        label = own.group(1) if own else ""
    # A guild's own ladder (5.0): the mobiGlas calls it Standing, as it does an
    # outfit's, and a contract awards both - Eckhart's Pursue Wanted Criminal
    # 200 each, the game's "2 Reputation Rewards". Under one name the two would
    # add up to 400 Standing; the guild's goes by its own.
    if own and own.group(1) == "Guild":
        label = "Guild"
    rep_scope[ref.group(1)] = label
print(f"{len(rep_amount)} reputation amounts, {len(rep_scope)} reputation scopes")

# ---- the ladders ------------------------------------------------------------
# A scope lists its standings under <standingMap>, and each standing says from
# how much reputation on it counts: the outfits' Standing runs from Neutral (0)
# to Elite Contractor (95,250), Hauling from Trainee (0) to Master (237,750).
# Ranks below zero - "Not Eligible", -1000 - are where abandoning contracts
# drops a player for an hour or a day, and drift back by themselves; nobody
# plans with them, and they are left off. gated="1" marks a rank the game
# holds a player at until a contract of its own lets them past (the outfits'
# Neutral, Hauling's Trainee).
standing_min = {}
standing_gated = {}
for path in walk(os.path.join("reputation", "standings")):
    for m in re.finditer(r"<SReputationStandingParams\.\w+([^>]*)>", read(path)):
        ref = re.search(r'__ref="([0-9a-f-]{36})"', m.group(1))
        low = re.search(r'minReputation="(-?\d+)"', m.group(1))
        if ref and low:
            standing_min[ref.group(1)] = int(low.group(1))
            standing_gated[ref.group(1)] = 'gated="1"' in m.group(1)
ladders = {}              # scope GUID -> its standings' GUIDs, lowest first
scope_of_standing = {}    # standing GUID -> the first scope that lists it
for path in walk(os.path.join("reputation", "scopes")):
    text = read(path)
    ref = re.search(r'__ref="([0-9a-f-]{36})"', text)
    if not ref:
        continue
    steps = [s for s in re.findall(r'<Reference value="([0-9a-f-]{36})"', text)
             if standing_min.get(s, -1) >= 0]
    steps.sort(key=lambda s: standing_min[s])
    if steps:
        ladders[ref.group(1)] = steps
        for s in steps:
            scope_of_standing.setdefault(s, ref.group(1))
print(f"{len(ladders)} reputation ladders")


def requirement_of(block, handler_faction, handler_scope):
    """[faction, scope, lowest standing, highest standing] - GUIDs - of the
    rank a contract is offered at, or None when it asks for none. A career
    contract carries its range on itself (minStanding, maxStanding) and the
    ladder it is on on the handler above it (reputationScope); a list
    contract asks through a <ContractPrerequisite_Reputation> with a faction
    and a scope of its own. exclude="1" turns a prerequisite round - the
    contract is NOT offered in that range - and says nothing of a rank to
    reach."""
    head = block[:block.find(">") + 1]
    low = re.search(r'minStanding="([0-9a-f-]{36})"', head)
    if low:
        high = re.search(r'maxStanding="([0-9a-f-]{36})"', head)
        scope = handler_scope if low.group(1) in ladders.get(handler_scope, ()) \
            else scope_of_standing.get(low.group(1), "")
        return [handler_faction, scope, low.group(1), high.group(1) if high else ""]
    for pre in re.findall(r"<ContractPrerequisite_Reputation[^>]*>", block):
        if 'exclude="1"' in pre:
            continue
        low = re.search(r'minStanding="([0-9a-f-]{36})"', pre)
        if not low:
            continue
        high = re.search(r'maxStanding="([0-9a-f-]{36})"', pre)
        own = re.search(r'\sscope="([0-9a-f-]{36})"', pre)
        outfit = re.search(r'factionReputation="([0-9a-f-]{36})"', pre)
        scope = own.group(1) if own and low.group(1) in ladders.get(own.group(1), ()) \
            else scope_of_standing.get(low.group(1), "")
        return [outfit.group(1) if outfit else handler_faction, scope, low.group(1), high.group(1) if high else ""]
    return None


# ---- gathering orders ------------------------------------------------------
# A contract built on one of the ItemResourceGathering templates asks for
# things to be brought, and so does every trade of Wikelo's (TheCollector_...).
# Shubin's "Purchase Order: Ship Mined Ore" for 16 SCU of Torite and 11 of
# Bexalite:
#   <HaulingOrderContent_Resource resource="GUID" minSCU="16" maxSCU="16" />
# hand and ground mining orders for gems by the piece:
#   <HaulingOrderContent_EntityClass entityClass="GUID" minAmount="15" maxAmount="15" />
# and some for any one of several (<HaulingOrderContent_Or>). The hauling
# contracts list their freight with the same rows, on HaulCargo templates -
# that is cargo handed over, not something to go and mine, and Covalex's
# Tungsten is not wanted by anybody's laser. Only what resource_guids.json
# names counts: the mined materials, by the records the blueprints use too.
_mined_path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "resource_guids.json")
mined_names = json.load(io.open(_mined_path, encoding="utf-8")) if os.path.exists(_mined_path) else {}

# What is carried home rather than mined - a Valakkar pearl, in both hands -
# goes by its own record, records/entities/scitem/carryables/**:
#   <EntityClassDefinition.Carryable_2H_FL_Vlk_Pearl_Irradiated_Super_01 ... __ref="GUID">
#     <Localization Name="@items_commodities_valakkarpearl_apex_irradiated_tier1" ...
# ("Irradiated Valakkar Pearl (Grade AAA)"). It names an order's variants
# (wanted_goods); the order's rows stay with the mined materials.
carried_names = {}       # entity class GUID -> its name in the game
for path in walk(os.path.join("entities", "scitem", "carryables")):
    text = read(path)
    ref = re.search(r'__ref="([0-9a-f-]{36})"', text)
    key = re.search(r'<Localization Name="@([^"]+)"', text)
    name = " ".join(titles.get(key.group(1).lower(), "").split()) if key else ""
    if ref and name:
        carried_names[ref.group(1)] = name


def gathering(head):
    """Whether a contract is built on a gathering template: one of the
    ItemResourceGathering ones, or a trade of Wikelo's"""
    tm = re.search(r'template="([0-9a-f-]{36})"', head)
    return bool(tm) and template_names.get(tm.group(1), "").startswith(("ItemResourceGathering", "TheCollector_"))


def hauling_body(block):
    """A contract's <haulingOrderContent>, "" for none"""
    start = block.find("<haulingOrderContent>")
    end = block.find("</haulingOrderContent>", start)
    return block[start:end] if start >= 0 and end >= 0 else ""


def order_of(block, head):
    """{"rows": [[material, least, most, "SCU" or ""]], "choice": any one of
    them will do} for a gathering order, None for every other contract."""
    body = hauling_body(block) if gathering(head) else ""
    if not body:
        return None
    rows = collections.OrderedDict()
    for m in re.finditer(r'<HaulingOrderContent_(Resource|EntityClass) (?:resource|entityClass)="([0-9a-f-]{36})"([^>]*)>',
                         body):
        name = mined_names.get(m.group(2))
        if not name:
            continue
        low, high = ("minSCU", "maxSCU") if m.group(1) == "Resource" else ("minAmount", "maxAmount")
        least = re.search(low + r'="([\d.]+)"', m.group(3))
        most = re.search(high + r'="([\d.]+)"', m.group(3))
        least = int(float(least.group(1))) if least else 0
        most = max(least, int(float(most.group(1))) if most else 0)   # a maximum of 0: no more than the least
        if name in rows:
            least, most = min(least, rows[name][1]), max(most, rows[name][2])
        rows[name] = [name, least, most, "SCU" if m.group(1) == "Resource" else ""]
    if not rows:
        return None
    return {"rows": list(rows.values()), "choice": "<HaulingOrderContent_Or>" in body}


def offering_outfit(block, need, handler_outfit):
    """Who offers the contract: the outfit whose rank it asks for, else the
    handler's, else the first outfit the contract names that is not kept
    away from it. The first factionReputation of the block was taken here
    before, and on 229 rows that is a prerequisite with exclude="1" - one
    that keeps the contract FROM a rival's friends: Headhunters' "A little
    retaliation" was listed under Citizens For Prosperity, whose outposts it
    attacks, and CFP's "Reclaim Headhunter Outpost" under Headhunters."""
    if need and need[0]:
        return need[0]
    if handler_outfit:
        return handler_outfit
    for m in re.finditer(r'<(\w+)[^>]*?factionReputation="([0-9a-f-]{36})"[^>]*>', block):
        if m.group(1) == "ContractPrerequisite_Reputation" and 'exclude="1"' in m.group(0):
            continue
        return m.group(2)
    return ""


def awards_of(block):
    """[[faction, scope, amount]] that completing the contract awards, summed
    per outfit and scope - the same results reputation_of reads, kept apart
    by outfit, which a rank belongs to."""
    out = collections.OrderedDict()
    for res in re.findall(r"<ContractResult_LegacyReputation>(.*?)</ContractResult_LegacyReputation>", block, re.S):
        flags = re.findall(r'<Bool value="(\d)"', res)
        if not flags or flags[0] != "1":
            continue
        for tag in re.findall(r"<contractResultReputationAmounts[^>]*>", res):
            outfit = re.search(r'factionReputation="([0-9a-f-]{36})"', tag)
            scope = re.search(r'reputationScope="([0-9a-f-]{36})"', tag)
            reward = re.search(r'reward="([0-9a-f-]{36})"', tag)
            amount = rep_amount.get(reward.group(1), 0) if reward else 0
            if outfit and scope and amount > 0:
                key = (outfit.group(1), scope.group(1))
                out[key] = out.get(key, 0) + amount
    return [[f, s, a] for (f, s), a in out.items()]


def reputation_of(block):
    """What completing the contract awards, {scope's name: amount}, summed per
    scope; only what it gains - a rival's loss on the same end is not the
    player's to plan with."""
    out = collections.OrderedDict()
    for res in re.findall(r"<ContractResult_LegacyReputation>(.*?)</ContractResult_LegacyReputation>", block, re.S):
        flags = re.findall(r'<Bool value="(\d)"', res)
        if not flags or flags[0] != "1":
            continue
        for scope, reward in re.findall(r'<contractResultReputationAmounts[^>]*?reputationScope="([0-9a-f-]{36})"'
                                        r'[^>]*?reward="([0-9a-f-]{36})"', res):
            amount = rep_amount.get(reward, 0)
            if amount > 0:
                label = rep_scope.get(scope) or "Reputation"
                out[label] = out.get(label, 0) + amount
    return dict(out)


def reputation_text(seen):
    """'100–200 Standing, 50 Affinity': per scope, the least and the most
    the contracts behind one row award on completion - Standing first."""
    by = collections.OrderedDict()
    for awards in seen:
        for label, amount in awards.items():
            by.setdefault(label, []).append(amount)
    parts = []
    for label in sorted(by, key=lambda l: (l != "Standing", l)):
        low, high = min(by[label]), max(by[label])
        parts.append(("%d" % low if low == high else "%d–%d" % (low, high)) + " " + label)
    return ", ".join(parts)


def region_of(debug_name):
    """Pyro is split into four regions and the generator names its contracts
    after them - HH_Pyro_RegionA_E_... - each with its own reward pool. Which
    region you complete a mission in therefore decides what can drop."""
    # No word boundary here: the name reads "RegionA_E_..." and an
    # underscore counts as a word character, so \b never matches
    m = re.search(r"Region([A-D])(?![A-Za-z])", debug_name or "")
    return m.group(1) if m else ""


SYSTEMS = ("Stanton", "Pyro", "Nyx")


def systems_in(name):
    """The systems a name says: HH_Pyro_RegionA_E_... is Pyro's, and so is
    what is on the pool BP_REWARDS_PyroNyx, and Nyx's"""
    return [s for s in SYSTEMS if s.lower() in (name or "").lower()]


# Where the player has to be to be offered a contract: a place on the starmap
#   <ContractPrerequisite_Location locationAvailable="GUID" />
# whose record names its parent, up to the system's star, or a locality
#   <ContractPrerequisite_Locality localityAvailable="GUID" />
# records/missiondata/pu_missionlocality/**, a list of such places; Pyro's
# regions are localities too (MissionLocality.RegionA).
starmap = {}             # place GUID -> (its record's name, its parent's GUID)
tagged = collections.defaultdict(list)      # tag -> the places on the starmap that have it, GUIDs
for path in walk("starmap"):
    m = re.match(r"\s*(<StarMapObject\.(\w+)[^>]*>)", read(path))
    if m:
        place = attribute(m.group(1), "__ref")
        starmap[place] = (m.group(2), attribute(m.group(1), "parent"))
        tagged[attribute(m.group(1), "locationHierarchyTag")].append(place)


def system_of_place(guid):
    """{the system} a place on the starmap is in"""
    seen = set()
    while starmap.get(guid, ("", ""))[1] and guid not in seen:
        seen.add(guid)
        guid = starmap[guid][1]
    return set(systems_in(starmap.get(guid, ("", ""))[0]))


localities = {}          # locality GUID -> (the systems its places are in, its region: "A" for RegionA)
for path in walk(os.path.join("missiondata", "pu_missionlocality")):
    text = read(path)
    ref = re.search(r'__ref="([0-9a-f-]{36})"', text)
    places = re.findall(r'<Reference value="([0-9a-f-]{36})"', text)
    if ref:
        localities[ref.group(1)] = (set().union(*map(system_of_place, places)), region_of(text[:text.find(" ")]))
print(f"{len(localities)} localities, {len(starmap)} places")


def asked_for(text):
    """(systems, regions of Pyro) the prerequisites in a piece of a contract
    file ask the player to be in: in all of them at once"""
    asked = [localities[g] for g in re.findall(r'localityAvailable="([0-9a-f-]{36})"', text) if g in localities]
    asked += [(system_of_place(g), "") for g in re.findall(r'locationAvailable="([0-9a-f-]{36})"', text)]
    systems = [s for s, _region in asked if s]
    return (set.intersection(*systems) if systems else set()), {r for _s, r in asked} - {""}


def offered_in(block, head):
    """(systems, regions of Pyro) a contract under a handler (`head`,
    handler_head) is offered in: where the contract or one of its
    sub-contracts asks for, each of which can ask for another place - Eckhart's
    defences for one planet of Stanton each -, and the handler does too. Two
    that shut each other out - six of Foxwell's defences ask for Nyx on the
    handler - say nothing."""
    subs = re.findall(r"<SubContract\b.*?</SubContract>", block, re.S)
    own = [asked_for(text) for text in [re.sub(r"<SubContract\b.*?</SubContract>", "", block, flags=re.S)] + subs]
    systems, regions = (set().union(*sets) for sets in zip(*own))
    everywhere, handler_regions = asked_for(head)
    return (systems & everywhere if systems and everywhere else systems or everywhere), regions | handler_regions


# A stop is searched for by tags, and those the starmap knows say where:
#   <MissionPropertyValue_Location> ... <positiveTags> <Reference value="TAG" />
STOP = re.compile(r"<MissionPropertyValue_Location\b.*?</MissionPropertyValue_Location>", re.S)
SEARCHED = re.compile(r"<positiveTags>(.*?)</positiveTags>", re.S)


def placed_in(block):
    """{the systems} a contract's stops are in"""
    tags = {tag for stop in STOP.findall(block) for searched in SEARCHED.findall(stop)
            for tag in re.findall(r'"([0-9a-f-]{36})"', searched)}
    return set().union(*(system_of_place(place) for tag in tags for place in tagged.get(tag, [])))


@functools.lru_cache(maxsize=None)
def systems_of_generator(name):
    """The systems a generator is at home in: its name says one
    (NoticeBoard_Nyx1), or places on the starmap are named after it
    (TheCollector, Wikelo: TheCollectorAsteroid_Stanton1, 2 and 4)"""
    return systems_in(name) or systems_in(" ".join(place for place, _parent in starmap.values()
                                                   if name and place.lower().startswith(name.lower())))


def runs_in(debug, block, head, generator, pool_name=""):
    """(systems, region of Pyro) a contract runs in: what its name says - of
    "Pyro/Nyx" where it is offered, a name that says one system stands against
    the rest -, else where it is offered, else what its pool's name says, else
    where its stops are, else where its generator is at home. 5.0's boards
    ("..._CareerBoard") offer theirs in every system they stand in, and the
    files say nothing of it."""
    named, (offered, regions) = systems_in(debug), offered_in(block, head)
    said = (named, offered, systems_in(pool_name), placed_in(block), systems_of_generator(generator))
    systems = [s for s in named if s in offered] or [s for s in SYSTEMS if s in next(filter(None, said), ())]
    region = region_of(debug) or region_of(pool_name) or (min(regions) if len(regions) == 1 else "")
    return systems, region


# ---- the generator files ---------------------------------------------------
# A file holds handlers and the contracts under each. A block - a handler's
# own text, or one contract - is 250 KB at the most, with one exception: in
# 5.0 CB_ITG_R_FTL_Courier_Nyx_MultiPickupDelivery_Medium is 4.9 GB, nearly
# all of ftl_careerboard.xml. Each of its stops names others it must not be
# at, and the dump writes those out in full, with the ones they must not be
# at, and so on. Read whole it took this step to 19 GB of memory. All that is
# read of a contract stands ahead of the stops and after them, so a block
# longer than LONG_BLOCK is read by its two ends: 172 MB, in two minutes.
LONG_BLOCK = 64 << 20    # bytes, 250 times the longest of the other blocks
BLOCK_END = 8 << 20      # bytes kept at either end: that contract's own words are its first 3 KB and its last 9
READ_PIECE = 16 << 20    # bytes read at a time while a long file streams past

# Where a block starts (the group), and what this step reads in one: elements,
# with their closing tags - without its end a hauling order says nothing - and
# what is looked for on any element. The middle left out of a block must hold
# none of it, so whatever is read anew below belongs in here too.
BLOCK_OR_READ = re.compile(
    rb"<(?:(ContractGeneratorHandler_|(?:Career)?Contract\s)"
    rb"|/?(?:Contract|contractParams|contractResult|paramOverrides|SubContract|defaultAvailability|Bool\s"
    rb"|BlueprintRewards|MissionModifier_TemporaryBlueprint|[Hh]aulingOrderContent|SpawnDescription_Ship"
    rb"|MissionPropertyValue_Location|MissionPropertyValueOption_StringHash)"
    rb"|\w+\s[^>]*(?:factionReputation=|\"Danger\"|RecipientShip))")


def whole_tags(path):
    """A file in pieces of about READ_PIECE, (offset, bytes) each, cut ahead
    of a tag so that none is split over two"""
    at, rest = 0, b""
    with open(path, "rb") as f:
        for piece in iter(lambda: f.read(READ_PIECE), b""):
            rest += piece
            cut = max(rest.rfind(b"<"), 0)
            yield at, rest[:cut]
            at, rest = at + cut, rest[cut:]
    yield at, rest


def generator_blocks(path):
    """(start, end, found) of every block of a file, in bytes. found: the
    first thing read in it that starts BLOCK_END or more into it, as (offset,
    its text so far), or None"""
    start, found = 0, None
    for at, piece in whole_tags(path):
        for m in BLOCK_OR_READ.finditer(piece):
            here = at + m.start()
            if m.group(1):
                yield start, here, found
                start, found = here, None
            elif found is None and here - start >= BLOCK_END:
                found = (here, m.group().decode("latin-1"))
    yield start, os.path.getsize(path), found


def next_property(path, at):
    """The offset of the first MissionProperty that starts at or after `at`, or
    of the last tag in the next BLOCK_END bytes when none does"""
    with open(path, "rb") as f:
        f.seek(at)
        ahead = f.read(BLOCK_END)
    found = ahead.find(b"<MissionProperty ")
    return at + (found if found >= 0 else max(ahead.rfind(b"<"), 0))


@functools.lru_cache(maxsize=None)     # the files are walked twice, and 4.9 GB take a while to stream
def long_middles(path):
    """What read_generator leaves out of a file, [(start, end)] in bytes: of
    each block longer than LONG_BLOCK all but its two ends, both cut ahead of
    a MissionProperty - of one cut in two, what is read would have lost its
    name. Ends the step when something it reads stands in between: no table is
    better than one with a gap nobody is told of."""
    middles = []
    for start, end, found in generator_blocks(path):
        if end - start <= LONG_BLOCK:
            continue
        cut, resume = next_property(path, start + BLOCK_END), next_property(path, end - BLOCK_END)
        if found and found[0] < resume:
            sys.exit("%s: the block at byte %d is %d bytes long and read by its two ends, but %s... stands between "
                     "them, at byte %d. Raise BLOCK_END." % (path, start, end - start, found[1], found[0]))
        middles.append((cut, resume))
        print("%s: %d of the %d bytes of the block at byte %d left out, nothing read here is in them"
              % (os.path.basename(path), resume - cut, end - start, start))
    return middles


# ---- contracts kept as entries of the mission broker ------------------------
# Covalex's hauls within Stanton, 402 of 5.0's contracts, are references in its
# generator file and no more:
#   <ContractLegacy id="GUID" notForRelease="0" debugName="HaulCargo_AToB_Stanton1_Intro" missionBrokerEntry="GUID">
# Title, rank, reputation and terms are the entry's, records/missionbroker/**:
#   <MissionBrokerEntry.HaulCargo_AToB_Stanton1_Intro title="@.." missionGiver="@.." type="GUID" onceOnly="1" ...>
# Unread, they were missing here, and a title they share with the hauls to
# other systems - "Junior Rank - Direct Small Cargo Haul" - counted as one that
# always pays a blueprint. None of the 402 pays one: of 236 completed in the
# player's logs, 234 were followed by none. So each is written out as the
# <Contract> it stands for and read as the others are.
LEGACY = re.compile(r"<ContractLegacy\s.*?</ContractLegacy>", re.S)


@functools.lru_cache(maxsize=None)
def broker_entries():
    """{GUID: path} of the mission broker's entries"""
    paths = {attribute(read(path)[:4096], "__ref"): path for path in walk("missionbroker")}
    print(f"{len(paths)} entries of the mission broker")
    return paths


def legacy_as_contract(legacy):
    """A <ContractLegacy> as the <Contract> it stands for, in the elements
    that are read here"""
    opening = legacy[:legacy.find(">") + 1]
    entry = read(broker_entries()[attribute(opening, "missionBrokerEntry")])
    says = functools.partial(attribute, entry[:entry.find(">") + 1])
    kept_back = "1" in (attribute(opening, "notForRelease"), says("notForRelease"))
    strings = [("Title", says("title")), ("Description", says("description")), ("Contractor", says("missionGiver"))]
    flags = [("Illegal", "0" if says("lawfulMission") == "1" else "1"), ("CanBeShared", says("canBeShared")),
             ("OnceOnly", says("onceOnly"))]
    # (Its waits are left out, the game does not keep them: in logs from before 5.0 51 of 81 of these hauls were taken
    # again before the 5 to 20 minutes after completing one were over, 22 of 34 before the 60 or 1,440 after
    # abandoning one. What the other contracts ask after completing them holds: none of 202 such pairs came early.)
    minutes = [("PersonalCooldownTime", "0"), ("AbandonedCooldownTime", "0")]
    asks = []
    for rank in re.findall(r"<SReputationMissionGiverRequirementParams[^>]*>", entry):
        least = attribute(rank, "standing")
        most = least if attribute(rank, "comparison") == "EqualTo" else ""       # else GreaterThanOrEqualTo
        asks.append('<ContractPrerequisite_Reputation factionReputation="%s" scope="%s" minStanding="%s"%s />'
                    % (attribute(rank, "factionReputation"), attribute(rank, "reputationScope"), least,
                       ' maxStanding="%s"' % most if most else ""))
    for name, at in (("Locality", "localityAvailable"), ("Location", "locationMissionAvailable")):
        if says(at):
            asks.append('<ContractPrerequisite_%s %s="%s" />' % (name, at.replace("Mission", ""), says(at)))
    # (of the five ends the entry can award on, a completed one is first, and the only one any of them has)
    awards = ['<contractResultReputationAmounts factionReputation="%s" reputationScope="%s" reward="%s" />'
              % tuple(attribute(award, name) for name in ("factionReputation", "reputationScope", "reward"))
              for award in re.findall(r"<SReputationAmountParams[^>]*>", entry)]
    parts = ['<Contract id="%s" notForRelease="%d" debugName="%s">'
             % (attribute(opening, "id"), kept_back, attribute(opening, "debugName")),
             '<paramOverrides missionTypeOverride="%s">' % says("type")]
    parts += ['<ContractStringParam param="%s" value="%s" />' % pair for pair in strings]
    parts += ['<ContractBoolParam param="%s" value="%s" />' % pair for pair in flags]
    parts += ['<ContractIntParam param="%s" value="%s" />' % pair for pair in minutes]
    # (two hauls of waste leave their pick-up unnamed; their briefing calls it Location, as every haul's does)
    parts += [places.replace('"PickupLocation_BP">', '"PickupLocation_BP" extendedTextToken="Location">')
              for places in re.findall(r"<properties>.*?</properties>", entry, re.S)[:1]] + ["</paramOverrides>"] + asks
    parts += re.findall(r"<ContractGenerationParams_Legacy[^>]*>", legacy)
    parts += ['<contractResults contractBuyInAmount="%s" timeToComplete="0">' % says("missionBuyInAmount")]
    if awards:
        parts += ['<ContractResult_LegacyReputation><missionResults><Bool value="1" /></missionResults>'] + awards
        parts += ["</ContractResult_LegacyReputation>"]
    return "\n".join(parts + ["</contractResults>", "</Contract>"])


def print_left_open(contracts):
    """What stays open about the contracts on offer, by generator: a gap in
    the reading shows here first. Of 5.0's 2,497 on offer, 171 name no system,
    44 no outfit, 2 no title but their debug name"""
    offered = {key: rec for key, rec in contracts.items() if rec["mission"]["offered"]}
    gaps = (("no system", lambda key, rec: not rec["mission"]["systems"]),
            ("no outfit", lambda key, rec: not rec["mission"]["contractor"]),
            ("no title but the debug name", lambda key, rec: rec["title"] == key.split("/", 1)[1]))
    for what, is_open in gaps:
        by = collections.Counter(key.split("/", 1)[0] for key, rec in offered.items() if is_open(key, rec))
        print("%d of %d on offer have %s: %s" % (sum(by.values()), len(offered), what,
                                                 ", ".join("%s %d" % n for n in by.most_common())))
    slots = collections.Counter(slot for rec in offered.values() for slot in set(re.findall(r"\[[A-Z|]+\]", rec["title"])))
    print("slots left to the game in their titles: %s" % ", ".join("%s %d" % n for n in slots.most_common()))


def read_generator(path):
    """A generator file's text as read() gives it, without the middles of its
    long blocks, what it keeps in the mission broker written out"""
    return LEGACY.sub(lambda m: legacy_as_contract(m.group()), without_middles(path))


def without_middles(path):
    if os.path.getsize(path) <= LONG_BLOCK:
        return read(path)
    kept, at = [], 0
    with open(path, "rb") as f:
        for start, end in long_middles(path):
            f.seek(at)
            kept.append(f.read(start - at))
            at = end
        f.seek(at)
        kept.append(f.read())
    return io.TextIOWrapper(io.BytesIO(b"".join(kept)), encoding="latin-1", errors="replace").read()


HANDLER = re.compile(r"<ContractGeneratorHandler_\w+[^>]*>")


def handler_parts(text):
    """A generator file cut at its handlers: each part one handler and the
    contracts under it - the whole text where it names none"""
    marks = [m.start() for m in HANDLER.finditer(text)]
    if not marks:
        return [text]
    return [text[start:marks[i + 1] if i + 1 < len(marks) else len(text)] for i, start in enumerate(marks)]


def handler_head(part):
    """A handler's own text, ahead of its first contract"""
    first = re.search(r"<(?:Career)?Contract\s", part)
    return part[:first.start()] if first else part


def is_offered(tag, head):
    """Whether the game offers a contract (`tag`, its opening tag) under a
    handler (`head`, handler_head). notForRelease="1" is the files' own word
    for what it does not, on the one or on the other: 5.0 switched the escorts
    of Eckhart, Foxwell and Headhunters off by their handlers alone, renamed
    "..._EscortShips_Nyx(NFR)". None of the 5.0 logs at hand names a contract
    under such a handler; one of 4.10.2 names an escort"""
    handler = HANDLER.match(head)
    return not any('notForRelease="1"' in opening for opening in (tag, handler.group(0) if handler else ""))


def handler_strings(part):
    """The title and briefing keys a handler gives every contract under it
    that names none of its own: its <contractParams>, ahead of its first
    contract - Adagio's salvage claims, the Bounty Hunters Guild's rehires,
    Tar Pits' cover-ups. A contract's own win over them, they over the
    template's (no contract in the files has both of the last two)."""
    head = handler_head(part)
    title = re.search(r'<ContractStringParam param="Title" value="@?([^"\s]+)"', head)
    desc = re.search(r'<ContractStringParam param="Description" value="@?([^"\s]+)"', head)
    return (title.group(1) if title else ""), (desc.group(1) if desc else "")


def strings_in(text):
    """{parameter: key} of the strings a piece of a contract file sets: Title,
    Description, Contractor ..."""
    return dict(re.findall(r'<ContractStringParam param="(\w+)" value="@?([^"\s]+)"', text))


def texts_of(block, tag, head):
    """[(title key, briefing key)] the game can show for a contract (`tag`,
    its opening tag) under a handler (`head`, handler_head): first its own,
    else its handler's, for a title else its template's. After it those of
    the sub-contracts that bring others - Citizens for Prosperity's defence of
    a ship in Nyx is called "Help Ambushed Convoy" in one of its three, and
    94 such titles and 71 briefings went unread here before"""
    own, (h_title, h_desc) = strings_in(override_layer(block, "paramOverrides")[1]), handler_strings(head)
    template = re.search(r'template="([0-9a-f-]{36})"', tag)
    title = own.get("Title") or h_title or (template_titles.get(template.group(1), "") if template else "")
    texts = [(title, own.get("Description") or h_desc)]
    for sub in re.findall(r"<SubContract\b[^>]*>(.*?)</SubContract>", block, re.S):
        other = strings_in(sub)
        texts.append((other.get("Title") or texts[0][0], other.get("Description") or texts[0][1]))
    return list(dict.fromkeys(texts))


# A slot's words: the options of the property that goes by its name,
#   <MissionProperty extendedTextToken="ReputationRank"> ...
#     <MissionPropertyValueOption_StringHash textId="@RepStanding_TransportGuild_Rank2" .../>
WORD_SLOT = re.compile(r'<MissionProperty\b[^>]*extendedTextToken="(\w+)"[^>]*>(.*?)</MissionProperty>', re.S)


def word_slots(block, head):
    """{slot: [the words the game can put in for it]} of a contract under a
    handler (`head`, handler_head), the contract's own over its handler's"""
    slots = {}
    for text in (head, block):
        for slot, body in WORD_SLOT.findall(text):
            keys = re.findall(r'<MissionPropertyValueOption_StringHash textId="@([^"\s]+)"', body)
            words = [w for w in map(clean_title, dict.fromkeys(keys)) if w]
            if words:
                slots[slot] = words
    return slots


SLOT_ALONE = re.compile(r"\[[^\]]*\]")      # "[TITLE]", "[DESCRIPTION]": a notice board's, whose sub-contracts name them


def title_of(block, tag, head, org):
    """A contract's title as the game shows it, "" for none. Where its
    sub-contracts bring titles of their own the game shows one of them: all
    are given, side by side, as an outfit's are (see fill_contractor_slots) -
    without the slot alone that the contract itself has then"""
    words = word_slots(block, head)
    shown = [" ".join(clean_title(key, org, words).replace(r"\n", " ").split()) for key, _desc in texts_of(block, tag, head)]
    shown = list(dict.fromkeys(filter(None, shown)))
    return " / ".join([title for title in shown if not SLOT_ALONE.fullmatch(title)] or shown)


def briefing_of(block, tag, head, org):
    """A contract's briefing with the words the contract has for its slots -
    the size of the containers a haul comes in -, "" for none"""
    text = clean_title(texts_of(block, tag, head)[0][1], org, word_slots(block, head))
    return "" if SLOT_ALONE.fullmatch(text) else text


def contractor_of(block, head, outfit):
    """Who offers a contract under a handler (`head`, handler_head), by name:
    the outfit the game names under its title - the contract's own Contractor
    string, else its handler's -, else `outfit` (offering_outfit), else that
    string as it reads. "" where it is a slot the game fills in, as the notice
    boards' ~mission(Owner). By the outfit alone, as read here before, Bit
    Zeros' 24 ship heists went under Headhunters and Citizens For Prosperity,
    whose rank they ask for."""
    key = strings_in(override_layer(block, "paramOverrides")[1]).get("Contractor") or strings_in(head).get("Contractor", "")
    name = clean_title(key)
    return (faction_names.get(outfit_named(key), "") if key else "") or faction_names.get(outfit, "") \
        or ("" if name.startswith("[") else name)


AVAILABILITY = re.compile(r'hideInMobiGlas="(\d)"\s+missionBoardAvailability="(\w+)"')


def offered_on(block, head):
    """Where the player takes the contract up: "mobiglas" - in the mobiGlas;
    "board" - only at a guild's board (hidden in the mobiGlas,
    missionBoardAvailability Career: the game's "Guild Contracts", on the map
    "Merc. Contracts" and the like); "notice" - only at a notice board; "" -
    some other way (a chain, a person). The contract's own availability
    first, else its handler's (`head`, handler_head)"""
    m = AVAILABILITY.search(block) or AVAILABILITY.search(head)
    if not m:
        return ""
    if m.group(1) == "0":
        return "mobiglas"
    return {"Career": "board", "Notice": "notice"}.get(m.group(2), "")


# ---- what a contract overrides ----------------------------------------------
# Three layers again, each one over the one above it, by the parameter's name:
#
#   the base          for what blocks a contract, its handler's
#                       <defaultAvailability onceOnly="0" hasPersonalCooldown="1"
#                         personalCooldownTime="15" abandonedCooldownTime="15" ...>
#                     for sharing it, its template's
#                       <additionalParams canBeShared="1" ...>
#   the handler       <contractParams> <intParamOverrides>
#                       <ContractIntParam param="PersonalCooldownTime" value="30" />
#   the contract      <paramOverrides> and the same
#
# The example is Ling Family's hauls in the mobiGlas: 30 minutes, not 15. By
# the base alone, as read here before, 60 of 5.0's 2,557 contracts were
# blocked for a wrong time after completing them, and 51 that can be done only
# once did not say so. (A sub-contract can name terms too; the 11 contracts
# with such say the same themselves.)
def effective_params(block, head, base):
    """{parameter: value} for a contract under a handler (`head`,
    handler_head): the attributes of the tag `base`, over them what the
    handler overrides, over both what the contract does"""
    params = {name[0].upper() + name[1:]: int(value) for name, value in re.findall(r'(\w+)="(-?\d+)"', base)}
    for _attributes, body in (override_layer(head, "contractParams"), override_layer(block, "paramOverrides")):
        params.update((name, int(value)) for name, value in
                      re.findall(r'<Contract(?:Bool|Int)Param param="(\w+)" value="(-?\d+)"', body))
    return params


# canReacceptAfterAbandoning="0" does not mean "gone for good": all 141
# templates that carry it also carry an abandon cooldown of 1 or 15 minutes. It
# means "not right away", which the cooldown beside it already says - so
# nothing is made of the flag, and only the cooldown is carried.
def terms_of(block, head):
    """(minutes blocked after completing it, minutes blocked after abandoning
    it, whether it can only ever be done once) of a contract under a handler
    (`head`, handler_head)"""
    avail = re.search(r"<defaultAvailability[^>]*>", head)
    terms = effective_params(block, head, avail.group(0) if avail else "")
    cool_done = terms.get("PersonalCooldownTime", 0) if terms.get("HasPersonalCooldown") else 0
    return cool_done, terms.get("AbandonedCooldownTime", 0), terms.get("OnceOnly") == 1


def can_be_shared(block, tag, head):
    """Whether a contract (`tag`, its opening tag) under a handler (`head`,
    handler_head) can be shared: it can unless something says no"""
    template = re.search(r'template="([0-9a-f-]{36})"', tag)
    base = template_params.get(template.group(1), "") if template else ""
    return effective_params(block, head, base).get("CanBeShared") != 0


def buy_in(block):
    """The aUEC to pay for taking a contract, 0 for none. Nothing overrides
    <contractResults contractBuyInAmount="13500" timeToComplete=...>"""
    m = re.search(r'<contractResults [^>]*?contractBuyInAmount="([\d.]+)"', block)
    return int(float(m.group(1))) if m else 0


def blueprint_while_running(block):
    """Whether a blueprint of the contract comes while it runs. A reward's five
    flags are the ends it is for, the first a contract completed, the second
    one in progress. In 5.0 that is what the player is to make for it: the
    Metamaterial Tests of seven of Wikelo's vehicle trades, the propulsor of
    Foxwell's Orison Relief"""
    return any(re.findall(r'<Bool value="(\d)"', reward)[1:2] == ["1"] for reward in
               re.findall(r"<BlueprintRewards [^>]*(?<!/)>(.*?)</BlueprintRewards>", block, re.S))


DANGER = re.compile(r'<MissionProperty[^>]*extendedTextToken="Danger"[^>]*>(.*?)</MissionProperty>', re.S)


def danger_keys(block, head):
    """The keys of the words the game puts in for ~mission(Danger) - a
    bounty's risk in its title and under RISK ASSESSMENT (hurston_danger_007:
    "High-Risk Target"): the options of the contract's Danger property, else
    its handler's"""
    m = DANGER.search(block) or DANGER.search(head)
    return list(dict.fromkeys(re.findall(r'textId="@([^"\s]+)"', m.group(1)))) if m else []


def wanted_goods(block, head):
    """What a gathering order asks for, by name: the mined materials of its
    rows (order_of: Pouchweed, or Bexalite and Hephaestanite) and what is
    carried home (carried_names: Irradiated Valakkar Pearl (Grade AAA)) -
    the contract's own words for its variants"""
    order = order_of(block, head)
    names = [row[0] for row in order["rows"]] if order else []
    if gathering(head):
        names += [carried_names[guid] for guid in re.findall(r'entityClass="([0-9a-f-]{36})"', hauling_body(block))
                  if guid in carried_names]
    return list(dict.fromkeys(names))


# ---- contracts -----------------------------------------------------------

def key_records(block, head, gen_name):
    """ALL_CONTRACT_KEYS' records of a contract under a handler (`head`,
    handler_head): one for each pair of texts the game can show for it"""
    tag = block[:block.find(">") + 1]
    debug = (re.search(r'debugName="([^"]*)"', block) or [None, ""])[1]
    record = {"debug": debug, "contract": gen_name + "/" + debug if gen_name and debug else "",
              "standing": standing_names.get((re.search(r'minStanding="([0-9a-f-]{36})"', block) or [None, ""])[1], ""),
              "bp": "blueprintPool" in block, "unreleased": not is_offered(tag, head),
              "rep": reputation_of(block), "offered": offered_on(block, head), "danger": danger_keys(block, head),
              "wants": wanted_goods(block, tag),
              **{k: v for k, v in contract_facts(block).items() if k in ("score", "level", "ships", "from", "to")}}
    return [{"titleKey": title, "descKey": desc, **record} for title, desc in texts_of(block, tag, head)]


per_tag = collections.defaultdict(list)
contract_pools = {}      # a contract's own id -> the pools it pays out of, in the files' order
contract_files = 0
kind_warnings = []       # contracts whose sub-contracts are filed or judged otherwise
untyped = []             # contracts with blueprints the game files under no named tab
for path in walk(os.path.join("contracts", "contractgenerator")):
    text = read_generator(path)
    # The contract by the names Game.log gives it, "generator/debug" (see the
    # ranks below): the generator is the file's own record
    _gen = re.match(r"\s*<ContractGenerator\.(\w+)", text)
    gen_name = _gen.group(1) if _gen else ""
    if "BlueprintRewards" not in text:
        # cut at the handlers first: a contract's block would run on into the
        # next handler's own strings and take them for its
        for part in handler_parts(text):
            for block in re.split(r"(?=<(?:Career)?Contract\s)", part):
                if re.match(r"<(?:Career)?Contract\s", block):
                    all_records += key_records(block, handler_head(part), gen_name)
        continue
    contract_files += 1
    # A file holds one or more handlers, and the FACTION is declared on the
    # handler - the contracts under it carry none of their own. The text is
    # cut at handler boundaries first, so no contract takes the next
    # handler's faction.
    handler_re = re.compile(r"<ContractGeneratorHandler_\w+[^>]*>")
    parts, marks = [], [m.start() for m in handler_re.finditer(text)]
    if marks:
        for i, start in enumerate(marks):
            end = marks[i + 1] if i + 1 < len(marks) else len(text)
            parts.append(text[start:end])
    else:
        parts = [text]

    for part in parts:
        h_head = handler_head(part)
        handler_faction = ""
        hm = re.search(r'factionReputation="([0-9a-f-]{36})"', part)
        if hm:
            handler_faction = hm.group(1)
        # ...and the handler's own word on it, for the ranks: the outfit and
        # the ladder its career contracts' minStanding is on
        handler_tag = re.match(r"<ContractGeneratorHandler_\w+[^>]*>", part)
        handler_tag = handler_tag.group(0) if handler_tag else ""
        handler_scope = (re.search(r'reputationScope="([0-9a-f-]{36})"', handler_tag) or [None, ""])[1]
        handler_outfit = (re.search(r'factionReputation="([0-9a-f-]{36})"', handler_tag) or [None, ""])[1] \
            or handler_faction
        # ...and the outfit's own strings, for a title or briefing that is
        # only a slot into them (see fill_contractor_slots)
        cm = re.search(r'<ContractStringParam param="Contractor" value="@?([^"\s]+)"', part)
        org = organization_for(handler_faction, cm.group(1) if cm else "")
        # ...and its layer of the contracts' tab and legality
        handler_layer = handler_kind(part)

        # A handler holds <CareerContract> entries, <Contract> entries, or
        # both, so the split is at either. Splitting at CareerContract alone
        # glues every plain Contract onto the one before it, and the merged
        # block takes the FIRST title in it - a pool then lands under the
        # wrong contract.
        blocks = re.split(r"(?=<(?:Career)?Contract\s)", part)
        for block in blocks:
            if not re.match(r"<(?:Career)?Contract\s", block):
                continue        # the handler's own text
            all_records += key_records(block, h_head, gen_name)
            if "blueprintPool" not in block:
                continue
            # ...and what the game has not released is not a way to earn
            # anything (one its handler alone keeps back: see is_offered below)
            head = block[:block.find(">") + 1]
            if 'notForRelease="1"' in head:
                continue
            # Its title and briefing, and how long the contract gives you
            texts = texts_of(block, head, h_head)
            title_key, desc_key = texts[0]
            minutes = 0
            mt2 = re.search(r'timeToComplete="(\d+)"', block)
            if mt2:
                minutes = int(mt2.group(1))

            # How hard it is (the hardest of the four axes is what the contract
            # is worth warning about; the score is the game's own weighting of
            # them) and how many enemy ships it puts up at once - which ships
            # they are is behind spawn tags the dump does not define, so the
            # count is all that can honestly be said. (No player count: the
            # only maxGroupSize in a contract is an NPC spawn's group size.)
            facts = contract_facts(block)
            axes, difficulty, score, risk_words = facts["axes"], facts["difficulty"], facts["score"], facts["risk"]

            # What blocks it for this player once done
            cool_done, _cool_abandon, once_only = terms_of(block, h_head)

            # <ContractGenerationParams_Legacy maxInstancesPerPlayer="1"
            #  respawnTime="5" respawnTimeVariation="2" /> - how long after a
            # run ends the contract is generated again, in minutes, give or
            # take the variation. This is the wait a player actually sees
            # after finishing one: hasPersonalCooldown is "0" on most of the
            # handlers, so the personal cooldown above says nothing for them.
            respawn = respawn_var = 0
            gp = re.search(r"<ContractGenerationParams_Legacy[^>]*>", block)
            if gp:
                rt = re.search(r'respawnTime="(\d+)"', gp.group(0))
                rv = re.search(r'respawnTimeVariation="(\d+)"', gp.group(0))
                respawn = int(rt.group(1)) if rt else 0
                respawn_var = int(rv.group(1)) if rv else 0

            # (A ladder for partly finished runs exists in the game files, but
            # only on the hauling templates - none of the contracts that hand
            # out blueprints carries one, so nothing is read for it here.)
            debug = (re.search(r'debugName="([^"]*)"', block) or [None, ""])[1]
            standing = (re.search(r'minStanding="([0-9a-f-]{36})"', block) or [None, ""])[1]
            need = requirement_of(block, handler_outfit, handler_scope)
            award_list = awards_of(block)
            faction = offering_outfit(block, need, handler_outfit) or handler_faction
            contractor = contractor_of(block, h_head, faction)
            title = title_of(block, head, h_head, org) or debug
            awards = reputation_of(block)
            # The tab it is filed under and whether it is unlawful, the
            # contract's own and each sub-contract's (see contract_kinds)
            kinds = [(mission_types.get(t, ""), il, src) for t, il, src in contract_kinds(block, head, handler_layer)]
            if any(k[:2] != kinds[0][:2] for k in kinds):
                kind_warnings.append(f"{debug}: its sub-contracts differ in tab or legality: {sorted(set(kinds))}")
            if not kinds[0][0]:
                untyped.append(debug)
            # A contract can pay out of several pools - Foxwell's Orange
            # "Protect ... and Escort Employees" in Nyx out of one of coolers
            # and one of repeaters, Eckhart's escorts out of three - and the
            # game's own briefing lists them as "Pool 1", "Pool 2". Each pool
            # makes rows of its own here, one per blueprint, so which pools
            # belong to one contract is kept by the contract's own id and
            # handed on (see otherPools below), or a card would show only one
            # pool of the contract.
            contract_id = (re.search(r'\sid="([0-9a-f-]{36})"', head) or [None, ""])[1] or (debug + "|" + path)
            _pools_here = []
            for _ch, _pl in re.findall(r'<BlueprintRewards chance="([\d.]*)"\s+blueprintPool="([0-9a-f-]{36})"', block):
                _entries, _pname = pools.get(_pl) or ([], "")
                _pools_here.append({"chance": float(_ch or 1), "poolName": _pname,
                                    "items": [guid_to_tag.get(g, "") for g, _w in _entries if guid_to_tag.get(g)]})
            contract_records += [{"debug": debug, "titleKey": _tk, "descKey": _dk, "title": title,
                                  "contract": gen_name + "/" + debug if gen_name and debug else "",
                                  "faction": contractor,
                                  "standing": standing_names.get(standing, ""), "pools": _pools_here,
                                  "intro": "intro" in (debug or "").lower() or "intro" in (title_key or "").lower(),
                                  "onceOnly": once_only, "file": path,
                                  "unreleased": not is_offered(head, h_head)} for _tk, _dk in texts]
            if not is_offered(head, h_head):
                continue      # known by its name, for the logs from when it was offered; no way to a blueprint now
            for _c, pool in re.findall(
                    r'<BlueprintRewards chance="([\d.]*)"\s+blueprintPool="([0-9a-f-]{36})"', block):
                contract_pools.setdefault(contract_id, [])
                if pool not in contract_pools[contract_id]:
                    contract_pools[contract_id].append(pool)
            for chance, pool in re.findall(
                    r'<BlueprintRewards chance="([\d.]*)"\s+blueprintPool="([0-9a-f-]{36})"', block):
                entries, pool_name = pools.get(pool) or ([], "")
                total = sum(w for _g, w in entries) or 1.0
                for guid, weight in entries:
                    tag = guid_to_tag.get(guid)
                    if not tag:
                        continue
                    where, region = runs_in(debug, block, h_head, gen_name, pool_name)
                    per_tag[tag].append({
                        "title": title,
                        "faction": contractor,
                        "systems": where,
                        "region": region,
                        "standing": {"name": standing_names.get(standing, "")},
                        "type": kinds[0][0],
                        "description": clean_title(desc_key, org),
                        "minutes": minutes,
                        "chance": float(chance or 1),      # the contract's own roll
                        "poolSize": len(entries),          # how many blueprints share the pool
                        "difficulty": difficulty,
                        "score": score,
                        "risk": risk_words,
                        "ships": facts["ships"],
                        "axes": axes,
                        "illegal": kinds[0][1],
                        "kinds": kinds,                    # folded into type and illegal (row_kind)
                        # The first rung of an outfit's ladder: the same
                        # standing as the one above it, but the game offers it
                        # to newcomers rather than everyone (Bit Zeros' "Data
                        # Transfer" beside "Pick Up, Put Down", both Neutral).
                        # Named for it in the files.
                        "intro": "intro" in (debug or "").lower() or "intro" in (title_key or "").lower(),
                        "repAwards": awards,
                        # the same, by GUID, for the planner's ranks
                        "repNeed": need,
                        "repAwardList": award_list,
                        "poolName": pool_name,
                        "poolItems": [tag_name.get(guid_to_tag.get(g, ""), guid_to_tag.get(g, ""))
                                      for g, _w in entries if guid_to_tag.get(g)],
                        "contract": contract_id,
                        "pool": pool,
                        "cooldown": cool_done,
                        "cooldownMax": cool_done,          # another where the row's contracts differ
                        "onceOnly": once_only,
                        "respawn": respawn,
                        "respawnVar": respawn_var,
                        "share": (float(chance or 1)) * weight / total,   # ordering only
                    })
print(f"{contract_files} contract files carry blueprint rewards")

mixed_kinds = []         # rows whose contracts are filed or judged differently


def row_kind(tag, row, kinds):
    """(tab, illegal, which layers set the flag) of one row: the contracts
    behind it are all of one title and one outfit, but not always of one tab
    or one legality. Then every tab is named, and the row counts as unlawful
    when any of them is - the player can be handed the unlawful one."""
    tabs = []
    for tab, _illegal, _source in kinds:
        if tab and tab not in tabs:
            tabs.append(tab)
    illegal = any(k[1] for k in kinds)
    sources = sorted({source for _tab, flag, source in kinds if flag == illegal})
    if len({k[:2] for k in kinds}) > 1:
        mixed_kinds.append((tag, row["title"], row["faction"], sorted(set(kinds))))
    return " / ".join(tabs), illegal, ", ".join(sources)


out_rows = {}
for tag, rows in per_tag.items():
    folded = collections.OrderedDict()
    for r in rows:
        key = (r["title"], r["faction"])
        cur = folded.get(key)
        if cur:
            cur["count"] += 1
            cur["share"] = max(cur["share"], r["share"])
            # The same contract can run in several regions; collect them all
            for part in (r.get("region"), *r.get("systems", [])):
                if part and part not in cur["regions"]:
                    cur["regions"].append(part)
            if r.get("contract") and r["contract"] not in cur["contracts"]:
                cur["contracts"].append(r["contract"])
            # What blocks the player can differ: the least and the most of the
            # minutes, once only where every one of them is
            cur["cooldown"] = min(cur["cooldown"], r["cooldown"])
            cur["cooldownMax"] = max(cur["cooldownMax"], r["cooldown"])
            cur["onceOnly"] = cur["onceOnly"] and r["onceOnly"]
            cur["repVariants"].append({"standing": r["standing"]["name"], "awards": r.get("repAwards") or {}})
            cur["kinds"].extend(r["kinds"])
        else:
            folded[key] = dict(r, count=1,
                               regions=[x for x in (r.get("region"), *r.get("systems", [])) if x],
                               contracts=[r["contract"]] if r.get("contract") else [],
                               repVariants=[{"standing": r["standing"]["name"], "awards": r.get("repAwards") or {}}],
                               kinds=list(r["kinds"]))
    # The other pools the contracts behind a row pay out of, each as the
    # blueprints it names - the row's own pool is poolItems
    for row in folded.values():
        row["type"], row["illegal"], row["illegalFrom"] = row_kind(tag, row, row.pop("kinds"))
        others = []
        for cid in row.get("contracts", []):
            for pg in contract_pools.get(cid, []):
                if pg != row.get("pool") and pg not in others:
                    others.append(pg)
        row["otherPools"] = []
        for pg in others:
            entries, _name = pools.get(pg) or ([], "")
            names = [tag_name.get(guid_to_tag.get(g, ""), guid_to_tag.get(g, ""))
                     for g, _w in entries if guid_to_tag.get(g)]
            if names:
                row["otherPools"].append(names)
        row.pop("contracts", None)
        row.pop("contract", None)
        row.pop("pool", None)
        # what completing it awards, over every variant behind the row; the
        # variants themselves stay in the json, rank by rank, for whatever
        # comes to plan with them
        row.pop("repAwards", None)
        row["reputation"] = reputation_text(v["awards"] for v in row["repVariants"])
    # Every contract, so the choice is the player's. Sorted by employer, then
    # by the smallest pool (fewest blueprints to share with), then by name.
    ranked = sorted(folded.values(),
                    key=lambda x: (x["faction"], x.get("poolSize") or 99, x["title"]))
    out_rows[tag] = {
        "contracts": len(rows),
        "factions": len({r["faction"] for r in folded.values() if r["faction"]}),
        "sources": ranked,
    }

# The tabs and the unlawful rows, for the eye
tab_rows = collections.Counter(s["type"] or "(no tab)" for e in out_rows.values() for s in e["sources"])
print(f"{sum(tab_rows.values())} rows by tab: " + ", ".join(f"{t} {n}" for t, n in tab_rows.most_common()))
unlawful = collections.Counter(s["illegalFrom"] for e in out_rows.values() for s in e["sources"] if s["illegal"])
print(f"{sum(unlawful.values())} rows unlawful, the flag set by: "
      + ", ".join(f"{t} {n}" for t, n in unlawful.most_common()))
if untyped:
    print(f"{len(set(untyped))} contracts with blueprints are filed under no named tab: "
          + ", ".join(sorted(set(untyped))))
for w in kind_warnings:
    print("  WARNING " + w)
if mixed_kinds:
    print(f"{len(mixed_kinds)} rows ({len({(t, f) for _g, t, f, _k in mixed_kinds})} titles) stand for contracts "
          f"filed or judged differently:")
    for title, faction in sorted({(t, f) for _g, t, f, _k in mixed_kinds}):
        kinds = sorted({k for _g, t, f, ks in mixed_kinds if (t, f) == (title, faction) for k in ks})
        print(f"    {faction:28s} {title[:60]:60s} {kinds}")

# What the outfits' own strings filled in, for the eye: every slot with the
# keys it took, and what is still a bare slot after all
if slot_log:
    print(f"{len(slot_log)} outfit slots filled:")
    for (outfit, slot), keys in slot_log.items():
        print(f"    {outfit:28s} {slot:36s} <- {', '.join(keys)}")
for w in slot_warnings:
    print("  WARNING " + w)
bare = collections.Counter()
for tag_rows in per_tag.values():
    for r in tag_rows:
        for field in ("title", "description"):
            for m in re.findall(r"\[CONTRACTOR\|(\w+)\]", r.get(field) or ""):
                bare[(r.get("faction") or "?", m)] += 1
if bare:
    print(f"{sum(bare.values())} rows still carry a bare outfit slot:")
    for (outfit, slot), n in bare.most_common():
        print(f"    {n:4d}  {outfit:28s} [CONTRACTOR|{slot}]")
else:
    print("no row is left with a bare outfit slot")

json.dump(out_rows, io.open(out, "w", encoding="utf-8"), indent=1)
print(f"{len(out_rows)} blueprints have contracts; wrote {out}")

if reference and os.path.exists(reference):
    ref = json.load(io.open(reference, encoding="utf-8"))
    both = set(ref) & set(out_rows)
    only_ref = set(ref) - set(out_rows)
    only_mine = set(out_rows) - set(ref)
    same_count = sum(1 for t in both if ref[t]["contracts"] == out_rows[t]["contracts"])
    print(f"against {os.path.basename(reference)}: {len(both)} blueprints in both "
          f"({same_count} with the same contract count), {len(only_ref)} only there, "
          f"{len(only_mine)} only here")
    for t in sorted(both)[:3]:
        print(f"  {t}: mine {out_rows[t]['contracts']} / ref {ref[t]['contracts']}")
        print(f"    mine: {out_rows[t]['sources'][0]['title'][:60]!r}")
        print(f"    ref : {ref[t]['sources'][0]['title'][:60]!r}")

for _var, _records in (("BP_CONTRACT_KEYS", contract_records), ("ALL_CONTRACT_KEYS", all_records)):
    _out = os.environ.get(_var, "")
    if _out:
        with open(_out, "w", encoding="utf-8") as _f:
            json.dump(_records, _f, ensure_ascii=False, indent=1)
        print("%d records written to %s" % (len(_records), _out))

# ---- every contract's rank and reputation ------------------------------------
# For the planner's ranks: the player's own logs say which contracts they
# took and finished, by the names the game gives them in
#   Creating objective marker: missionId [..], generator name [Covalex_Hauling],
#   contract [HaulCargo_AToB_Interstellar_Bulk_Plas_Scr_Cob]
# - the generator is the contract file's own record, the contract its
# debugName. Neither alone is enough: that debug name is a Master contract
# of Covalex's and a Rookie one of Red Wind's. Every contract of every file,
# with blueprints or without - a rank is earned on all of them.
rep_out = os.environ.get("REPUTATION_JSON", "")


# ---- the Missions window's Database ------------------------------------------
# Every contract once more, with or without blueprints: what the Blueprints
# window's contract card says of the ones that pay out a recipe, for all of
# them. Read the same way as the blueprint rows above, so the same contract
# says the same thing in both windows.
def mission_facts(block, head, part, handler, debug, org):
    """Where it runs, its tab and legality, its briefing, how hard it is, how
    soon it comes back and what blocks it, what taking it costs, whether it
    can be shared and whether a blueprint comes while it runs, whether the
    game offers it at all - and which handler does: the contracts of one
    handler are the rungs of one career"""
    h_head = handler_head(part)
    facts = contract_facts(block)
    kinds = contract_kinds(block, head, handler_kind(part))
    systems, region = runs_in(debug, block, h_head, handler.split("#")[0])
    respawn = respawn_var = 0
    gp = re.search(r"<ContractGenerationParams_Legacy[^>]*>", block)
    if gp:
        respawn = int((re.search(r'respawnTime="(\d+)"', gp.group(0)) or [None, 0])[1])
        respawn_var = int((re.search(r'respawnTimeVariation="(\d+)"', gp.group(0)) or [None, 0])[1])
    cool_done, cool_abandon, once_only = terms_of(block, h_head)
    return {"systems": systems, "region": region, "type": mission_types.get(kinds[0][0], ""),
            "illegal": bool(kinds[0][1]), "description": briefing_of(block, head, h_head, org),
            "axes": facts["axes"], "score": facts["score"], "risk": facts["risk"], "ships": facts["ships"],
            "respawn": respawn, "respawnVar": respawn_var, "cooldown": cool_done, "abandon": cool_abandon,
            "onceOnly": once_only, "buyIn": buy_in(block), "shareable": can_be_shared(block, head, h_head),
            "bpWhileRunning": blueprint_while_running(block), "offered": is_offered(head, h_head), "handler": handler}


if rep_out:
    rep_contracts = {}
    twice = 0
    handler_mark = re.compile(r"<ContractGeneratorHandler_\w+[^>]*>")
    for path in walk(os.path.join("contracts", "contractgenerator")):
        text = read_generator(path)
        gen = re.match(r"\s*<ContractGenerator\.(\w+)", text)
        if not gen:
            continue
        marks = [m.start() for m in handler_mark.finditer(text)] or [0]
        for i, start in enumerate(marks):
            part = text[start:marks[i + 1] if i + 1 < len(marks) else len(text)]
            tag = handler_mark.match(part)
            tag = tag.group(0) if tag else ""
            h_outfit = (re.search(r'factionReputation="([0-9a-f-]{36})"', tag) or [None, ""])[1]
            h_scope = (re.search(r'reputationScope="([0-9a-f-]{36})"', tag) or [None, ""])[1]
            # the outfit's own strings, as the blueprint rows above get them:
            # the same contract has to come out under the same title here
            h_any = (re.search(r'factionReputation="([0-9a-f-]{36})"', part) or [None, ""])[1]
            h_contractor = re.search(r'<ContractStringParam param="Contractor" value="@?([^"\s]+)"', part)
            h_org = organization_for(h_any, h_contractor.group(1) if h_contractor else "")
            h_head = handler_head(part)
            for block in re.split(r"(?=<(?:Career)?Contract\s)", part):
                if not re.match(r"<(?:Career)?Contract\s", block):
                    continue
                head = block[:block.find(">") + 1]
                if 'notForRelease="1"' in head:
                    continue
                debug = (re.search(r'debugName="([^"]*)"', head) or re.search(r'debugName="([^"]*)"', block)
                         or [None, ""])[1]
                if not debug:
                    continue
                outfit = h_outfit or (re.search(r'factionReputation="([0-9a-f-]{36})"', block) or [None, ""])[1]
                rec = {"need": requirement_of(block, outfit, h_scope), "awards": awards_of(block),
                       "title": title_of(block, head, h_head, h_org) or debug,
                       "order": order_of(block, head)}
                # ...and what the Missions window's Database tells of it
                rec["mission"] = mission_facts(block, head, part, "%s#%d" % (gen.group(1), i), debug, h_org)
                rec["mission"]["contractor"] = contractor_of(
                    block, h_head, offering_outfit(block, rec["need"], h_outfit or h_any) or h_any)
                key = gen.group(1) + "/" + debug
                old = rep_contracts.get(key)
                if old:
                    # the same names twice in one file: what the logs cannot
                    # tell apart counts at the lower rank - at the same one it
                    # is the one on offer - and the smaller award
                    twice += 1
                    keep = min((old, rec), key=lambda r: (standing_min.get(r["need"][2], 0) if r["need"] else -1,
                                                          not r["mission"]["offered"]))
                    mine = {(f, s): a for f, s, a in rec["awards"]}
                    keep["awards"] = [[f, s, min(a, mine[(f, s)])] for f, s, a in old["awards"] if (f, s) in mine]
                    # ...and where the game offers one of them alone, the
                    # window tells of that one
                    offered = [r["mission"] for r in (old, rec) if r["mission"]["offered"]]
                    if len(offered) == 1:
                        keep["mission"] = offered[0]
                    rep_contracts[key] = keep
                else:
                    rep_contracts[key] = rec
    scopes, outfits = set(), set()
    for rec in rep_contracts.values():
        if rec["need"] and rec["need"][1] in ladders:
            outfits.add(rec["need"][0])
            scopes.add(rec["need"][1])
        for f, s, _a in rec["awards"]:
            if s in ladders:
                outfits.add(f)
                scopes.add(s)
    with open(rep_out, "w", encoding="utf-8") as _f:
        json.dump({
            "ladders": {s: {"name": rep_scope.get(s, ""),
                            "ranks": [{"guid": r, "name": standing_names.get(r, ""), "min": standing_min[r],
                                       "gated": standing_gated.get(r, False)} for r in ladders[s]]}
                        for s in sorted(scopes)},
            "factions": {f: faction_names.get(f, "") for f in sorted(outfits)},
            "standings": {r: standing_min[r] for r in sorted(standing_min)},
            "contracts": [dict(key=k, **v) for k, v in sorted(rep_contracts.items())],
        }, _f, ensure_ascii=False, indent=1)
    print_left_open(rep_contracts)
    asking = sum(1 for v in rep_contracts.values() if v["need"])
    orders = sum(1 for v in rep_contracts.values() if v["order"])
    kept_back = sum(1 for v in rep_contracts.values() if not v["mission"]["offered"])
    print("%d contracts by generator and debug name (%d asked for twice, %d not offered), %d ask for a rank, %d are "
          "gathering orders; %d ladders, %d outfits written to %s" % (len(rep_contracts), twice, kept_back, asking,
                                                                      orders, len(scopes), len(outfits), rep_out))
