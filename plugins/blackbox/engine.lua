-- When to back up, backing up, pruning and restoring - SC Blackbox's
-- BackupEngine, Watcher, RestoreEngine and the notices of its AppHost, with
-- the custom characters as a part of their own. The files and the backups'
-- folder are Bedrock's (bedrock.game, bedrock.backups): the same folder and
-- form as SC Blackbox, so each reads the other's backups.

local diff = bedrock.require("diff")
local K = bedrock.require("keep")

local G, B = bedrock.game, bedrock.backups

local E = {}

E.SETTLE_MS = 6000        -- files unchanged this long before a backup
E.QUIET_MS = 300000       -- ...while Star Citizen runs: a change left alone this long
E.AFTER_EXIT_MS = 8000    -- after Star Citizen closes
E.YIELD_MS = 20000        -- while SC Blackbox runs: it backs up first
E.REFRESH_MS = 30000      -- the lists read again (SC Blackbox's backups)
E.VERSIONS_MS = 600000    -- the game's versions read again

local XML = { keybinds = true, settings = true }
local CHARS = { characters = true }

-- ---- what is kept between runs of Bedrock -----------------------------------
-- ignored  channel -> the id of the reset backup whose notice was ignored
-- auto     channel -> {id -> why}: the kept marks the rule set, for reasons
--          SC Blackbox's own rule does not know ("weekly", "last in 4.10.2");
--          a kept mark not in it is the player's
-- names    channel -> {build -> version}: what the launcher's logs called a
--          build once (they are cut off after a while)
-- oldest   (1.1) channel -> the id of its oldest backup, marked kept once:
--          that mark is the rule's now
local S = bedrock.load() or {}
S.ignored = S.ignored or {}
S.auto = S.auto or {}
S.names = S.names or {}
local function save() bedrock.save(S) end

-- ---- channels ----------------------------------------------------------------
-- E.states: one per channel, in the game's order:
--   name, aliases, stamp (of the files when last seen), changedAt, pending,
--   list (its backups, newest first), listAt, notice, dismissed (stamp)
E.states = {}
E.byName = {}
E.notices = {}
E.status = nil            -- { kind, channel, text } of the latest event
E.running = nil           -- Star Citizen, as last seen

local function now() return bedrock.now() end

function E.state(name)
  return E.byName[name]
end

-- The channels beside the game's folder; true where they changed
function E.refreshChannels()
  local list = G.channels() or {}
  local states, byName, changed = {}, {}, #list ~= #E.states
  for i, c in ipairs(list) do
    local st = E.byName[c.name]
    if not st then
      st = { name = c.name, fresh = true }
      changed = true
    elseif E.states[i] ~= st then
      changed = true
    end
    st.aliases = c.aliases or {}
    states[#states + 1] = st
    byName[c.name] = st
  end
  E.states, E.byName = states, byName
  return changed
end

-- The player's day of a time (K.dayOf), by Bedrock's words for it: "29 Nov
-- 18:00" in the player's time, the year from the time itself
function E.dayOfMs(ms)
  local d, mon = bedrock.date(ms):match("^(%d+) (%a+)")
  local utc = ms // 86400000
  for k = -1, 1 do
    local _, m, dd = K.dateOf(utc + k)
    if dd == tonumber(d) and K.MONTHS_SHORT[m] == mon then return utc + k end
  end
  return utc
end

function E.today()
  return E.dayOfMs(now())
end

-- A channel's backups, newest first, read again when older than REFRESH_MS
-- or `again`; each with its day
function E.list(name, again)
  local st = E.byName[name]
  if not st then return {} end
  if again or not st.list or now() - (st.listAt or 0) > E.REFRESH_MS then
    st.list = B.list(name) or {}
    st.listAt = now()
    for _, b in ipairs(st.list) do b.day = K.idDay(b.id) or E.dayOfMs(b.created) end
  end
  return st.list
end

-- SC Blackbox's settings: the folder, keep and keepdistinct
local whereAt, whereIs = 0, nil
function E.where()
  if not whereIs or now() - whereAt > E.REFRESH_MS then
    whereIs, whereAt = B.where(), now()
  end
  return whereIs
end

-- Bedrock's versions with the names the launcher's logs once gave: a build
-- they no longer name ("12913470") is the version it was, one version again
local function named(name, list)
  local known = S.names[name] or {}
  S.names[name] = known
  local learned = false
  for _, v in ipairs(list) do
    if v.version ~= tostring(v.build) then
      for _, b in ipairs(v.builds or { v.build }) do
        if known[tostring(b)] ~= v.version then
          known[tostring(b)] = v.version
          learned = true
        end
      end
    end
  end
  if learned then save() end
  local out, byName = {}, {}
  for _, v in ipairs(list) do
    local version = v.version
    if version == tostring(v.build) then version = known[version] or version end
    local w = byName[version]
    if not w then
      w = { version = version, build = v.build, since = v.since }
      byName[version] = w
      out[#out + 1] = w
    elseif v.since < w.since then
      w.build, w.since = v.build, v.since
    end
  end
  table.sort(out, function(a, b) return a.since < b.since end)
  return out
end

-- The game's versions on a channel, oldest first ({version, build, since});
-- nil where Bedrock cannot tell them (before 3.1). Read again now and then,
-- and when Star Citizen starts or closes.
local versionsOf, versionsAt, versionsWhileRunning = {}, {}, nil
function E.versions(name)
  if not G.versions then return nil end
  if E.running ~= versionsWhileRunning then
    versionsOf, versionsAt, versionsWhileRunning = {}, {}, E.running
  end
  local v = versionsOf[name]
  if not v or now() - (versionsAt[name] or 0) > E.VERSIONS_MS then
    v = named(name, G.versions(name) or {})
    versionsOf[name], versionsAt[name] = v, now()
  end
  return v
end

-- The version current at a time; nil before the first known
function E.versionAt(versions, ms)
  local at
  for _, v in ipairs(versions or {}) do
    if v.since <= ms then at = v end
  end
  return at
end

-- ---- backing up (BackupEngine.Run) -------------------------------------------

-- The characters a backup stands for: those of the newest backup from
-- `from` on (list index) that counts them or has some - Bedrock's backups
-- count them, SC Blackbox's leave them out. None where there is no such one.
-- `read`: B.files, or one that keeps what it read
local function baselineChars(name, list, from, read)
  for i = from or 1, #list do
    local b = list[i]
    if b.counted or (b.characters or 0) > 0 then
      local files = (read or B.files)(name, b.id)
      return diff.set(files or {}, CHARS), b
    end
  end
  return diff.set({}, CHARS), nil
end
E.baselineChars = baselineChars

local function findBackup(list, id)
  for i, b in ipairs(list) do
    if b.id == id then return b, i end
  end
  return nil
end
E.findBackup = findBackup

-- ---- keeping (keep.lua) ----------------------------------------------------------

local autoChanges = 0

-- Whether the player keeps a backup by hand: a kept mark the rule did not set
function E.byHand(name, b)
  return b.kept and not (S.auto[name] or {})[b.id]
end

-- Why each backup of a channel is kept, today ({id -> reasons}), and what
-- the rule takes next - worked out again when the list, the day, the
-- versions or the marks change
local reasonsOf = {}
function E.reasonsFor(name, list)
  list = list or E.list(name)
  local today, versions = E.today(), E.versions(name)
  local c = reasonsOf[name]
  if not (c and c.list == list and c.today == today and c.versions == versions and c.marks == autoChanges) then
    local where = E.where()
    local auto = S.auto[name] or {}
    local opt = { today = today, now = now(), keep = where.keep, keepdistinct = where.keepdistinct,
      versions = versions, byHand = function(b) return b.kept and not auto[b.id] end }
    c = { list = list, today = today, versions = versions, marks = autoChanges, opt = opt,
      reasons = K.reasons(list, opt) }
    reasonsOf[name] = c
  end
  return c.reasons, c
end

function E.nextToGo(name, list)
  local _, c = E.reasonsFor(name, list)
  c.next = c.next or K.nextToGo(c.list, c.opt)
  return c.next
end

-- SC Blackbox prunes by its own rule - the newest `keep`, the newest of
-- each keybind set, what is kept - and may run beside Bedrock: a backup kept
-- for a reason it does not know is marked kept (remembered in S.auto, with
-- why), and the mark taken off when the reason ends. Whether a mark changed.
function E.retain(name, list, reasons)
  local auto = S.auto[name] or {}
  S.auto[name] = auto
  local changed, marked, present = false, false, {}
  for _, b in ipairs(list) do
    present[b.id] = true
    local why, mine = K.lasting(reasons[b.id]), auto[b.id]
    if mine and not why then
      if not b.kept or B.mark(name, b.id, false) then
        if b.kept then
          B.log("Not kept any more: " .. name .. "/" .. b.id .. " (was " .. mine .. ")")
          marked = true
        end
        auto[b.id] = nil
        changed = true
      end
    elseif why and (mine or not b.kept) then
      local markedNow = b.kept
      if not b.kept and B.mark(name, b.id, true) then
        markedNow, marked = true, true
        if not mine then B.log("Kept as " .. why .. ": " .. name .. "/" .. b.id) end
      end
      if markedNow and mine ~= why then
        auto[b.id] = why
        changed = true
      end
    end
  end
  for id in pairs(auto) do
    if not present[id] then
      auto[id] = nil
      changed = true
    end
  end
  if changed then
    autoChanges = autoChanges + 1
    save()
  end
  if marked then E.list(name, true) end
  return marked or changed
end

-- 1.1 kept the oldest backup of each channel forever (S.oldest): its mark
-- is the rule's now, kept while a reason holds
local function takeOverOldest(name, list)
  local id = S.oldest and S.oldest[name]
  if not id then return end
  local b = findBackup(list, id)
  S.auto[name] = S.auto[name] or {}
  if b and b.kept and not S.auto[name][id] then S.auto[name][id] = "the oldest" end
  S.oldest[name] = nil
  if next(S.oldest) == nil then S.oldest = nil end
  autoChanges = autoChanges + 1
  save()
end

-- Every channel's marks as the rule has them (at the start, and now and
-- then: weeks and months end without a backup)
function E.retainAll()
  for _, st in ipairs(E.states) do
    local list = E.list(st.name)
    takeOverOldest(st.name, list)
    E.retain(st.name, list, (E.reasonsFor(st.name, list)))
  end
end

-- By hand: kept, or not. A mark the rule set becomes the player's; one
-- taken off comes back as the rule's where a reason holds. true; nil and why
function E.keepByHand(name, b, on)
  local auto = S.auto[name] or {}
  local ok, why = true, nil
  if on and b.kept and auto[b.id] then
    auto[b.id] = nil
    autoChanges = autoChanges + 1
    save()
  else
    ok, why = B.mark(name, b.id, on)
  end
  local list = E.list(name, true)
  if ok then E.retain(name, list, (E.reasonsFor(name, list))) end
  return ok, why
end

-- Keeps what keep.lua gives a reason and every kept one; removes the rest
function E.prune(name)
  local list = E.list(name, true)
  local reasons = E.reasonsFor(name, list)
  if E.retain(name, list, reasons) then list = E.list(name) end
  local removed = 0
  for _, b in ipairs(list) do
    if not b.kept and not K.any(reasons[b.id]) then
      local ok, why = B.remove(name, b.id)
      if ok then
        B.log("Removed old backup " .. name .. "/" .. b.id)
        removed = removed + 1
      else
        B.log("Could not remove old backup " .. name .. "/" .. b.id .. ": " .. tostring(why))
      end
    end
  end
  if removed > 0 then E.list(name, true) end
  return removed
end

-- One backup of a channel, unless nothing changed since the latest:
-- { status = created | unchanged | nofiles | damaged | failed, backup (the
-- new one, or the latest), previous, looksReset, message }
-- opt: allowDamaged, restoredFrom, restoredParts
function E.run(name, reason, opt)
  opt = opt or {}
  local files, why = G.files(name)
  if not files then return { status = "failed", message = why or "" } end
  local current = diff.set(files)
  local xml = diff.set(files, XML)
  if #xml.list == 0 then return { status = "nofiles" } end
  -- a file Star Citizen is still writing (or a broken one) is not worth keeping
  local bad = diff.damaged(xml)
  if #bad > 0 and not opt.allowDamaged then
    return { status = "damaged", message = table.concat(bad, ", "), files = bad }
  end

  local hashes = bedrock.hashes(files)
  local list = E.list(name, true)
  local latest = list[1]
  local base, counted = baselineChars(name, list, 1)
  local chars = diff.set(files, CHARS)
  local charsSame = diff.same(chars, base)
  if latest and latest.allhash == hashes.all and charsSame then
    return { status = "unchanged", backup = latest }
  end
  local before
  if latest then
    local bf = B.files(name, latest.id)
    if bf then before = diff.set(bf, XML) end
    -- the game also saves a few values by itself while it runs: when nothing
    -- else changed, the latest backup still stands
    if before and charsSame and diff.onlyGameStateDiffers(before, xml) then
      return { status = "unchanged", backup = latest }
    end
  end

  local info = {
    reason = reason,
    restoredfrom = opt.restoredFrom or "",
    restoredparts = opt.restoredParts or "",
    summary = "",
    detail = "",
    flag = "",
    kept = false,
    binds = diff.countBinds(current),
  }
  local looksReset = false
  if not latest then
    info.summary = "First backup"
  else
    local ok = pcall(function()
      if not before then error("the latest backup can't be read") end
      local d = diff.compare(diff.merged(before, base, CHARS), current)
      info.summary = #d.lines == 0 and "Minor file changes" or diff.summary(d)
      info.detail = diff.detail(d, counted == nil)
    end)
    if not ok then
      info.summary = "Changed"
      info.detail = ""
    end
    if reason ~= "restored" and latest.binds >= 10 and info.binds * 2 < latest.binds and latest.binds - info.binds >= 10 then
      info.flag = "reset"
      looksReset = true
    end
  end

  local id, why2 = B.write(name, files, info)
  if not id then
    B.log("Backup of " .. name .. " failed: " .. tostring(why2))
    return { status = "failed", message = why2 or "" }
  end
  B.log("Backup " .. name .. "/" .. id .. " (" .. reason .. "): " .. info.summary .. ", " .. info.binds .. " binds")
  E.prune(name)
  local backup = findBackup(E.list(name), id) or { id = id, created = now(), binds = info.binds, summary = info.summary }
  return { status = "created", backup = backup, previous = latest, looksReset = looksReset, info = info }
end

-- ---- notices (AppHost) ---------------------------------------------------------
-- E.notices[channel]: { kind = reset | nofiles | damaged, before, after,
-- restoreTarget, diffFrom, diffTo (nil: the files now), filesProblem, files }

local function setNotice(name, notice)
  E.notices[name] = notice
  bedrock.redraw()
end

local function resetNotice(before, after)
  return { kind = "reset", before = before, after = after, restoreTarget = before, diffFrom = before, diffTo = after }
end

local function dismissed(st)
  return st.dismissed ~= nil and st.dismissed == st.stamp
end

local function onChecked(st, reason, r)
  local name = st.name
  local current = E.notices[name]
  if r.status == "created" then
    E.status = { kind = "saved", channel = name, text = r.backup.summary or "" }
    if r.looksReset and r.previous and reason ~= "before-restore" and reason ~= "restored" then
      setNotice(name, resetNotice(r.previous, r.backup))
    elseif current and current.filesProblem then
      setNotice(name, nil)
    elseif current and current.diffTo and (r.backup.binds or 0) * 2 >= (current.restoreTarget.binds or 0) then
      setNotice(name, nil)   -- the binds are back
    end
  elseif r.status == "unchanged" then
    if current and current.filesProblem then setNotice(name, nil) end
  elseif r.status == "nofiles" then
    local latest = E.list(name)[1]
    if latest and not dismissed(st) then
      setNotice(name, { kind = "nofiles", filesProblem = true, restoreTarget = latest, diffFrom = latest })
    end
  elseif r.status == "damaged" then
    B.log(name .. ": can't read " .. (r.message or ""))
    local latest = E.list(name)[1]
    if latest and not E.running and not dismissed(st) then
      setNotice(name, { kind = "damaged", filesProblem = true, restoreTarget = latest, diffFrom = latest,
        files = r.files })
    end
  elseif r.status == "failed" then
    E.status = { kind = "failed", channel = name, text = r.message or "" }
  end
  bedrock.redraw()
end

-- A reset noticed earlier, neither restored nor ignored, shows again after a
-- start, as long as the binds are still missing
function E.showOpenResets()
  for _, st in ipairs(E.states) do
    if not E.notices[st.name] then
      local all = E.list(st.name)
      local i
      for k, b in ipairs(all) do
        if b.flag == "reset" and b.reason ~= "before-restore" then
          i = k
          break
        end
      end
      if i and i + 1 <= #all then
        local reset, before = all[i], all[i + 1]
        local restored = false
        for k = 1, i - 1 do
          if all[k].reason == "restored" then restored = true end
        end
        if reset.id ~= S.ignored[st.name] and not restored and all[1].binds * 2 < before.binds then
          setNotice(st.name, resetNotice(before, reset))
        end
      end
    end
  end
end

function E.ignore(name)
  local st = E.byName[name]
  local n = E.notices[name]
  if not st then return end
  st.dismissed = st.stamp
  if n and n.diffTo then
    S.ignored[name] = n.diffTo.id
    save()
  end
  setNotice(name, nil)
end

-- ---- watching (Watcher) --------------------------------------------------------

function E.check(st, reason)
  st.stamp = G.stamp(st.name)
  st.pending = false
  local r = E.run(st.name, reason)
  onChecked(st, reason, r)
  return r
end

function E.checkAll(reason)
  for _, st in ipairs(E.states) do E.check(st, reason) end
end

local started = false
local startAt, gameStartAt, exitAt, refreshAt

-- every 2 s: at the first after Bedrock started a backup ("start"); when
-- Star Citizen starts ("game-start"), a moment after it closes ("game-exit"),
-- and when the files changed and were then left alone: QUIET_MS while the
-- game runs ("while-playing"), so that a slider moved again and again makes
-- one backup, SETTLE_MS when it does not ("change"). While SC Blackbox runs,
-- each waits at least YIELD_MS, so that it backs up first and this finds
-- nothing new.
function E.tick()
  local t = now()
  local yield = G.blackbox()
  local running = G.running()
  if not started then
    started = true
    E.running = running
    E.refreshChannels()
    for _, st in ipairs(E.states) do
      st.stamp = G.stamp(st.name)
      st.fresh = nil
    end
    startAt = yield and t + E.YIELD_MS or t
    refreshAt = t + E.REFRESH_MS
  elseif refreshAt and t >= refreshAt then
    refreshAt = t + E.REFRESH_MS
    E.refreshChannels()
    for _, st in ipairs(E.states) do
      if st.fresh then
        st.fresh = nil
        E.check(st, "start")
      else
        E.list(st.name)
      end
    end
    E.retainAll()
    bedrock.redraw()
  end
  if startAt and t >= startAt then
    startAt = nil
    E.retainAll()
    E.checkAll("start")
    E.showOpenResets()
  end

  if running ~= E.running then
    E.running = running
    if running then
      exitAt = nil
      gameStartAt = yield and t + E.YIELD_MS or t
    else
      gameStartAt = nil
      exitAt = t + (yield and E.YIELD_MS or E.AFTER_EXIT_MS)
    end
    bedrock.redraw()
  end
  if gameStartAt and t >= gameStartAt then
    gameStartAt = nil
    E.checkAll("game-start")
  end
  if exitAt and t >= exitAt then
    exitAt = nil
    E.checkAll("game-exit")
  end

  local settle = (E.running and E.QUIET_MS) or (yield and E.YIELD_MS) or E.SETTLE_MS
  for _, st in ipairs(E.states) do
    local stamp = G.stamp(st.name)
    if stamp ~= st.stamp then
      st.stamp = stamp
      st.changedAt = t
      st.pending = true
    elseif st.pending and not exitAt and t - st.changedAt >= settle then
      -- (once the game closed, its exit check takes what is pending)
      E.check(st, E.running and "while-playing" or "change")
    end
  end
end

-- By hand: the result of the check
function E.backupNow(name)
  local st = E.byName[name]
  if not st then return nil end
  return E.check(st, "manual")
end

-- ---- restoring (RestoreEngine) ---------------------------------------------------
-- part: all, keybinds, settings or characters. { ok, nothingToDo, written,
-- before, after, problem = running | unreadable | empty | backup | write, why }

function E.restore(name, id, part)
  if G.running() then return { problem = "running" } end
  local files, why = B.files(name, id)
  if not files then return { problem = "unreadable", why = why } end
  local pick, n = {}, 0
  for rel, f in pairs(files) do
    local p = diff.partOf(rel)
    if p and (part == "all" or p == part) then
      pick[rel] = f.data
      n = n + 1
    end
  end
  if n == 0 then return { problem = "empty" } end

  local nowSet = diff.set(G.files(name) or {})
  local differs = false
  for rel, data in pairs(pick) do
    if diff.get(nowSet, rel) ~= data then
      differs = true
      break
    end
  end
  if not differs then return { ok = true, nothingToDo = true } end

  -- the files as they are first, broken or not, so the restore can be undone
  local before = E.run(name, "before-restore", { allowDamaged = true })
  if before.status == "failed" then return { problem = "backup", why = before.message } end
  local written, why2 = G.restore(name, pick)
  if not written then
    B.log("Restore of " .. name .. " from " .. id .. " failed: " .. tostring(why2))
    return { problem = why2 == "Star Citizen is running" and "running" or "write", why = why2, before = before.backup }
  end
  local after = E.run(name, "restored", { allowDamaged = true, restoredFrom = id, restoredParts = part })
  B.log("Restored " .. name .. " from " .. id .. " (" .. part .. ", " .. written .. " files)")
  local st = E.byName[name]
  if st then
    st.stamp = G.stamp(name)
    st.pending = false
  end
  E.notices[name] = nil
  E.status = { kind = "restored", channel = name, text = id }
  return { ok = true, written = written, before = before.backup, after = after.backup }
end

-- The parts a backup holds: { keybinds = n, settings = n, characters = n }
function E.partsOf(name, id)
  local files = B.files(name, id)
  local parts = { keybinds = 0, settings = 0, characters = 0 }
  for rel in pairs(files or {}) do
    local p = diff.partOf(rel)
    if p then parts[p] = parts[p] + 1 end
  end
  return parts
end

-- One set with the files of another laid over it: what a restore leaves,
-- which writes the backup's files and removes none
local function overlaid(a, b)
  local set = { map = {}, list = {} }
  for k, e in pairs(a.map) do set.map[k] = e end
  for k, e in pairs(b.map) do set.map[k] = e end
  for _, e in pairs(set.map) do set.list[#set.list + 1] = e end
  table.sort(set.list, function(x, y) return diff.before(x.key, y.key) end)
  return set
end

-- What a restore of `part` from backup `b` would change: diff.compare of
-- the files now against the files after it ({result, differs - whether a
-- file would be written at all}); nil where something cannot be read
function E.preview(name, b, part)
  local nowFiles = G.files(name)
  local files = B.files(name, b.id)
  if not nowFiles or not files then return nil end
  local pick = {}
  for rel, f in pairs(files) do
    local p = diff.partOf(rel)
    if p and (part == "all" or p == part) then pick[rel] = f end
  end
  local nowSet = diff.set(nowFiles)
  local differs = false
  for rel, f in pairs(pick) do
    if diff.get(nowSet, rel) ~= f.data then
      differs = true
      break
    end
  end
  return { result = diff.compare(nowSet, overlaid(nowSet, diff.set(pick))), differs = differs }
end

-- What "Restore last backup" puts back: the newest backup whose files are
-- not the game's now - all parts, with the characters it stands for, the
-- values the game sets itself aside. After a change in the game that is the
-- state before it, after a restore the state before the restore, with a file
-- missing the newest. nil where every backup matches; nil, why where the
-- game's files cannot be read
function E.lastTarget(name)
  local nowFiles, why = G.files(name)
  if not nowFiles then return nil, why or "" end
  local nowXml, nowChars = diff.set(nowFiles, XML), diff.set(nowFiles, CHARS)
  local list = E.list(name, true)
  for i, b in ipairs(list) do
    local files = B.files(name, b.id)
    if files then
      local xml = diff.set(files, XML)
      local chars = baselineChars(name, list, i)
      if not (diff.same(chars, nowChars) and (diff.same(xml, nowXml) or diff.onlyGameStateDiffers(xml, nowXml))) then
        return b
      end
    end
  end
  return nil
end

-- ---- comparing ---------------------------------------------------------------------

-- What changed from backup `from` to backup `to` (nil: the files now).
-- Characters count where `to` has them: against those `from` stands for.
-- `read` (optional): reads a backup's files in place of B.files
function E.compare(name, from, to, read)
  read = read or B.files
  local list = E.list(name)
  local toFiles = to and read(name, to.id) or (not to and G.files(name))
  local fromFiles = from and read(name, from.id) or (not from and {})
  if not toFiles or not fromFiles then return nil end
  local b = diff.set(toFiles)
  local a = diff.set(fromFiles, XML)
  local withChars = to == nil or to.counted or (to.characters or 0) > 0
  if withChars then
    local base = diff.set({}, CHARS)
    if from then
      local _, i = findBackup(list, from.id)
      base = baselineChars(name, list, i or #list + 1, read)
    end
    a = diff.merged(a, base, CHARS)
  else
    b = diff.set(toFiles, XML)
  end
  return diff.compare(a, b)
end

return E
