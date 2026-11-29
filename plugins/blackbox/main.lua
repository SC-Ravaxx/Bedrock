-- Blackbox: Star Citizen's keybinds, saved layouts, game settings and custom
-- characters, backed up when they change and put back on request - SC
-- Blackbox's work, in its folder and form. A plugin for Bedrock, by Ravaxx.

title = "Blackbox"

if not (bedrock.game and bedrock.backups and bedrock.every) then
  function draw(ui)
    ui.text("NEEDS A NEWER BEDROCK", "warn")
  end
  return
end

local diff = bedrock.require("diff")
local E = bedrock.require("engine")
local K = bedrock.require("keep")
local H = bedrock.require("history")

local B = bedrock.backups

-- ---- words ------------------------------------------------------------------

local DOT = "  \u{B7}  "
local ARROW = " \u{2192} "
local plural = diff.plural

-- "5 BACKUPS", "1 CHANGE"
local function PLURAL(n, word)
  return n .. " " .. word .. (n == 1 and "" or "S")
end

-- Work on changes per draw: Bedrock stops a call that takes 250 ms
local SLICE_MS = 40

-- "Today 15:47", "Yesterday 15:47", else Bedrock's "19 Oct 15:38"
local function when(ms)
  local d = bedrock.date(ms)
  local now = bedrock.now()
  local day = function(t) return (bedrock.date(t):gsub(" %d+:%d+$", "")) end
  if now - ms < 2 * 86400000 and now >= ms - 60000 then
    if day(ms) == day(now) then return "Today " .. d:match("%d+:%d+$") end
    if day(ms) == day(now - 86400000) then return "Yesterday " .. d:match("%d+:%d+$") end
  end
  return d
end

-- ...inside a line: "today 15:47"
local function lowerWhen(ms)
  local w = when(ms)
  return (w:gsub("^Today", "today"):gsub("^Yesterday", "yesterday"))
end

