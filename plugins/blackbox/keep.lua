-- Why a backup is kept, and how long: the newest `keep` and the newest of
-- each of the last `keepdistinct` keybind sets (SC Blackbox's own rule, its
-- numbers from its settings), the newest of each finished week for 8 weeks
-- after it and of each finished month for 12 months after it, the last
-- backup made in each of the 6 versions before the current one, and what the
-- player keeps by hand. Pure: the backups, the day and the game's versions
-- come in.

local K = {}

K.WEEKS, K.MONTHS, K.VERSIONS = 8, 12, 6

local DOT = "  \u{B7}  "
local MONTHS = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" }
K.MONTHS_SHORT = MONTHS

-- ---- days ----------------------------------------------------------------------
-- A day is a number: days since 1 Jan 1970 of a date on the player's
-- calendar (Howard Hinnant's days_from_civil and back)

function K.dayOf(y, m, d)
  y = m <= 2 and y - 1 or y
  local era = (y >= 0 and y or y - 399) // 400
  local yoe = y - era * 400
  local doy = (153 * (m + (m > 2 and -3 or 9)) + 2) // 5 + d - 1
  local doe = yoe * 365 + yoe // 4 - yoe // 100 + doy
  return era * 146097 + doe - 719468
end

function K.dateOf(day)
  local z = day + 719468
  local era = (z >= 0 and z or z - 146096) // 146097
  local doe = z - era * 146097
  local yoe = (doe - doe // 1460 + doe // 36524 - doe // 146096) // 365
  local doy = doe - (365 * yoe + yoe // 4 - yoe // 100)
  local mp = (5 * doy + 2) // 153
  local d = doy - (153 * mp + 2) // 5 + 1
  local m = mp < 10 and mp + 3 or mp - 9
  local y = yoe + era * 400
  return m <= 2 and y + 1 or y, m, d
end

-- The Monday of a day's week (1 Jan 1970 was a Thursday)
function K.monday(day)
  return day - (day + 3) % 7
end

-- A month as one number, and its first day
function K.monthOf(day)
  local y, m = K.dateOf(day)
  return y * 12 + m - 1
end

function K.firstOf(month)
  return K.dayOf(month // 12, month % 12 + 1, 1)
end

-- The day a backup was made, by its id: yyyy-MM-dd_HH-mm-ss, the player's time
function K.idDay(id)
  local y, m, d = (id or ""):match("^(%d%d%d%d)%-(%d%d)%-(%d%d)_")
  if not y then return nil end
  return K.dayOf(tonumber(y), tonumber(m), tonumber(d))
end

local function dayOfBackup(b)
  return b.day or K.idDay(b.id) or 0
end
K.dayOfBackup = dayOfBackup

-- "14 Dec", "1 Nov 2027" - the year where it is not this one
function K.dayWords(day, today)
  local y, m, d = K.dateOf(day)
  local ty = K.dateOf(today)
  return d .. " " .. MONTHS[m] .. (y == ty and "" or (" " .. y))
end

-- "16 – 22 NOV", "26 OCT – 1 NOV": the week from its Monday
function K.weekWords(monday)
  local _, m1, d1 = K.dateOf(monday)
  local _, m2, d2 = K.dateOf(monday + 6)
  local up = function(m) return MONTHS[m]:upper() end
  if m1 == m2 then return d1 .. " \u{2013} " .. d2 .. " " .. up(m2) end
  return d1 .. " " .. up(m1) .. " \u{2013} " .. d2 .. " " .. up(m2)
end

-- ---- reasons ---------------------------------------------------------------------
-- `list`: a channel's backups, newest first ({id, created, keybindhash, kept};
-- `day` where the id holds no date). `opt`: today (a day), keep,
-- keepdistinct, versions ({{version, since}, ...} oldest first, or nil) and
-- byHand(b) - whether the player keeps it. Per id:
--   recent    one of the newest `keep`
--   keybinds  the newest of its keybind set, one of the last `keepdistinct`
--   weekly    the newest of a finished week: the day it goes (8 weeks after
--             the week's end)
--   monthly   the newest of a finished month: the day it goes (12 months
--             after the month's end)
--   lastIn    the version it is the last backup of (6 before the current)
--   kept      kept by hand
function K.reasons(list, opt)
  local out = {}
  for _, b in ipairs(list) do out[b.id] = {} end
  for i = 1, math.min(opt.keep, #list) do out[list[i].id].recent = true end
  local sets, n = {}, 0
  for _, b in ipairs(list) do
    local h = b.keybindhash or ""
    if not sets[h] and n < opt.keepdistinct then
      sets[h] = true
      n = n + 1
      out[b.id].keybinds = true
    end
  end
  local today = opt.today
  local thisWeek, thisMonth = K.monday(today), K.monthOf(today)
  local weeks, months = {}, {}
  for _, b in ipairs(list) do
    local day = dayOfBackup(b)
    local week, month = K.monday(day), K.monthOf(day)
    if week < thisWeek and not weeks[week] then
      weeks[week] = true
      local goes = week + 7 * (K.WEEKS + 1)
      if today < goes then out[b.id].weekly = goes end
    end
    if month < thisMonth and not months[month] then
      months[month] = true
      local goes = K.firstOf(month + K.MONTHS + 1)
      if today < goes then out[b.id].monthly = goes end
    end
  end
  local versions = opt.versions or {}
  for k = math.max(2, #versions - K.VERSIONS + 1), #versions do
    local made, next = versions[k - 1], versions[k]
    for _, b in ipairs(list) do
      if b.created < next.since then
        if b.created >= made.since then out[b.id].lastIn = made.version end
        break
      end
    end
  end
  if opt.byHand then
    for _, b in ipairs(list) do
      if opt.byHand(b) then out[b.id].kept = true end
    end
  end
  return out
end

function K.any(r)
  return r ~= nil and (r.recent or r.keybinds or r.weekly or r.monthly or r.lastIn or r.kept) and true or false
end

-- The reasons SC Blackbox's rule does not know - a backup kept for one of
-- them is marked kept, so that SC Blackbox keeps it as well: their words,
-- "weekly, monthly", or nil
function K.lasting(r)
  if not r then return nil end
  local w = {}
  if r.lastIn then w[#w + 1] = "last in " .. r.lastIn end
  if r.monthly then w[#w + 1] = "monthly" end
  if r.weekly then w[#w + 1] = "weekly" end
  return #w > 0 and table.concat(w, ", ") or nil
end

-- The chip of a card: the reason that keeps it longest; nil for none
function K.chip(r)
  if not r then return nil end
  if r.kept then return "KEPT", "good" end
  if r.lastIn then return "LAST IN " .. r.lastIn end
  if r.monthly then return "MONTHLY" end
  if r.weekly then return "WEEKLY" end
  if r.keybinds then return "KEYBINDS" end
  return nil
end

-- Its reasons in words, with their ends: "Weekly until 14 Dec"; nil for none
function K.words(r, today, keep)
  if not r then return nil end
  local w = {}
  if r.kept then w[#w + 1] = "By hand" end
  if r.lastIn then w[#w + 1] = "Last in " .. r.lastIn end
  if r.monthly then w[#w + 1] = "Monthly until " .. K.dayWords(r.monthly, today) end
  if r.weekly then w[#w + 1] = "Weekly until " .. K.dayWords(r.weekly, today) end
  if r.keybinds then w[#w + 1] = "Newest with its keybinds" end
  if #w == 0 and r.recent then w[1] = "Newest " .. keep end
  return #w > 0 and table.concat(w, DOT) or nil
end

-- What the rule takes next, and when: { {backup, after = n} by the number
-- of new backups (each with the newest's keybinds), {backup, newKeybinds =
-- true} with a new keybind set, {backup, on = <day>} by the calendar }
function K.nextToGo(list, opt, most)
  most = most or 3
  local out, listed = {}, {}
  local newest = list[1]
  local hash = newest and newest.keybindhash or ""
  local sim = {}
  for i, b in ipairs(list) do sim[i] = b end
  for k = 1, opt.keep + 10 do
    table.insert(sim, 1, { id = "\1new" .. k, keybindhash = hash, created = opt.now or 0, day = opt.today, new = true })
    local r = K.reasons(sim, opt)
    for i = #sim, 1, -1 do
      local b = sim[i]
      if not b.new and not K.any(r[b.id]) then
        if #out < most then out[#out + 1] = { backup = b, after = k } end
        listed[b.id] = true
        table.remove(sim, i)
      end
    end
    if #out >= most then break end
  end
  -- ...with a new keybind set: what goes then and would not with one more
  local one = {}
  for i, b in ipairs(list) do one[i + 1] = b end
  one[1] = { id = "\1new", keybindhash = "\1new", created = opt.now or 0, day = opt.today, new = true }
  local r1 = K.reasons(one, opt)
  for _, b in ipairs(list) do
    if not K.any(r1[b.id]) and not listed[b.id] then
      out[#out + 1] = { backup = b, newKeybinds = true }
      listed[b.id] = true
    end
  end
  -- ...and by the calendar: kept for a week or a month alone
  local r = K.reasons(list, opt)
  local dated = {}
  for _, b in ipairs(list) do
    local x = r[b.id]
    if (x.weekly or x.monthly) and not (x.recent or x.keybinds or x.lastIn or x.kept) and not listed[b.id] then
      dated[#dated + 1] = { backup = b, on = math.max(x.weekly or 0, x.monthly or 0) }
    end
  end
  table.sort(dated, function(a, b) return a.on < b.on end)
  for i = 1, math.min(most, #dated) do out[#out + 1] = dated[i] end
  return out
end

-- The rule in two lines; without the game's versions no LAST IN
function K.ruleLines(keep, keepdistinct, withVersions)
  local one = "KEEPS - Newest " .. keep .. DOT .. "Weekly for " .. K.WEEKS .. " weeks" .. DOT .. "Monthly for " ..
    K.MONTHS .. " months"
  local two = (withVersions and ("Last in each of " .. K.VERSIONS .. " versions" .. DOT) or "") .. "Last " ..
    keepdistinct .. " keybind sets" .. DOT .. "Kept by hand"
  return one, two
end

return K
