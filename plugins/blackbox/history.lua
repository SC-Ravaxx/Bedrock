-- Changes over time: what changed between two backups of a channel - net
-- over a period, step by step on the way, and one setting's values over all
-- its backups. From the files (engine's compare of two backups), worked out
-- a slice at a time while the window draws, and kept.

local diff = bedrock.require("diff")
local E = bedrock.require("engine")
local K = bedrock.require("keep")

local B = bedrock.backups

local H = {}

local find, sub, concat = string.find, string.sub, table.concat
local ARROW = " \u{2192} "
local DOT = "  \u{B7}  "
local SEP = " \u{B7} "      -- diff.lua's, inside a change's name

-- The headings, in the order of the game's menus
H.SECTIONS = { "Keybinds", "Devices", "Control settings", "Game settings", "Saved layouts", "Characters" }

local function lastAt(s, p)
  local at, from = nil, 1
  while true do
    local i = find(s, p, from, true)
    if not i then return at end
    at, from = i, i + #p
  end
end

-- "<what>: <old> → <new>" -> what, old, new; a change without values -> text
local function splitChange(text)
  local arrow = lastAt(text, ARROW)
  if arrow then
    local left = sub(text, 1, arrow - 1)
    local colon = lastAt(left, ": ")
    if colon then return sub(left, 1, colon - 1), sub(left, colon + 2), sub(text, arrow + #ARROW) end
  end
  return text, nil, nil
end

-- ---- one compare, change by change ----------------------------------------------
-- The changes of diff.compare's result: key -> {section, what, old, new,
-- kind, text}, and their order. The key holds the place (section, group,
-- layout) and the name, so that one setting is one item in every compare.
function H.items(r)
  local out, order, at = {}, {}, {}
  local lines = r.lines
  for n, l in ipairs(lines) do
    local kind, text, indent = l[1], l[2], l[3]
    for k in pairs(at) do
      if k >= indent then at[k] = nil end
    end
    local depths = {}
    for k in pairs(at) do depths[#depths + 1] = k end
    table.sort(depths)
    local path = {}
    for i, k in ipairs(depths) do path[i] = at[k] end
    if kind == "section" or kind == "group" then
      at[indent] = text
    elseif kind == "added" or kind == "removed" or kind == "changed" then
      local what, old, new = splitChange(text)
      at[indent] = what
      -- (a layout's own line has its changes under it: those count)
      local nextLine = lines[n + 1]
      if not (nextLine and nextLine[3] > indent) then
        local section = path[1] or ""
        path[#path + 1] = what
        local key = concat(path, " | ")
        if not out[key] then order[#order + 1] = key end
        out[key] = { section = section, what = what, old = old, new = new, kind = kind, text = text }
      end
    end
  end
  return out, order
end

-- An item as a line shows it: the section without its profile folder, the
-- label (with a keybind's or control setting's device after "  ·  "), the
-- value "<old> → <new>" in the menus' words - "added", "removed" where it has
-- none -, faint where it is no setting of the menus
function H.shown(it)
  local section = it.section:gsub(" %(profile folder .*%)$", "")
  local label, device, value, faint = it.what, nil, nil, false
  if section == "Keybinds" then
    local at = lastAt(it.what, SEP)
    if at then label, device = sub(it.what, 1, at - 1), sub(it.what, at + #SEP) end
  elseif section == "Control settings" then
    local at = find(it.what, SEP, 1, true)
    if at then
      device = sub(it.what, 1, at - 1)
      label = sub(it.what, at + #SEP)
      label = diff.upper(sub(label, 1, 1)) .. sub(label, 2)
    end
  elseif section == "Game settings" then
    local s = diff.shown("1 game setting", it.text)
    faint = s.faint and true or false
    local two = find(s.change, "  ", 1, true)
    if two then
      label, value = sub(s.change, 1, two - 1), sub(s.change, two + 2)
    else
      label = s.change
    end
  end
  if not value then
    value = it.old and (it.old .. ARROW .. it.new) or it.kind
    -- ("Microphone Device changed" says it already)
    if not it.old and sub(label, -#it.kind - 1) == " " .. it.kind then value = "" end
  end
  return { section = section, label = label .. (device and (DOT .. device) or ""), value = value, faint = faint }
end

-- The value after a change, as a line shows it
function H.after(it)
  local v = H.shown(it).value
  local arrow = lastAt(v, ARROW)
  if arrow then return sub(v, arrow + #ARROW) end
  return it.kind
end

-- ...and before it
function H.before(it)
  local v = H.shown(it).value
  local arrow = find(v, ARROW, 1, true)
  if arrow then return sub(v, 1, arrow - 1) end
  return it.kind == "added" and "none" or ""
end

-- The items of a compare by section, in the menus' order: {{section, items =
-- {shown...}}, ...}
function H.sections(items, order)
  local by = {}
  for _, key in ipairs(order) do
    local s = H.shown(items[key])
    s.key = key
    by[s.section] = by[s.section] or {}
    table.insert(by[s.section], s)
  end
  local out = {}
  for _, name in ipairs(H.SECTIONS) do
    if by[name] then out[#out + 1] = { section = name, items = by[name] } end
    by[name] = nil
  end
  for name, items in pairs(by) do out[#out + 1] = { section = name, items = items } end
  return out
end

-- ---- work a slice at a time ----------------------------------------------------------
-- A piece of work runs as a coroutine and stops at a pause once its slice of
-- time is used up; the window draws a slice of it each time (Bedrock stops a
-- plugin whose call takes longer than a quarter of a second)

local jobs, waiting = {}, {}
local sliceEnd = 0
local draws = 0

function H.pause()
  if coroutine.isyieldable() and bedrock.now() >= sliceEnd then coroutine.yield() end
end

-- The result of a piece of work, or nil while it is done, and its job
-- ({done, all} tell how far it is; `all` the backups it goes through)
function H.want(key, fn, all)
  local j = jobs[key]
  if not j then
    j = { done = 0, all = all or 0 }
    j.co = coroutine.create(function() return fn(j) end)
    jobs[key] = j
    waiting[#waiting + 1] = key
  end
  j.used = draws
  return j.result, j
end

-- Whether work the window shows is waiting: it draws again for it
function H.busy()
  for _, key in ipairs(waiting) do
    if jobs[key].used == draws then return true end
  end
  return false
end

-- Works for up to `ms` on what the last draw wanted (at least one step);
-- what it no longer shows waits, and goes after a while
function H.work(ms)
  draws = draws + 1
  sliceEnd = bedrock.now() + ms
  local k = 1
  while waiting[k] do
    local key = waiting[k]
    local j = jobs[key]
    if draws - j.used > 1 then
      if draws - j.used > 50 then
        jobs[key] = nil
        table.remove(waiting, k)
      else
        k = k + 1
      end
    else
      local ok, result = coroutine.resume(j.co)
      if not ok then
        -- (Bedrock's own limit is no failure of the work: it stops the plugin)
        if find(tostring(result), "took too long", 1, true) then error(result, 0) end
        j.result = { failed = tostring(result) }
        table.remove(waiting, k)
      elseif coroutine.status(j.co) == "dead" then
        j.result = result or {}
        table.remove(waiting, k)
      else
        return true
      end
      if bedrock.now() >= sliceEnd then return true end
    end
  end
  -- what nobody asked for in a while goes
  local n = 0
  for _ in pairs(jobs) do n = n + 1 end
  if n > 60 then
    for key, j in pairs(jobs) do
      if j.result and draws - j.used > 50 then jobs[key] = nil end
    end
  end
  return false
end

-- ---- two backups -----------------------------------------------------------------------
-- What changed from backup `a` to backup `b`, as items; kept per pair

local pairs_, pairCount = {}, 0

-- A backup's files, the last few kept: a run of compares reads each twice
-- (a step's end is the next one's start), and Bedrock reads them from disk
local read
do
  local kept, order = {}, {}
  read = function(name, id)
    local key = name .. "/" .. id
    local f = kept[key]
    if f == nil then
      f = B.files(name, id) or false
      kept[key] = f
      order[#order + 1] = key
      if #order > 6 then kept[table.remove(order, 1)] = nil end
    end
    return f or nil
  end
end

local function between(name, a, b)
  local key = name .. "|" .. a.id .. ">" .. b.id
  local p = pairs_[key]
  if p then return p end
  if pairCount > 600 then
    pairs_, pairCount = {}, 0
  end
  local r = E.compare(name, a, b, read)
  p = { items = {}, order = {} }
  if r then p.items, p.order = H.items(r) else p.failed = true end
  p.summary = r and diff.summary(r) or ""
  pairs_[key] = p
  pairCount = pairCount + 1
  H.pause()
  return p
end
H.between = between

-- A channel's backups oldest first, and an id's place among them
function H.oldestFirst(list)
  local bs, at = {}, {}
  for i = #list, 1, -1 do
    bs[#bs + 1] = list[i]
    at[list[i].id] = #bs
  end
  return bs, at
end

-- The net over backups first..last of `bs` (oldest first), from the one
-- before `first` - the oldest itself where `first` is the oldest - to
-- `last`, and what changed on the way and is back where it was:
-- {start, ending, count, items, order, times = {key -> steps that changed
-- it}, touched = {key -> item}, back = {keys}, oldest = true where there is
-- nothing to compare}
function H.span(name, bs, first, last, j)
  local count = last - first + 1
  local start = first - 1
  if start < 1 then start, first = 1, 2 end
  if first > last then return { oldest = true, count = count, start = bs[start], ending = bs[last] } end
  if j then j.all = last - first + 1 end
  local net = between(name, bs[start], bs[last])
  local times, touched, order = {}, {}, {}
  for i = first, last do
    local step = between(name, bs[i - 1], bs[i])
    for _, key in ipairs(step.order) do
      if not touched[key] then
        touched[key] = step.items[key]
        order[#order + 1] = key
      end
      times[key] = (times[key] or 0) + 1
    end
    if j then j.done = j.done + 1 end
  end
  local back = {}
  for _, key in ipairs(order) do
    if not net.items[key] then back[#back + 1] = key end
  end
  return { start = bs[start], ending = bs[last], count = count, items = net.items, order = net.order, times = times,
    touched = touched, back = back, failed = net.failed }
end

-- The work's key for a list of backups: changes when one comes or goes
function H.listKey(name, list)
  return name .. "|" .. #list .. "|" .. (list[1] and list[1].id or "") .. "|" .. (list[#list] and list[#list].id or "")
end

-- Every week of a channel with backups, newest first: {monday, first, last
-- (places oldest first), count, changes - the net over it, nil while
-- counted -, oldest: the oldest backup alone, nothing to count}
function H.weeks(name, list)
  local bs = H.oldestFirst(list)
  local weeks, byMonday = {}, {}
  for i, b in ipairs(bs) do
    local monday = K.monday(K.dayOfBackup(b))
    local w = byMonday[monday]
    if not w then
      w = { monday = monday, first = i, last = i }
      byMonday[monday] = w
      weeks[#weeks + 1] = w
    end
    w.last = i
  end
  local counted = H.want("weeks|" .. H.listKey(name, list), function(j)
    local out = {}
    j.all = #weeks
    for _, w in ipairs(weeks) do
      if w.first == 1 and w.last == 1 then
        out[w.monday] = "oldest"
      else
        out[w.monday] = #between(name, bs[math.max(1, w.first - 1)], bs[w.last]).order
      end
      j.done = j.done + 1
    end
    return out
  end)
  local newestFirst = {}
  for i = #weeks, 1, -1 do
    local w = weeks[i]
    w.count = w.last - w.first + 1
    if counted and not counted.failed then
      local c = counted[w.monday]
      w.oldest = c == "oldest"
      w.changes = type(c) == "number" and c or nil
    end
    newestFirst[#newestFirst + 1] = w
  end
  return newestFirst, counted ~= nil
end

-- One item's values over all the backups of a channel, newest first:
-- {{backup, value}, ...} where it changed, the oldest backup with the value
-- it had then last; nil while worked out
function H.history(name, list, key)
  local all, job = H.want("steps|" .. H.listKey(name, list), function(j)
    local bs = H.oldestFirst(list)
    local steps = {}
    j.all, j.done = #bs, 1
    for i = 2, #bs do
      steps[i] = between(name, bs[i - 1], bs[i])
      j.done = i
    end
    return { bs = bs, steps = steps }
  end, #list)
  if not all then return nil, job end
  if all.failed then return { failed = all.failed } end
  local rows, first = {}, nil
  for i = #all.bs, 2, -1 do
    local it = all.steps[i].items[key]
    if it then
      rows[#rows + 1] = { backup = all.bs[i], value = H.after(it) }
      first = it
    end
  end
  if first then rows[#rows + 1] = { backup = all.bs[1], value = H.before(first), oldest = true } end
  return rows
end

return H
