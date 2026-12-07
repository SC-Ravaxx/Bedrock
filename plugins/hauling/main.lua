-- Hauling: what to carry where, by UEX's commodity prices - the five routes
-- that pay most for the cargo you carry and the money you have, through the
-- jump points too, and for one commodity where it is cheapest and where it
-- pays most. A plugin for Bedrock, by Ravaxx.
--
-- The prices and ships are UEX's, as Bedrock fetches them (bedrock.uex);
-- the hold comes from the ship sat in (bedrock.ship) or picked, the money
-- from the wallet (bedrock.wallet) or typed in.

title = "Hauling"

-- what one level of a terminal's stock is called, 1 to 7 as UEX has them
local LEVELS = { "Empty", "Very low", "Low", "Medium", "High", "Very high", "Full" }
local DAY = 24 * 3600 * 1000

local S = bedrock.load() or {}
S.scu = S.scu or 96
S.money = S.money or 500000   -- aUEC
S.modules = S.modules or {}
-- S.ship, S.shipBoxes: the ship picked, and the box sizes its grid takes;
-- S.modules: by ship, the modules picked for it (the Galaxy's "Cargo
-- Module"), S.fitted: those the hold was last set for; S.ownMoney: the
-- money typed in, not the wallet's
local function save() bedrock.save(S) end

-- ---- figures as the player reads them: whole, with their thousands ----------
local function grouped(n)
  local s = tostring(math.floor(math.abs(n) + 0.5))
  local out = s:reverse():gsub("(%d%d%d)", "%1,"):reverse()
  if out:sub(1, 1) == "," then out = out:sub(2) end
  return (n < 0 and "-" or "") .. out
end

local function ago(ms)
  local d = (bedrock.now() - ms) / 1000
  if d < 3600 then return math.max(1, math.floor(d / 60)) .. " min ago" end
  if d < 2 * 86400 then return math.floor(d / 3600) .. " h ago" end
  return math.floor(d / 86400) .. " days ago"
end

local function level(n) return LEVELS[n] or "?" end

-- ---- the prices, by commodity -----------------------------------------------
-- where it can be bought: a price, and stock above empty; where it can be
-- sold: a price, and a terminal not full. Reports older than two weeks out.
-- Read again when Bedrock has fetched new prices.
local UEX, stamp = nil, -1
local buys, sells, commodities = {}, {}, {}
local illegal = {}  -- the goods UEX marks illegal, by name
local ships = {}   -- UEX's vehicles that carry cargo, by name

local function readPrices()
  if bedrock.uex.stamp() == stamp then return end
  stamp = bedrock.uex.stamp()
  UEX = bedrock.uex.prices()
  buys, sells, commodities, illegal = {}, {}, {}, {}
  local names = {}
  for _, r in ipairs(UEX and UEX.rows or {}) do
    if bedrock.now() - r.reported <= 14 * DAY then
      local c = r.commodity
      if r.buy > 0 and r.stockBuy > 1 then
        buys[c] = buys[c] or {}
        table.insert(buys[c], r)
      end
      if r.sell > 0 and r.stockSell > 0 and r.stockSell < 7 then
        sells[c] = sells[c] or {}
        table.insert(sells[c], r)
      end
      names[c] = true
      if r.illegal then illegal[c] = true end
    end
  end
  for c in pairs(names) do commodities[#commodities + 1] = c end
  table.sort(commodities)
  ships = {}
  for _, v in ipairs(bedrock.uex.vehicles() or {}) do
    if v.scu > 0 then ships[#ships + 1] = v end
  end
  table.sort(ships, function(x, y) return x.fullName < y.fullName end)
end

-- ---- the ship's modules ------------------------------------------------------
-- A ship that takes other modules (the Galaxy, the Retaliator) carries what
-- the modules fitted hold: the ones picked for it, else the ones that carry
-- most - the Galaxy's Cargo Module, not its Stock Module
local mostModules = {}
local function moduleOf(ship)
  if not (ship and bedrock.cargo) then return nil end
  if S.modules[ship] then return S.modules[ship] end
  if mostModules[ship] == nil then
    local all, best = bedrock.cargo(ship), nil
    for _, m in ipairs(all and all.modules or {}) do
      if not best or m.capacity > best.capacity then best = m end
    end
    mostModules[ship] = best and best.name or false
  end
  return mostModules[ship] or nil
end

-- what the ship's own grids take (bedrock.cargo), with its modules
local function cargoOf(ship, sizes, want)
  if not (bedrock.cargo and ship) then return nil end
  return bedrock.cargo(ship, sizes, want, moduleOf(ship))
end

-- ---- boxes ------------------------------------------------------------------
-- The boxes a terminal sells a commodity in make up what one buys: 83 SCU
-- out of 8, 16, 24 and 32 cannot be had - 80 can. For each set of sizes and
-- each amount up to the hold, the fewest boxes that make it (none where
-- none do).
local fewest, packed, routeMemo = {}, {}, {}
-- (all of it again when the ship, its hold or the money change)
local function forget() fewest, packed, routeMemo = {}, {}, {} end
local function boxesFor(offered)
  -- of those, the ones the ship's grid takes
  local sizes = {}
  for _, size in ipairs(offered) do
    local fits = S.shipBoxes == nil or #S.shipBoxes == 0
    for _, s in ipairs(S.shipBoxes or {}) do fits = fits or s == size end
    if fits then sizes[#sizes + 1] = size end
  end
  local key = table.concat(sizes, ",")
  local made = fewest[key]
  if made then return made end
  made = { n = { [0] = 0 }, last = {} }
  for total = 1, S.scu do
    for _, size in ipairs(sizes) do
      local before = made.n[total - size]
      if before and (made.n[total] == nil or before + 1 < made.n[total]) then
        made.n[total] = before + 1
        made.last[total] = size
      end
    end
  end
  fewest[key] = made
  return made
end

-- The box sizes a run goes in: those the terminal sells it in, up to the
-- largest the terminal buying it takes - one whose lift takes 24 SCU at
-- most buys no 32s; nil where UEX names none (any)
local function sizesFor(b, s)
  local sold = b.boxes or {}
  if #sold == 0 then return nil end
  local largest = 0
  for _, x in ipairs(s and s.boxes or {}) do largest = math.max(largest, x) end
  if largest == 0 then return sold end
  local out = {}
  for _, x in ipairs(sold) do
    if x <= largest then out[#out + 1] = x end
  end
  return out
end

-- The ship's own cargo grids, where Bedrock knows them (bedrock.cargo): what
-- its hold really takes in those boxes - the Freelancer MAX's rear grid is
-- three high and takes one layer of 32s, the rest flat
local function grid(sizes, want)
  if not (bedrock.cargo and S.ship) then return nil end
  local key = table.concat(sizes or {}, ",") .. "/" .. want
  if packed[key] == nil then packed[key] = cargoOf(S.ship, sizes, want) or false end
  return packed[key] or nil
end

-- The most one run can take: the hold, what the terminal has, what the
-- terminal buying it still takes (where UEX says), what the money buys
local function most(b, s)
  local n = S.scu
  if b.scuBuy > 0 and b.scuBuy < n then n = b.scuBuy end
  if (s.scuSell or 0) > 0 and s.scuSell < n then n = s.scuSell end
  local afford = math.floor(S.money / b.buy)
  if afford < n then n = afford end
  return math.max(0, n)
end

-- ...and of that what the boxes make (and fit)
local function amount(b, s, sizes)
  local n = most(b, s)
  if n == 0 then return 0 end
  local fit = grid(sizes, n)
  if fit then return fit.scu end
  if sizes == nil then return n end
  local made = boxesFor(sizes)
  while n > 0 and made.n[n] == nil do n = n - 1 end
  return n
end

-- Boxes, the largest first: "2 x 32 SCU, 16 SCU, 2 SCU" - a box's count,
-- size and SCU held together, so a line breaks at the commas only
local function boxList(list)
  local parts = {}
  for _, x in ipairs(list) do
    parts[#parts + 1] = (x.count > 1 and (x.count .. "\u{A0}\u{D7}\u{A0}") or "") .. x.size .. "\u{A0}SCU"
  end
  return table.concat(parts, ", ")
end

-- ...those of a run, in all
local function boxesText(sizes, n)
  local fit = n > 0 and grid(sizes, n)
  if fit then return boxList(fit.boxes) end
  if sizes == nil or n == 0 then return grouped(n) .. " SCU" end
  local made, count = boxesFor(sizes), {}
  local left = n
  while left > 0 do
    local size = made.last[left]
    count[size] = (count[size] or 0) + 1
    left = left - size
  end
  local list = {}
  for size, k in pairs(count) do list[#list + 1] = { size = size, count = k } end
  table.sort(list, function(x, y) return x.size > y.size end)
  return boxList(list)
end

-- ---- routes -----------------------------------------------------------------
-- For each commodity (or the one asked for) and terminal to buy at, the
-- terminal where one run makes most - in any system, through the jump
-- points too: its price, and what it still takes and the boxes it takes;
-- the routes that make most first
local function bestFrom(c, b)
  -- the terminals that pay more, by the most a run there could make; then
  -- what the hold really takes, until none could make more
  local offers = {}
  for _, s in ipairs(sells[c] or {}) do
    if s.sell > b.buy then
      local n = most(b, s)
      if n > 0 then offers[#offers + 1] = { s = s, most = n * (s.sell - b.buy) } end
    end
  end
  table.sort(offers, function(x, y) return x.most > y.most or (x.most == y.most and x.s.sell > y.s.sell) end)
  local best
  for _, o in ipairs(offers) do
    if best and o.most <= best.profit then break end
    local sizes = sizesFor(b, o.s)
    local n = amount(b, o.s, sizes)
    local margin = o.s.sell - b.buy
    if n > 0 and (not best or n * margin > best.profit) then
      best = { c = c, b = b, s = o.s, n = n, sizes = sizes, margin = margin, profit = n * margin }
    end
  end
  return best
end

local function routes(system, only)
  local key = table.concat({ stamp, S.ship or "", moduleOf(S.ship) or "", S.scu, S.money, system or "", only or "" }, "|")
  if routeMemo.key == key then return routeMemo.list end
  local all = {}
  for c, bs in pairs(buys) do
    for _, b in ipairs((only == nil or c == only) and bs or {}) do
      if system == nil or b.system == system then
        local best = bestFrom(c, b)
        if best then all[#all + 1] = best end
      end
    end
  end
  table.sort(all, function(x, y) return x.profit > y.profit end)
  routeMemo = { key = key, list = all }
  return all
end

-- ---- the game: the ship sat in, the wallet ---------------------------------
-- The ship one sits in as pilot, where UEX has it as a cargo ship: picked
-- for one, once each time one sits down in it
local satIn
local function shipOf(name)
  local low, best = name:lower()
  for _, v in ipairs(ships) do
    if v.fullName:lower() == low then return v end
    -- (else by the model's name at its end, the longest: "Freelancer MAX" before "MAX")
    local short = (v.name or ""):lower()
    if short ~= "" and low:sub(-#short) == short and (not best or #short > #best.name) then best = v end
  end
  return best
end

local function takeShip()
  local s = bedrock.ship and bedrock.ship()
  local now = s and s.pilot and s.name ~= "" and s.name or nil
  if now == satIn then return end
  satIn = now
  local v = now and shipOf(now)
  if v and v.fullName ~= S.ship then
    S.ship, S.scu, S.shipBoxes = v.fullName, v.scu, v.boxes
    local fit = bedrock.cargo and (bedrock.cargo(s.class, nil, nil, moduleOf(v.fullName)) or cargoOf(v.fullName))
    if fit then S.scu, S.fitted = fit.capacity, fit.module end
    forget()
    save()
  end
end

-- The money to spend: the wallet's balance, unless typed in
local function wallet() return bedrock.wallet and bedrock.wallet() end

local function takeMoney()
  local w = wallet()
  if w and not S.ownMoney and w.balance > 0 and w.balance ~= S.money then
    S.money = w.balance
    forget()
  end
end

-- ...and what hauling brought this session: the commodities bought and sold
local function hauled()
  local w = wallet()
  if not w then return end
  local bought, sold = 0, 0
  for _, c in ipairs(w.session.changes) do
    if c.kind == "Commodities" then
      if c.delta < 0 then bought = bought - c.delta else sold = sold + c.delta end
    end
  end
  if bought == 0 and sold == 0 then return end
  return bought, sold, sold - bought
end

-- ---- the window -------------------------------------------------------------
local SYSTEMS = { "All", "Stanton", "Pyro", "Nyx" }

-- a wide field where this Bedrock has one, a counter where not
local function figure(ui, id, label, value, unit)
  if ui.features and ui.features.number then return ui.number(id, label, value, unit) end
  return ui.counter(id, label .. " (" .. unit .. ")", value)
end

-- The ship: picked from UEX's list, its hold and its boxes with it - the
-- hold its own grids take where Bedrock knows them, not UEX's figure
local function shipPicker(ui)
  local typed = ui.search("ship", S.ship and ("Ship: " .. S.ship) or "Your ship")
  if typed == "" then return end
  local offered = {}
  for _, v in ipairs(ships) do
    if v.fullName:lower():find(typed:lower(), 1, true) then
      local fit = cargoOf(v.fullName)
      offered[#offered + 1] = { "ship:" .. v.fullName, v.fullName .. "  \u{B7}  " .. grouped(fit and fit.capacity or v.scu) .. " SCU" }
      if #offered == 4 then break end
    end
  end
  if #offered == 0 then
    ui.text("No cargo ship of that name.", "dim")
    return
  end
  local clicked = ui.buttons(offered)
  if clicked then
    for _, v in ipairs(ships) do
      if "ship:" .. v.fullName == clicked then
        S.ship, S.scu, S.shipBoxes = v.fullName, v.scu, v.boxes
        local fit = cargoOf(v.fullName)
        if fit then S.scu, S.fitted = fit.capacity, fit.module end
        forget()
        save()
      end
    end
  end
end

local function cargoAndMoney(ui)
  takeShip()
  takeMoney()
  shipPicker(ui)
  if S.ship then
    -- what its hold takes in all, by its own grids where Bedrock knows them;
    -- else the largest box UEX names
    local fit = cargoOf(S.ship)
    local largest = 0
    for _, s in ipairs(S.shipBoxes or {}) do largest = math.max(largest, s) end
    -- the modules it takes, where it takes others: picked here, kept for it
    if fit and fit.modules and #fit.modules > 1 then
      local names, at = {}, 1
      for i, m in ipairs(fit.modules) do
        names[i] = m.name:gsub(" Module", "")
        if m.name == fit.module then at = i end
      end
      local pick = ui.chips("module:" .. S.ship, names, at)
      local m = fit.modules[pick]
      if m and m.name ~= fit.module then
        -- kept for this ship, also after a restart
        S.modules[S.ship] = m.name
        save()
        fit = cargoOf(S.ship)
      end
    end
    -- the hold follows the modules fitted (typed in less stays, till they change)
    if fit and fit.module and fit.module ~= S.fitted then
      S.fitted, S.scu = fit.module, fit.capacity
      forget()
      save()
    end
    ui.text(S.ship .. (satIn and shipOf(satIn) and shipOf(satIn).fullName == S.ship and "  \u{B7}  sitting in it" or "") ..
            (fit and fit.module and ("  \u{B7}  " .. fit.module) or "") ..
            (fit and ("  \u{B7}  " .. grouped(fit.capacity) .. " SCU") or "") ..
            (not fit and largest > 0 and ("  \u{B7}  boxes up to " .. largest .. " SCU") or ""), "dim")
    if fit and #fit.boxes > 0 then ui.text("Fits " .. boxList(fit.boxes), "dim") end
  end
  local scu = figure(ui, "scu", "Cargo", S.scu, "SCU")
  local money = figure(ui, "money", "To spend", S.money, "aUEC")
  if scu ~= S.scu or money ~= S.money then
    S.scu = math.max(1, math.min(scu, 10000))
    if money ~= S.money then S.ownMoney = true end
    S.money = math.max(1, money)
    forget()
    save()
  end
  local w = wallet()
  if w and S.ownMoney then
    if ui.buttons({ { "wallet", "Use wallet  \u{B7}  " .. grouped(w.balance) .. " aUEC" } }) == "wallet" then
      S.ownMoney = false
      save()
    end
  elseif w then
    ui.text("From your wallet", "dim")
  end
end

-- What hauling brought this session, from the wallet
local function sessionCard(ui)
  local bought, sold, net = hauled()
  if not bought then return end
  if ui.card("session", "This session", {
    subtitle = "Commodities bought and sold",
    chip = (net >= 0 and "+" or "") .. grouped(net) .. " aUEC",
    tone = net >= 0 and "good" or "bad",
  }) then
    ui.row("Bought", "-" .. grouped(bought) .. " aUEC")
    ui.row("Sold", "+" .. grouped(sold) .. " aUEC")
    ui.close()
  end
end

-- A route as a card: what it makes on top; open, where to buy and sell, the
-- boxes, what it costs and makes
local function routeCard(ui, id, r, named)
  local systems = r.b.system == r.s.system and r.b.system or (r.b.system .. " \u{2192} " .. r.s.system)
  local note = systems .. "  \u{B7}  supply " .. level(r.b.stockBuy) .. "  \u{B7}  their stock " .. level(r.s.stockSell)
  -- goods UEX marks illegal: said on the card, beside what it makes (in the
  -- note where this Bedrock draws no mark)
  local illegal = r.b.illegal or r.s.illegal
  local marks = ui.features and ui.features.mark
  local open = ui.card(id, (named and (r.c .. "  \u{B7}  ") or "") .. r.b.terminal .. " \u{2192} " .. r.s.terminal, {
    subtitle = grouped(r.n) .. " SCU \u{D7} " .. grouped(r.margin) .. " aUEC",
    chip = "+" .. grouped(r.profit) .. " aUEC",
    tone = "good",
    mark = illegal and marks and "Illegal" or nil,
    note = (illegal and not marks and "Illegal  \u{B7}  " or "") .. note,
  })
  if not open then return end
  ui.row("Buy at " .. r.b.terminal .. ", " .. r.b.system, grouped(r.b.buy) .. " aUEC/SCU")
  ui.row("Boxes", boxesText(r.sizes, r.n))
  ui.row("Supply", level(r.b.stockBuy) .. (r.b.scuBuy > 0 and ("  \u{B7}  " .. grouped(r.b.scuBuy) .. " SCU") or ""))
  ui.row("Sell at " .. r.s.terminal .. ", " .. r.s.system, grouped(r.s.sell) .. " aUEC/SCU")
  ui.row("Their stock", level(r.s.stockSell) .. "  \u{B7}  " .. grouped(r.s.scuSellStock) .. " SCU")
  if (r.s.scuSell or 0) > 0 then ui.row("Demand", grouped(r.s.scuSell) .. " SCU") end
  ui.row("Costs", grouped(r.n * r.b.buy) .. " aUEC")
  ui.row("Sells for", grouped(r.n * r.s.sell) .. " aUEC")
  ui.row("Makes", "+" .. grouped(r.profit) .. " aUEC", "good")
  ui.row("Reported", ago(math.min(r.b.reported, r.s.reported)), "dim")
  ui.close()
end

local function routesTab(ui)
  cargoAndMoney(ui)
  local pick = ui.chips("system", SYSTEMS, 1)   -- where you buy
  local list = routes(pick > 1 and SYSTEMS[pick] or nil)
  ui.gap()
  sessionCard(ui)
  if #list == 0 then
    ui.text("No route pays for this cargo and money.", "dim")
    return
  end
  for i = 1, math.min(5, #list) do routeCard(ui, "r" .. i, list[i], true) end
end

local function commodityTab(ui)
  local typed = ui.search("find", "Commodity")
  local found
  if typed ~= "" then
    for _, c in ipairs(commodities) do
      if c:lower():find(typed:lower(), 1, true) then found = c break end
    end
  end
  if not found then
    ui.text(typed == "" and "Type a commodity's name." or "No commodity of that name.", "dim")
    return
  end
  -- goods UEX marks illegal: said after the heading and on both cards, as on
  -- the route cards (after the heading's text where this Bedrock draws no mark)
  local marks = ui.features and ui.features.mark
  local mark = illegal[found] and marks and "Illegal" or nil
  ui.heading(found .. (illegal[found] and not marks and "  \u{B7}  Illegal" or ""), { mark = mark })
  -- what a run makes with this ship and money: the best few
  cargoAndMoney(ui)
  local runs = routes(nil, found)
  ui.gap()
  if #runs == 0 then
    ui.text("No run of it pays for this cargo and money.", "dim")
  else
    local r = runs[1]
    ui.text("Best run: " .. grouped(r.n) .. " SCU bought at " .. r.b.terminal .. " for " .. grouped(r.n * r.b.buy) ..
            " aUEC, sold at " .. r.s.terminal .. " for " .. grouped(r.n * r.s.sell) .. " aUEC - +" ..
            grouped(r.profit) .. " aUEC.")
    for i = 1, math.min(3, #runs) do routeCard(ui, "c" .. i, runs[i], false) end
  end
  ui.gap()
  local bs, ss = {}, {}
  for _, r in ipairs(buys[found] or {}) do bs[#bs + 1] = r end
  for _, r in ipairs(sells[found] or {}) do ss[#ss + 1] = r end
  table.sort(bs, function(x, y) return x.buy < y.buy end)
  table.sort(ss, function(x, y) return x.sell > y.sell end)
  if ui.card("buy", "Cheapest to buy", { subtitle = #bs .. " terminals", mark = mark }) then
    if #bs == 0 then ui.row("Nowhere in stock", "", "dim") end
    for i = 1, math.min(6, #bs) do
      local r = bs[i]
      ui.row(r.terminal .. ", " .. r.system, grouped(r.buy) .. " aUEC  \u{B7}  " .. level(r.stockBuy))
    end
    ui.close()
  end
  if ui.card("sell", "Pays most", { subtitle = #ss .. " terminals", mark = mark }) then
    if #ss == 0 then ui.row("Nobody buys it now", "", "dim") end
    for i = 1, math.min(6, #ss) do
      local r = ss[i]
      ui.row(r.terminal .. ", " .. r.system, grouped(r.sell) .. " aUEC  \u{B7}  " .. level(r.stockSell))
    end
    ui.close()
  end
end

function draw(ui)
  if not bedrock.uex then
    ui.text("This Bedrock gives plugins no UEX prices yet.", "dim")
    return
  end
  readPrices()
  if not UEX then
    subtitle = "UEX prices"
    ui.text("No UEX prices yet. Bedrock fetches them while this page is open - unless UEX is off in Bedrock.", "dim")
    return
  end
  subtitle = "UEX prices  \u{B7}  " .. ago(UEX.updated)
  local tab = ui.tabs("tab", { "Routes", "Commodity" }, 1)
  if tab == 1 then routesTab(ui) else commodityTab(ui) end
end