-- Why a backup was made, where it tells something: by hand, or around a
-- restore (SC Blackbox's words)
local REASONS = {
  manual = "Saved by hand",
  ["before-restore"] = "Before a restore",
}

local RESTORED = { keybinds = "Keybinds restored", settings = "Settings restored", characters = "Characters restored" }

-- The id's time: yyyy-MM-dd_HH-mm-ss
local function idTime(id)
  local y, mo, d, h, mi = (id or ""):match("^(%d%d%d%d)%-(%d%d)%-(%d%d)_(%d%d)%-(%d%d)")
  if not y then return nil end
  return tonumber(d) .. " " .. K.MONTHS_SHORT[tonumber(mo)] .. " " .. h .. ":" .. mi
end

local function why(b)
  if b.reason == "restored" then
    local from = idTime(b.restoredfrom)
    return (RESTORED[b.restoredparts] or "Restored") .. (from and (" from " .. from) or "")
  end
  return REASONS[b.reason] or ""
end

-- A backup's change as the list says it: "Fog  5 → 4  +7 more", why it
-- was made, and its device - in the line where Bedrock draws no note
local function changeWords(b, withDevice)
  local shown = diff.shown(b.summary, b.detail)
  local parts = { shown.change ~= "" and shown.change or "Backup" }
  if shown.more then parts[1] = parts[1] .. "  " .. shown.more end
  local reason = why(b)
  if reason ~= "" then parts[#parts + 1] = reason end
  if shown.device and withDevice then parts[#parts + 1] = shown.device end
  return table.concat(parts, DOT), shown
end

-- ...and only what it changed, without its values: "Z rotation, deadzone"
local function whatOf(b)
  local change = diff.shown(b.summary, b.detail).change
  if change == "" then return "Backup" end
  if change:find(ARROW, 1, true) then return (change:gsub("  .*$", "")) end
  return change
end

-- "4.10.3 - Since 12 Nov 18:35": where a version of the game began
local function patchLine(v)
  return v.version .. " - Since " .. when(v.since)
end

local PARTS = { "all", "keybinds", "settings", "characters" }
local PART_WORDS = { all = "All", keybinds = "Keybinds", settings = "Settings", characters = "Characters" }

local function fileNames(rels)
  local names = {}
  for _, rel in ipairs(rels or {}) do names[#names + 1] = rel:match("[^\\]+$") end
  return (#names > 1 and "FILES DAMAGED" or "FILE DAMAGED") .. " - " .. table.concat(names, ", ")
end

-- A channel's notice in a line, and the word on its chip
local function noticeLine(n)
  if n.kind == "reset" then
    return "KEYBINDS RESET - From " .. n.before.binds .. " custom binds to " .. n.after.binds
  elseif n.kind == "nofiles" then
    return "NO KEYBIND FILE"
  end
  return fileNames(n.files)
end
local NOTICE_WORDS = { reset = "RESET", nofiles = "NO FILE", damaged = "DAMAGED" }

-- ---- what the window keeps ------------------------------------------------------
-- showing and restoring are "<channel>/<backup id>", "<channel>/notice" or
-- "<channel>/last"
local V = {
  showing = nil,      -- whose changes are shown
  lines = nil,        -- ...the lines
  restoring = nil,    -- what is being restored: the part picked, then confirmed
  parts = nil,        -- ...what that backup holds
  preview = nil,      -- ...what the restore would change
  quick = nil,        -- "Restore last backup": {channel, id, n}
  compareFrom = nil,  -- the first of two backups picked to compare: {channel, id}
  pair = nil,         -- ...both: {channel, from, to}
  pickRound = 0,      -- Pick two's rows drawn under a new id after each pick
  views = 0,          -- tabs and periods drawn under a new id, to pick Changes for the player
  opened = {},        -- the lines of Changes open as their history: id -> true
  message = nil,      -- { channel, id = card or "page", text, tone, at }
  defaultChannel = nil,
}

local function say(name, id, text, tone)
  V.message = { channel = name, id = id, text = text, tone = tone, at = bedrock.now() }
end

local function pickDefaultChannel()
  if V.defaultChannel then return V.defaultChannel end
  local best, newest = 1, -1
  for i, st in ipairs(E.states) do
    local t = bedrock.game.played(st.name) or 0
    if t > newest then best, newest = i, t end
  end
  V.defaultChannel = best
  return best
end

-- ---- the timer -------------------------------------------------------------------
-- Every 2 s the engine looks at the files. A notice and a failure go to the
-- foot of Bedrock's window; a backup made shows on the page alone.
local lastError
bedrock.every(2, function()
  local had = {}
  for name, n in pairs(E.notices) do had[name] = n end
  local status = E.status
  local ok, err = pcall(E.tick)
  if not ok and tostring(err) ~= lastError then
    lastError = tostring(err)
    B.log("Check failed: " .. lastError)
    E.status = { kind = "error", text = lastError }
    bedrock.redraw()
  elseif ok then
    lastError = nil
  end
  local s = E.status
  if s ~= status and s then
    if s.kind == "failed" then
      bedrock.note("BLACKBOX" .. DOT .. s.channel .. " BACKUP FAILED - " .. s.text)
    elseif s.kind == "error" then
      bedrock.note("BLACKBOX" .. DOT .. "CHECK FAILED - " .. s.text)
    end
  end
  for _, st in ipairs(E.states) do
    local n = E.notices[st.name]
    if n and n ~= had[st.name] then bedrock.note("BLACKBOX" .. DOT .. st.name .. " " .. noticeLine(n)) end
  end
  -- a message stands two minutes
  if V.message and bedrock.now() - V.message.at > 120000 then
    V.message = nil
    bedrock.redraw()
  end
end)

-- ---- pieces ------------------------------------------------------------------------

local function showLines(ui, lines)
  local most = 300
  for i, l in ipairs(lines) do
    if i > most then
      ui.text("+" .. (#lines - most) .. " more", "dim")
      break
    end
    local kind, text = l[1], l[2]
    if kind == "section" then
      ui.text(diff.upper(text), "dim")
    elseif kind == "group" then
      ui.text(text)
    elseif kind == "added" then
      ui.text("+ " .. text, "good")
    elseif kind == "removed" then
      ui.text("\u{2212} " .. text, "bad")
    elseif kind == "changed" then
      ui.text("~ " .. text, "warn")
    else
      ui.text(text, "dim")
    end
  end
end

-- What changed from `from` to `to` (nil: the files now), as lines
local function changeLines(name, from, to)
  if not from then return { { "note", "OLDEST BACKUP - Nothing before it", 0 } } end
  local r = E.compare(name, from, to)
  if not r then return { { "note", "CAN'T BE READ", 0 } } end
  if #r.lines == 0 then return { { "note", "No differences", 0 } } end
  return r.lines
end

local function restoreResult(r, b, part)
  if r.ok and r.nothingToDo then
    return "NOTHING TO RESTORE - Your files match this backup", "dim"
  elseif r.ok then
    return "RESTORED - " .. (part == "all" and "From " or (PART_WORDS[part] .. " from ")) .. lowerWhen(b.created) ..
      DOT .. r.written .. (r.written == 1 and " file" or " files"), "good"
  elseif r.problem == "running" then
    return "STAR CITIZEN IS RUNNING - Close it first", "warn"
  elseif r.problem == "empty" then
    return "NOT IN THIS BACKUP - Pick another part", "warn"
  elseif r.problem == "backup" then
    return "NOT RESTORED - Your files could not be backed up first" .. DOT .. tostring(r.why), "bad"
  end
  return "RESTORE FAILED - " .. tostring(r.why), "bad"
end

-- The part first picked as SC Blackbox has it: the keybinds, and with them
-- the settings where the game has none
local function firstPart(name, parts)
  local settingsThere = false
  for rel in pairs(bedrock.game.files(name) or {}) do
    if diff.lower(rel) == "client\\0\\profiles\\default\\attributes.xml" then settingsThere = true end
  end
  if parts.keybinds > 0 and parts.settings > 0 and not settingsThere then return "all" end
  if parts.keybinds > 0 then return "keybinds" end
  if parts.settings > 0 then return "settings" end
  return "characters"
end

-- What the restore would change, line by line: yours now, then after it.
-- Worked out once for a backup, a part and the files as they are.
local function previewBlock(ui, name, b, part)
  local st = E.state(name)
  local key = name .. "/" .. b.id .. "/" .. part .. "/" .. tostring(st and st.stamp)
  if not (V.preview and V.preview.key == key) then
    local pv = E.preview(name, b, part)
    if pv then
      local items, order = H.items(pv.result)
      V.preview = { key = key, sections = H.sections(items, order), count = #order,
        summary = diff.summary(pv.result), differs = pv.differs }
    else
      V.preview = { key = key, failed = true }
    end
  end
  local p = V.preview
  if p.failed then
    ui.text("CAN'T BE READ", "dim")
    return
  end
  if p.count == 0 then
    ui.text(p.differs and ("Minor file changes" .. DOT .. "Yours now" .. ARROW .. "after the restore") or
      "NOTHING TO RESTORE - Your files match this backup", "dim")
    return
  end
  ui.text(diff.lower(p.summary) .. " change" .. DOT .. "Yours now" .. ARROW .. "after the restore", "dim")
  local several, shown = #p.sections > 1, 0
  for _, s in ipairs(p.sections) do
    if several then ui.text(diff.upper(s.section) .. DOT .. #s.items, "dim") end
    for _, it in ipairs(s.items) do
      shown = shown + 1
      if shown > 300 then
        ui.text("+" .. (p.count - 300) .. " more", "dim")
        return
      end
      ui.row(it.label, it.value, it.faint and "dim" or nil)
    end
  end
end

-- Restoring in two steps: the part, with what it would change, then the
-- button. `at`: where a problem is told - the card's id, "notice" or "page";
-- opt.chips: the part chips' id, opt.part: the part picked first,
-- opt.quick: "Restore last backup"'s, under the page's buttons
local function restorePanel(ui, name, b, at, opt)
  opt = opt or {}
  if not V.parts then
    V.parts = E.partsOf(name, b.id)
    V.firstPart = opt.part or firstPart(name, V.parts)
  end
  local labels, ids, first = {}, {}, 1
  for _, p in ipairs(PARTS) do
    local n = p == "all" and (V.parts.keybinds + V.parts.settings + V.parts.characters) or V.parts[p]
    if n > 0 then
      labels[#labels + 1] = PART_WORDS[p]
      ids[#ids + 1] = p
      if p == V.firstPart then first = #ids end
    end
  end
  if #ids == 0 then
    ui.text("EMPTY - No files in this backup", "dim")
    return
  end
  if not opt.quick then ui.gap() end
  ui.text("RESTORE TO " .. name .. " - Your current files are backed up first", "warn")
  local pick = ui.chips(opt.chips or ("part-" .. b.id), labels, first)
  local part = ids[pick] or "all"
  previewBlock(ui, name, b, part)
  -- (the game writes these files itself: said at once, not after the click)
  if E.running then ui.text("STAR CITIZEN IS RUNNING - Close it first", "warn") end
  local clicked = ui.buttons({
    { "do:" .. b.id, "Restore " .. PART_WORDS[part]:lower(), "danger" },
    { "cancel:" .. b.id, "Cancel", "plain" },
  })
  if clicked == "do:" .. b.id then
    local r = E.restore(name, b.id, part)
    local text, tone = restoreResult(r, b, part)
    V.restoring, V.parts, V.preview, V.quick = nil, nil, nil, nil
    local done = r.ok and not r.nothingToDo
    say(name, done and "page" or at, text, tone)
    if done then
      V.showing, V.lines = nil, nil
      bedrock.note("BLACKBOX" .. DOT .. name .. " " .. text)
    end
    bedrock.redraw()
  elseif clicked == "cancel:" .. b.id then
    V.restoring, V.parts, V.preview, V.quick = nil, nil, nil, nil
    bedrock.redraw()
  end
end

-- ---- the backups ---------------------------------------------------------------------

local function backupCard(ui, name, list, i, reasons, today, keep)
  local b = list[i]
  local r = reasons[b.id]
  local chip, tone
  if b.flag == "reset" then
    chip, tone = "RESET", "bad"
  else
    chip, tone = K.chip(r)
    if not chip and b.reason == "restored" then chip, tone = "RESTORED", "good" end
  end
  -- the change in the menus' words, and why where it tells something; the
  -- device on a line of its own where Bedrock draws one (ui.features.note,
  -- 3.0.2 on), else after them, where the line breaks when it is too long
  local noted = ui.features and ui.features.note
  local words, shown = changeWords(b, not noted)
  local key = "b:" .. b.id
  local mine = name .. "/" .. b.id
  -- (faint: no setting of the menus - drawn fainter where Bedrock knows how)
  if not ui.card(key, when(b.created), { subtitle = words, note = noted and shown.device or nil,
    chip = chip, tone = tone, faint = shown.faint }) then return end
  ui.row("Custom binds", b.binds >= 0 and tostring(b.binds) or "\u{2013}")
  if b.counted or b.characters > 0 then ui.row("Characters", tostring(b.characters)) end
  local kept = K.words(r, today, keep)
  if kept then ui.row("Kept", kept) end
  local m = V.message
  if m and m.channel == name and m.id == key then ui.text(m.text, m.tone) end
  local cf = V.compareFrom
  if cf and cf.channel == name and cf.id == b.id then
    ui.text("COMPARE - From this backup" .. DOT .. "Click Compare on a second backup", "warn")
  end
  local showing = V.showing == mine
  local byHand = E.byHand(name, b)
  local clicked = ui.buttons({
    { "show:" .. b.id, showing and "Hide changes" or "Show changes", "plain" },
    { "restore:" .. b.id, "Restore", "plain" },
    { "keep:" .. b.id, byHand and "Don't keep" or "Keep forever", "plain" },
    { "cmp:" .. b.id, "Compare", "plain" },
  })
  if clicked == "show:" .. b.id then
    if showing then
      V.showing, V.lines = nil, nil
    else
      V.showing, V.lines = mine, changeLines(name, list[i + 1], b)
    end
    bedrock.redraw()
  elseif clicked == "restore:" .. b.id then
    V.restoring = V.restoring ~= mine and mine or nil
    V.parts, V.preview, V.quick = nil, nil, nil
    bedrock.redraw()
  elseif clicked == "keep:" .. b.id then
    local ok, err = E.keepByHand(name, b, not byHand)
    if not ok then say(name, key, "NOT CHANGED - " .. tostring(err), "bad") end
    bedrock.redraw()
  elseif clicked == "cmp:" .. b.id then
    -- two picked: their changes in Changes, under Pick two
    local from = V.compareFrom
    if from and from.channel == name and from.id ~= b.id then
      V.pair = { channel = name, from = from.id, to = b.id }
      V.compareFrom = nil
      V.views = V.views + 1
    elseif from and from.channel == name then
      V.compareFrom = nil
    else
      V.compareFrom = { channel = name, id = b.id }
    end
    bedrock.redraw()
  end
  if V.restoring == mine then restorePanel(ui, name, b, key) end
  if V.showing == mine and V.lines then
    ui.gap()
    showLines(ui, V.lines)
  end
  ui.close()
end

local function noticeBlock(ui, name)
  local n = E.notices[name]
  if not n then return end
  local target = n.restoreTarget
  local mine = name .. "/notice"
  ui.text(noticeLine(n), n.kind == "reset" and "bad" or "warn")
  local showing = V.showing == mine
  local clicked = ui.buttons({
    { "n:restore", "Restore " .. lowerWhen(target.created), "primary" },
    { "n:show", showing and "Hide changes" or "Show changes", "plain" },
    { "n:ignore", "Ignore", "plain" },
  })
  if clicked == "n:restore" then
    V.restoring = V.restoring ~= mine and mine or nil
    V.parts, V.preview, V.quick = nil, nil, nil
    bedrock.redraw()
  elseif clicked == "n:show" then
    if showing then
      V.showing, V.lines = nil, nil
    else
      V.showing, V.lines = mine, changeLines(name, n.diffFrom, n.diffTo)
    end
    bedrock.redraw()
  elseif clicked == "n:ignore" then
    E.ignore(name)
    if V.showing == mine then V.showing, V.lines = nil, nil end
    if V.restoring == mine then V.restoring, V.parts, V.preview = nil, nil, nil end
    bedrock.redraw()
    return
  end
  local m = V.message
  if m and m.channel == name and m.id == "notice" then ui.text(m.text, m.tone) end
  if V.restoring == mine then restorePanel(ui, name, target, "notice") end
  if V.showing == mine and V.lines then showLines(ui, V.lines) end
end

-- The list by week, newest first: a heading per week with its backups and
-- its net changes, a line where a version of the game began; at its end
-- what the rule takes next, and the rule
local function backupList(ui, name, list)
  local reasons = E.reasonsFor(name, list)
  local today, where = E.today(), E.where()
  local versions = E.versions(name)
  local weeks = H.weeks(name, list)
  local byMonday = {}
  for _, w in ipairs(weeks) do byMonday[w.monday] = w end
  local vs = versions or {}
  local before, week = math.huge, nil
  for i, b in ipairs(list) do
    local monday = K.monday(b.day)
    -- the versions that began between this backup and the one above it
    local began = {}
    for k = #vs, 1, -1 do
      if vs[k].since > b.created and vs[k].since <= before then began[#began + 1] = vs[k] end
    end
    if monday ~= week then
      -- (a version that began in a newer week stands above this one's heading)
      local rest = {}
      for _, v in ipairs(began) do
        if K.monday(E.dayOfMs(v.since)) > monday then
          ui.text(patchLine(v), "warn")
        else
          rest[#rest + 1] = v
        end
      end
      began = rest
      local w = byMonday[monday]
      local words = K.weekWords(monday) .. DOT .. PLURAL(w and w.count or 0, "BACKUP")
      if w and w.oldest then
        words = words .. DOT .. "OLDEST"
      elseif w and w.changes then
        words = words .. DOT .. PLURAL(w.changes, "CHANGE")
      end
      ui.heading(words)
      week = monday
    end
    for _, v in ipairs(began) do ui.text(patchLine(v), "warn") end
    backupCard(ui, name, list, i, reasons, today, where.keep)
    before = b.created
  end
  local going = E.nextToGo(name, list)
  if #going > 0 then
    ui.heading("NEXT TO GO")
    for _, g in ipairs(going) do
      local right = g.after and ("After " .. plural(g.after, "backup")) or
        (g.newKeybinds and "With new keybinds" or ("On " .. K.dayWords(g.on, today)))
      ui.row(when(g.backup.created) .. DOT .. whatOf(g.backup), right)
    end
  end
  ui.gap()
  local one, two = K.ruleLines(where.keep, where.keepdistinct, versions ~= nil)
  ui.text(one, "dim")
  ui.text(two, "dim")
end

local function backupsTab(ui, name, list, notice)
  local s = E.status
  if s and s.kind == "failed" and s.channel == name then
    ui.text("BACKUP FAILED - " .. s.text, "bad")
  elseif s and s.kind == "error" then
    ui.text("CHECK FAILED - " .. s.text, "bad")
  end
  local m = V.message
  if m and m.channel == name and m.id == "page" then ui.text(m.text, m.tone) end
  -- the notice's restore is the page's first button while it shows
  local clicked = ui.buttons({
    { "backup", "Back up now", notice and "plain" or "primary" },
    { "last", "Restore last backup", "plain" },
  })
  if clicked == "backup" then
    local r = E.backupNow(name)
    if r.status == "created" then
      say(name, "page", "BACKED UP - " .. (r.backup.summary or ""), "good")
    elseif r.status == "unchanged" then
      say(name, "page", "NOTHING CHANGED - Last backup " .. lowerWhen(r.backup.created), "dim")
    elseif r.status == "nofiles" then
      say(name, "page", "NO KEYBIND FILE - Nothing to back up", "warn")
    elseif r.status == "damaged" then
      say(name, "page", fileNames(r.files) .. DOT .. "Not backed up", "warn")
    else
      say(name, "page", "BACKUP FAILED - " .. tostring(r.message), "bad")
    end
    list = E.list(name)
    bedrock.redraw()
  elseif clicked == "last" then
    -- (found on the click: it reads the files)
    local target, cannot = E.lastTarget(name)
    V.parts, V.preview = nil, nil
    if target then
      V.quick = { channel = name, id = target.id, n = (V.quick and V.quick.n or 0) + 1 }
      V.restoring = name .. "/last"
    else
      V.quick = nil
      if V.restoring == name .. "/last" then V.restoring = nil end
      if cannot then
        say(name, "page", "CAN'T BE READ - " .. cannot, "bad")
      else
        say(name, "page", "NOTHING TO RESTORE - Your files match the last backup", "dim")
      end
    end
    list = E.list(name)
    bedrock.redraw()
  end
  -- "Restore last backup": its panel under the buttons, the part All
  if V.quick and V.quick.channel == name and V.restoring == name .. "/last" then
    local b = E.findBackup(list, V.quick.id)
    if b then
      ui.text("LAST BACKUP - " .. when(b.created), "dim")
      restorePanel(ui, name, b, "page", { chips = "part-last-" .. V.quick.n, part = "all", quick = true })
      ui.gap()
    else
      V.quick, V.restoring = nil, nil
    end
  end
  local from = V.compareFrom
  if from and from.channel == name then
    local fb = E.findBackup(list, from.id)
    if fb then
      ui.text("COMPARE - From " .. when(fb.created) .. DOT .. "Click Compare on a second backup", "warn")
      if ui.buttons({ { "cmp:cancel", "Cancel", "plain" } }) == "cmp:cancel" then
        V.compareFrom = nil
        bedrock.redraw()
      end
    else
      V.compareFrom = nil
    end
  end
  if #list == 0 then
    ui.text("NO BACKUPS YET", "dim")
    return
  end
  backupList(ui, name, list)
end

-- ---- changes over time -------------------------------------------------------------------

-- One setting's values over all the backups, newest first, a line where a
-- version of the game began
local function historyLines(ui, name, list, key)
  local rows, job = H.history(name, list, key)
  if not rows then
    ui.text("COUNTING - " .. job.done .. " of " .. job.all .. " backups", "dim")
    return
  end
  if rows.failed then
    ui.text("CAN'T BE READ", "dim")
    return
  end
  local vs = E.versions(name) or {}
  local before = math.huge
  for _, r in ipairs(rows) do
    for k = #vs, 1, -1 do
      if vs[k].since > r.backup.created and vs[k].since <= before then ui.text(patchLine(vs[k]), "warn") end
    end
    ui.row(when(r.backup.created), r.value)
    before = r.backup.created
  end
  ui.text("OLDEST BACKUP - Nothing before it", "dim")
end

-- A line of Changes; a click opens it as a card with the history of what
-- it names (Bedrock 3.1 on: rows with an id)
local function changeLine(ui, name, list, key, label, value, subtitle, tone)
  local id = "h:" .. key
  if V.opened[id] then
    if ui.card(id, label, { subtitle = subtitle }) then
      historyLines(ui, name, list, key)
      ui.close()
      return
    end
    V.opened[id] = nil
    bedrock.redraw()
    return
  end
  if ui.row(label, value, tone, id) then
    V.opened[id] = true
    bedrock.redraw()
  end
end

-- Pick two in Changes itself (Bedrock 3.1 on: rows with an id): the
-- backups as rows, the first clicked the start, the second the end. A row
-- clicked opens, so the rows are drawn under a new id after each pick.
local function pickTwoRows(ui, name, list)
  local from = V.compareFrom
  local fb = from and from.channel == name and E.findBackup(list, from.id) or nil
  if fb then
    ui.text("PICK TWO - From " .. when(fb.created) .. DOT .. "Click the second backup", "warn")
    if ui.buttons({ { "pk:cancel", "Cancel", "plain" } }) == "pk:cancel" then
      V.compareFrom = nil
      V.pickRound = V.pickRound + 1
      bedrock.redraw()
      return
    end
  else
    ui.text("PICK TWO - Click the first backup", "dim")
  end
  local round = "pk" .. V.pickRound .. ":"
  for _, b in ipairs(list) do
    local first = fb and fb.id == b.id
    if ui.row(when(b.created), first and "FROM" or whatOf(b), first and "warn" or nil, round .. b.id) then
      V.pickRound = V.pickRound + 1
      if not fb then
        V.compareFrom = { channel = name, id = b.id }
      elseif first then
        V.compareFrom = nil
      else
        V.pair = { channel = name, from = fb.id, to = b.id }
        V.compareFrom = nil
      end
      bedrock.redraw()
      return
    end
  end
end

local function changesTab(ui, name, list)
  local versions = E.versions(name)
  local current = versions and versions[#versions]
  local labels = { "This week", "This month" }
  if current then labels[#labels + 1] = "Since " .. current.version end
  labels[#labels + 1] = "Pick two"
  local pickTwo = #labels
  local picked = V.views > 0 and pickTwo or (current and 3 or 2)
  local pick = ui.chips("period" .. (V.views > 0 and ("-" .. V.views) or ""), labels, picked)
  if #list == 0 then
    ui.text("NO BACKUPS YET", "dim")
    return
  end
  local bs, at = H.oldestFirst(list)
  local today = E.today()
  local first, last = nil, #bs
  if pick == pickTwo then
    local p = V.pair
    local rows = ui.features and ui.features.rows
    if not (p and p.channel == name and at[p.from] and at[p.to]) then
      if rows then
        pickTwoRows(ui, name, list)
      else
        ui.text("NO BACKUPS PICKED - Click Compare on two backups in Backups", "dim")
      end
      return
    end
    if rows and ui.buttons({ { "pk:again", "Pick two others", "plain" } }) == "pk:again" then
      V.pair = nil
      V.pickRound = V.pickRound + 1
      bedrock.redraw()
      return
    end
    local a, z = at[p.from], at[p.to]
    if a > z then a, z = z, a end
    first, last = a + 1, z
  else
    for i, b in ipairs(bs) do
      local inside
      if pick == 1 then
        inside = K.monday(b.day) == K.monday(today)
      elseif pick == 2 then
        inside = K.monthOf(b.day) == K.monthOf(today)
      else
        inside = b.created >= current.since
      end
      if inside then
        first = i
        break
      end
    end
    if not first then
      ui.text("NO BACKUPS - None " .. (pick == 1 and "this week" or pick == 2 and "this month" or
        ("since " .. current.version)), "dim")
      return
    end
  end
  local start = bs[math.max(1, first - 1)]
  local count = first > 1 and (last - first + 1) or (last - 1)
  local span, job = H.want("span|" .. H.listKey(name, list) .. "|" .. first .. "|" .. last, function(j)
    return H.span(name, bs, first, last, j)
  end, count)
  local line = when(start.created) .. ARROW .. when(bs[last].created) .. DOT .. plural(count, "backup")
  if not span then
    ui.text(line, "dim")
    ui.text("COUNTING - " .. job.done .. " of " .. job.all .. " backups", "dim")
    return
  end
  if span.oldest then
    ui.text("OLDEST BACKUP - Nothing before it", "dim")
    return
  end
  if span.failed then
    ui.text("CAN'T BE READ", "dim")
    return
  end
  ui.text(line .. DOT .. plural(#span.order, "change"))
  for _, s in ipairs(H.sections(span.items, span.order)) do
    ui.heading(diff.upper(s.section) .. DOT .. #s.items)
    for _, it in ipairs(s.items) do
      local times = span.times[it.key] or 0
      changeLine(ui, name, list, it.key, it.label, it.value,
        (it.value ~= "" and (it.value .. DOT) or "") .. plural(times, "change"), it.faint and "dim" or nil)
    end
  end
  if #span.back > 0 then
    ui.heading("CHANGED AND BACK" .. DOT .. #span.back)
    for _, key in ipairs(span.back) do
      local it = H.shown(span.touched[key])
      local times = plural(span.times[key] or 0, "change")
      changeLine(ui, name, list, key, it.label, times, times, "dim")
    end
  end
end

-- ---- the window ---------------------------------------------------------------------------

function draw(ui)
  H.work(SLICE_MS)
  if #E.states == 0 then E.refreshChannels() end
  if #E.states == 0 then
    subtitle = ""
    ui.text("STAR CITIZEN NOT FOUND - Start the game once", "dim")
    return
  end
  local tab = ui.tabs("view" .. (V.views > 0 and ("-" .. V.views) or ""), { "Backups", "Changes" },
    V.views > 0 and 2 or 1)
  local labels = {}
  for i, st in ipairs(E.states) do
    local n = E.notices[st.name]
    labels[i] = st.name .. (n and (DOT .. NOTICE_WORDS[n.kind]) or "")
  end
  local pick = 1
  if #labels > 1 then pick = ui.chips("channel", labels, pickDefaultChannel()) end
  local st = E.states[pick] or E.states[1]
  local name = st.name
  local list = E.list(name)
  subtitle = name .. DOT .. #list .. (#list == 1 and " backup" or " backups") ..
    (list[1] and (DOT .. "Last " .. lowerWhen(list[1].created)) or "")

  noticeBlock(ui, name)
  local notice = E.notices[name]
  if notice then ui.gap() end
  if tab == 2 then
    changesTab(ui, name, list)
  else
    backupsTab(ui, name, list, notice)
  end
  -- (work waiting: drawn again, a slice each time)
  if H.busy() then bedrock.redraw() end
end
