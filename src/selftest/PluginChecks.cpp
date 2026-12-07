// The self-test of plugins: signed folders of Lua, run apart (Plugins, PluginHost).
// Blackbox's backups of the game's files are in BackupChecks.cpp.
#include "SelfTestSupport.h"
#include "UexVehicles.h"

namespace selftest_detail {

void checkPlugins(bool& allPassed) {
    // ---- Plugins: signed folders of Lua, run apart ----
    {
        namespace P = SCMiner::Plugins;
        // what the plugin drew, printed when a check of it fails
        const auto dumpItems = [](const char* what, std::initializer_list<const std::vector<P::UiItem>*> lists,
                                  const std::string& error) {
            for (const auto* items : lists) {
                std::cout << "    " << what << ": " << items->size();
                for (const P::UiItem& item : *items) std::cout << " [" << item.text << "]";
                std::cout << " " << error << std::endl;
            }
        };
        const TempFolder temp("bedrock_selftest_plugins");
        const std::filesystem::path& root = temp.path();
        std::error_code ec;
        const std::string probeLua = R"LUA(
title = "PROBE"
local sandbox = io == nil and os == nil and load == nil and dofile == nil and loadfile == nil
    and require == nil and package == nil and debug == nil and string.dump == nil
local data = bedrock.data("things")
local saved = bedrock.load()
local count, old = 0, 0
bedrock.watch("TheCollector", function(line, isOld)
  if isOld then old = old + 1 else count = count + 1 end
  if line:find("LOOP") then while true do end end
  if line:find("HOG") then local t = {} for i = 1, 1e7 do t[i] = string.rep("x", 1048576) .. i end end
  if line:find("FAIL") then error("on purpose") end
end, true)
local n = saved and saved.n or 0
function draw(ui)
  ui.heading("PROBE")
  ui.text(sandbox and "sandbox" or "open")
  ui.text(data.trades[1].wants[1].name .. " " .. data.trades[1].wants[1].amount)
  ui.text("count " .. count .. " old " .. old)
  ui.text("saved " .. n)
  local tab = ui.tabs("tabs", {"ONE", "TWO"}, 1)
  ui.text("tab " .. tab)
  if ui.card("c1", "CARD", {chip = "READY", tone = "good", note = "NOTE", faint = true,
                            subtitle = ui.features and ui.features.note and ui.features.faint and "FEATURES" or ""}) then
    ui.row("left", "right", "bad")
    ui.close()
  end
  local v = ui.counter("k", "Carinite", n)
  if v ~= n then n = v; bedrock.save({n = n, list = {1, 2, 3}, name = "x\"y"}) end
  local b = ui.buttons({{"go", "GO", "primary"}, {"stop", "STOP", "danger"}})
  if b then ui.text("clicked " .. b) end
end
)LUA";
        auto plugin = [&](const std::string& id, const std::string& needs) {
            writeFile(root / id / "plugin.json",
                      "{\"id\":\"" + id + "\",\"name\":\"Probe\",\"version\":\"1.0\",\"bedrock\":\"" + needs + "\"}");
            writeFile(root / id / "main.lua", probeLua);
            writeFile(root / id / "data" / "things.json",
                      "{\"trades\":[{\"id\":\"a\",\"wants\":[{\"name\":\"Carinite\",\"amount\":10}]}]}");
        };
        const P::Key seed = P::testSeed();
        const std::vector<P::Key> keys = {P::publicKeyOf(seed)};
        auto sign = [&](const std::string& id) {
            writeFile(root / id / "plugin.sig", P::signatureOf(P::manifestOf(root / id), seed));
        };
        plugin("probe", "2.0");
        sign("probe");
        plugin("loose", "");
        plugin("newer", "9.0");
        sign("newer");
        plugin("tampered", "");
        sign("tampered");
        writeFile(root / "tampered" / "main.lua", probeLua + "\n-- one line more\n");
        writeFile(root / "broken" / "plugin.json", "{\"id\": not json");
        // a signature: the manifest by the key, nothing else
        const std::string manifest = P::manifestOf(root / "probe");
        P::Key otherSeed = seed;
        otherSeed[0] ^= 1;
        const std::string signature = P::signatureOf(manifest, seed);
        // ...and one made by ssh-keygen -Y sign -n bedrock-plugin -O hashalg=sha512 (a throwaway key)
        const P::Key sshKey = {0x22, 0xb1, 0x5a, 0xe9, 0x65, 0xf9, 0x7f, 0xa3, 0x8f, 0x5a, 0x36, 0xb5, 0x03, 0xf0, 0x46, 0xbd,
                               0x73, 0x91, 0xd7, 0x13, 0x5b, 0x8b, 0x53, 0x16, 0x98, 0x1c, 0xde, 0x01, 0x25, 0x01, 0xac, 0xb1};
        const std::string sshSignature = "-----BEGIN SSH SIGNATURE-----\n"
                                 "U1NIU0lHAAAAAQAAADMAAAALc3NoLWVkMjU1MTkAAAAgIrFa6WX5f6OPWja1A/BGvXOR1x\n"
                                 "Nbi1MWmBzeASUBrLEAAAAOYmVkcm9jay1wbHVnaW4AAAAAAAAABnNoYTUxMgAAAFMAAAAL\n"
                                 "c3NoLWVkMjU1MTkAAABAPY/vx4W56U2l4dugVFhEjVZH3ouSrc/ysRTDQUe6HVJcFITi2Y\n"
                                 "Q4+6Uy+yaeOTqxu4hJ3JorBxKwElHmywfqAw==\n"
                                 "-----END SSH SIGNATURE-----\n";
        const bool fromSsh = P::signedBy("0123abcd  main.lua\n", sshSignature, {sshKey}) &&
                             !P::signedBy("0123abcd  main.lua\n", sshSignature, keys) &&
                             !P::signedBy("0123abcd  main.lub\n", sshSignature, {sshKey});
        const bool signs = manifest.find("  main.lua\n") != std::string::npos &&
                           manifest.find("  data/things.json\n") != std::string::npos &&
                           manifest.find("plugin.sig") == std::string::npos &&
                           signature.rfind("-----BEGIN SSH SIGNATURE-----\n", 0) == 0 &&
                           P::signedBy(manifest, signature, keys) &&
                           !P::signedBy(manifest, signature, {P::publicKeyOf(otherSeed)}) &&
                           !P::signedBy(manifest + "x", signature, keys) && !P::signedBy(manifest, "", keys) &&
                           !P::signedBy(manifest, std::string(128, 'g'), keys) && fromSsh;
        allPassed &= check(signs, "a plugin's manifest: every file but plugin.sig by its SHA-512; an SSH signature "
                                  "of it passes with the signing key alone and for that manifest alone, "
                                  "one by ssh-keygen too");
        const std::vector<P::Info> found = P::discover(root, keys, false, "2.7.0");
        auto info = [&](const std::string& id) {
            for (const P::Info& i : found) {
                if (i.id == id) return i;
            }
            return P::Info();
        };
        const bool findings = found.size() == 5 && info("probe").trusted && info("probe").problem.empty() &&
                              info("probe").name == "Probe" && info("probe").needs == "2.0" &&
                              info("loose").problem.rfind("NOT SIGNED", 0) == 0 &&
                              info("newer").trusted && info("newer").problem.rfind("NEEDS BEDROCK 9.0", 0) == 0 &&
                              info("tampered").problem.rfind("FILES CHANGED", 0) == 0 &&
                              info("broken").problem.rfind("BROKEN", 0) == 0 &&
                              P::discover(root, keys, true, "2.7.0")[1].id == "loose" &&
                              P::discover(root, keys, true, "2.7.0")[1].problem.empty();
        allPassed &= check(findings, "plugin folders: signed runs; unsigned, changed after signing, broken or for a "
                                     "newer Bedrock does not - a developer may run his own unsigned");
        // running: the language without the world, its data, its state,
        // the log lines it watches, its window and what the player did in it
        P::Plugin probe(info("probe"), root / "state" / "probe.json");
        const bool started = probe.start() && probe.running() && probe.title() == "PROBE";
        P::UiState state;
        auto texts = [](const std::vector<P::UiItem>& items) {
            std::string all;
            for (const P::UiItem& item : items) {
                if (item.kind == P::UiItem::Kind::Text) all += item.text + "|";
            }
            return all;
        };
        const std::vector<P::UiItem> first = probe.draw(state);
        probe.logLine("<x> TheCollector old", true);
        probe.logLine("<x> TheCollector new", false);
        probe.logLine("<x> nothing of it", false);
        const bool wanted = probe.wants("a TheCollector b", false) && !probe.wants("a b", false);
        state.picks["tabs"] = 2;
        state.open.insert("c1");
        state.clicked = "k:+";
        const std::vector<P::UiItem> second = probe.draw(state);
        state.clicked = "go";
        const std::vector<P::UiItem> third = probe.draw(state);
        const std::vector<P::UiItem> fourth = probe.draw(state);
        const std::string saved = readFile(root / "state" / "probe.json");
        bool rowInCard = false;
        for (size_t i = 0; i + 2 < second.size(); i++) {
            rowInCard |= second[i].kind == P::UiItem::Kind::Card && second[i].open && second[i].chip == "READY" &&
                         second[i].tone == P::UiItem::Tone::Good && second[i + 1].kind == P::UiItem::Kind::Row &&
                         second[i + 1].value == "right" && second[i + 2].kind == P::UiItem::Kind::CardEnd;
        }
        bool counted = false;
        for (const P::UiItem& item : second) counted |= item.kind == P::UiItem::Kind::Counter && item.value == "1";
        const bool runs = started && first.size() == 10 && first[0].kind == P::UiItem::Kind::Heading &&
                          texts(first) == "sandbox|Carinite 10|count 0 old 0|saved 0|tab 1|" && wanted &&
                          texts(second) == "sandbox|Carinite 10|count 1 old 1|saved 0|tab 2|" && rowInCard && counted &&
                          texts(third).find("saved 1|") != std::string::npos &&
                          texts(third).find("clicked go|") != std::string::npos &&
                          texts(fourth).find("clicked") == std::string::npos && state.clicked.empty() &&
                          saved.find("\"n\":1") != std::string::npos && saved.find("[1,2,3]") != std::string::npos &&
                          saved.find("\"x\\\"y\"") != std::string::npos;
        allPassed &= check(runs, "a plugin runs: no io, os, load or bytecode; its data and saved state; the log "
                                 "lines it watches, old and new; its window with tabs, cards, counters and buttons, "
                                 "a click counting once");
        bool noted = false;
        for (const P::UiItem& item : first) {
            noted |= item.kind == P::UiItem::Kind::Card && item.note == "NOTE" && item.faint && item.value == "FEATURES";
        }
        allPassed &= check(noted, "...a card's note and faint reach the window, and ui.features names both");
        // ...a number field: a figure typed, past what a counter takes, and
        // its unit; ui.features says it is there
        {
            P::Info figures = info("probe");
            figures.id = "figures";
            const TempFolder figuresFolder("bedrock_selftest_plugin_figures");
            figures.folder = figuresFolder.path();
            writeFile(figures.folder / "main.lua", R"LUA(
title = "FIGURES"
function draw(ui)
  local v = ui.number("money", "To spend", 500000, "aUEC")
  ui.text("money " .. v .. " " .. tostring(ui.features and ui.features.number))
end
)LUA");
            P::Plugin plugin(figures, figures.folder / "state.json");
            P::UiState figureState;
            const bool started = plugin.start();
            const std::vector<P::UiItem> before = plugin.draw(figureState);
            figureState.numbers["money"] = 12500000000LL;
            const std::vector<P::UiItem> after = plugin.draw(figureState);
            figureState.numbers["money"] = 9999999999999LL;
            const std::vector<P::UiItem> most = plugin.draw(figureState);
            const bool typed = started && before.size() == 2 && before[0].kind == P::UiItem::Kind::Number &&
                               before[0].value == "500000" && before[0].note == "aUEC" && before[0].text == "To spend" &&
                               before[1].text == "money 500000 true" && after.size() == 2 &&
                               after[1].text == "money 12500000000 true" && most.size() == 2 &&
                               most[0].value == "999999999999";
            allPassed &= check(typed, "...a number field: a figure typed into it, beyond a counter's 999,999, up to 12 "
                                      "figures, with its unit; ui.features names it");
        }
        // ...a row with an id opens and shuts as a card's head does, one
        // without stays a line; ui.features says rows open
        {
            P::Info rows = info("probe");
            rows.id = "rows";
            const TempFolder rowsFolder("bedrock_selftest_plugin_rows");
            rows.folder = rowsFolder.path();
            writeFile(rows.folder / "main.lua", R"LUA(
title = "ROWS"
function draw(ui)
  local open = ui.row("Fog", "5 to 4", "dim", "r:fog")
  local plain = ui.row("Gas Clouds", "3 to 4")
  ui.text("row " .. tostring(open) .. " " .. tostring(plain) .. " " .. tostring(ui.features and ui.features.rows))
end
)LUA");
            P::Plugin plugin(rows, rows.folder / "state.json");
            P::UiState rowState;
            const bool started = plugin.start();
            const std::vector<P::UiItem> shut = plugin.draw(rowState);
            rowState.open.insert("r:fog");
            const std::vector<P::UiItem> opened = plugin.draw(rowState);
            const bool opens = started && shut.size() == 3 && shut[0].kind == P::UiItem::Kind::Row &&
                               shut[0].id == "r:fog" && !shut[0].open && shut[0].tone == P::UiItem::Tone::Dim &&
                               shut[1].kind == P::UiItem::Kind::Row && shut[1].id.empty() &&
                               shut[2].text == "row false nil true" && opened.size() == 3 && opened[0].open &&
                               !opened[1].open && opened[2].text == "row true nil true";
            allPassed &= check(opens, "...a row with an id opens and shuts as a card's head does, one without stays a "
                                      "line; ui.features names it");
        }
        // ...UEX's lists, for a plugin with uex access alone; nil while
        // Bedrock has none
        {
            P::Info market = info("probe");
            market.id = "market";
            const TempFolder marketFolder("bedrock_selftest_plugin_market");
            market.folder = marketFolder.path();
            writeFile(market.folder / "main.lua", R"LUA(
title = "MARKET"
function draw(ui)
  if not bedrock.uex then ui.text("no uex") return end
  local p, v = bedrock.uex.prices(), bedrock.uex.vehicles()
  if not p then ui.text("none " .. bedrock.uex.stamp()) return end
  local r = p.rows[1]
  ui.text(#p.rows .. " " .. p.updated .. " " .. r.commodity .. " " .. r.terminal .. " " .. r.system .. " " .. r.buy ..
          " " .. r.sell .. " " .. r.scuBuy .. " " .. r.stockBuy .. " " .. r.stockSell .. " " .. #r.boxes .. " " ..
          r.reported .. " " .. v[1].fullName .. " " .. v[1].scu .. " " .. v[1].boxes[#v[1].boxes])
end
)LUA");
            const std::string terminals =
                "{\"status\":\"ok\",\"data\":[{\"id\":7,\"star_system_name\":\"Stanton\",\"planet_name\":\"Hurston\"}]}";
            const std::string list =
                "{\"status\":\"ok\",\"data\":[{\"id_terminal\":7,\"terminal_name\":\"Lorville\",\"commodity_name\":"
                "\"Agricium\",\"price_buy\":2400,\"price_sell\":0,\"scu_buy\":312,\"status_buy\":4,\"status_sell\":0,"
                "\"container_sizes\":\"1,2,4,8\",\"date_modified\":1795000000},{\"id_terminal\":7,\"terminal_name\":"
                "\"Lorville\",\"commodity_name\":\"Gold\",\"price_sell\":6600,\"status_sell\":2,"
                "\"date_modified\":1795000000}]}";
            auto prices = std::make_shared<SCMiner::UexPrices>();
            std::string why;
            prices->read(list, terminals, 1795000100, why);
            auto vehicles = std::make_shared<std::vector<SCMiner::UexVehicle>>(1);
            (*vehicles)[0].fullName = "MISC Freelancer MAX";
            (*vehicles)[0].scu = 120;
            (*vehicles)[0].boxes = {1, 2, 32};
            P::Places places;
            P::Info allowed = market;
            allowed.access = {"uex"};
            P::Plugin without(market, market.folder / "a.json", &places);
            P::Plugin before(allowed, market.folder / "b.json", &places);
            P::UiState marketState;
            without.start();
            before.start();
            const std::vector<P::UiItem> none = before.draw(marketState);
            places.prices = prices;
            places.pricesAt = 1795000050;
            places.vehicles = vehicles;
            const std::vector<P::UiItem> shut = without.draw(marketState);
            const std::vector<P::UiItem> got = before.draw(marketState);
            const bool reaches = none.size() == 1 && none[0].text == "none 0" && shut.size() == 1 &&
                                 shut[0].text == "no uex" && got.size() == 1 &&
                                 got[0].text == "2 1795000050000 Agricium Lorville Stanton 2400 0 312 4 0 4 "
                                                "1795000000000 MISC Freelancer MAX 120 32";
            if (!reaches) dumpItems("market", {&none, &shut, &got}, before.error());
            allPassed &= check(reaches, "...UEX's prices and vehicles for a plugin with uex access - every line, its "
                                        "stock and boxes, the holds -, nil before Bedrock has them, nothing for others");
        }
        // ...illegal goods: UEX's flag on a price line reaches the plugin, and
        // a card's mark - a word beside its chip - the window; ui.features
        // says marks are drawn
        {
            P::Info marked = info("probe");
            marked.id = "marked";
            marked.access = {"uex"};
            const TempFolder markedFolder("bedrock_selftest_plugin_marked");
            marked.folder = markedFolder.path();
            writeFile(marked.folder / "main.lua", R"LUA(
title = "MARKED"
function draw(ui)
  ui.heading("Goods", {mark = "Illegal"})
  for _, r in ipairs(bedrock.uex.prices().rows) do
    ui.card(r.commodity, r.commodity, {chip = "+1", mark = r.illegal and "Illegal" or nil})
  end
  ui.text(tostring(ui.features and ui.features.mark))
end
)LUA");
            const std::string list =
                "{\"status\":\"ok\",\"data\":[{\"id_terminal\":7,\"terminal_name\":\"Ruin Station\",\"id_commodity\":52,"
                "\"commodity_name\":\"Neon\",\"price_sell\":9000,\"status_sell\":2,\"date_modified\":1795000000},"
                "{\"id_terminal\":7,\"terminal_name\":\"Ruin Station\",\"id_commodity\":14,\"commodity_name\":\"Gold\","
                "\"price_sell\":6600,\"status_sell\":2,\"date_modified\":1795000000}]}";
            const std::string commodities =
                "{\"status\":\"ok\",\"data\":[{\"id\":52,\"name\":\"Neon\",\"is_illegal\":1},"
                "{\"id\":14,\"name\":\"Gold\",\"is_illegal\":0}]}";
            auto prices = std::make_shared<SCMiner::UexPrices>();
            std::string why;
            prices->read(list, "", 1795000100, why, commodities);
            P::Places places;
            places.prices = prices;
            places.pricesAt = 1795000050;
            P::Plugin plugin(marked, marked.folder / "state.json", &places);
            P::UiState markedState;
            const bool started = plugin.start();
            const std::vector<P::UiItem> got = plugin.draw(markedState);
            const bool marks = started && got.size() == 4 && got[1].kind == P::UiItem::Kind::Card &&
                               got[1].text == "Neon" && got[1].mark == "Illegal" && got[1].chip == "+1" &&
                               got[2].text == "Gold" && got[2].mark.empty() && got[3].text == "true";
            if (!marks) dumpItems("marked", {&got}, plugin.error());
            allPassed &= check(marks, "...illegal goods: UEX's flag on a price line reaches a plugin, and a card's mark "
                                      "the window; ui.features names it");
            // ...and a heading's mark, the same word after a heading (the
            // Hauling plugin's Commodity tab)
            const bool headingMark = started && got.size() == 4 && got[0].kind == P::UiItem::Kind::Heading &&
                                     got[0].text == "Goods" && got[0].mark == "Illegal";
            if (!headingMark) dumpItems("heading mark", {&got}, plugin.error());
            allPassed &= check(headingMark, "...a heading's mark reaches the window too");
        }
        // ...and fetched for a plugin only while its page is open: a running
        // plugin with uex access wants them while its page is the main
        // window's, not while none is shown nor another plugin's
        {
            const std::filesystem::path hosted = root / "uexpage", hostedState = root / "uexpagestate";
            writeFile(hosted / "haul" / "plugin.json",
                      "{\"id\":\"haul\",\"name\":\"Haul\",\"version\":\"1\",\"access\":[\"uex\"]}");
            writeFile(hosted / "haul" / "main.lua", "function draw(ui) ui.text(\"haul\") end\n");
            writeFile(hosted / "other" / "plugin.json", "{\"id\":\"other\",\"name\":\"Other\",\"version\":\"1\"}");
            writeFile(hosted / "other" / "main.lua", "function draw(ui) ui.text(\"other\") end\n");
            P::Host host(hosted, hostedState, "2.7.0", keys, true);
            host.load();
            const P::Plugin* haul = host.plugin("haul");
            const P::Plugin* other = host.plugin("other");
            const bool running = haul && haul->running() && other && other->running();
            const bool none = host.wantsUex(""), own = host.wantsUex("haul"), another = host.wantsUex("other");
            if (!(running && !none && own && !another)) {
                std::cout << "    uex wanted: running " << running << ", no page " << none << ", its page " << own
                          << ", another's page " << another << std::endl;
            }
            allPassed &= check(running && !none && own && !another,
                               "...UEX's lists fetched for a plugin only while its page is open: a running plugin with "
                               "uex access wants them with its page shown - not with no plugin's page shown, nor with "
                               "another plugin's");
            // ...and while a phone or tablet shows its page: the plugin the
            // phone's plugin view shows, while a page asks for that view - not
            // the one a page last asked for once it has asked for another
            // view, nor with the phone off (a phone's server on this machine
            // alone; a page that has not asked for three seconds the server
            // forgets as one on another view - not waited for here)
            {
                using SCMiner::MinerGUI;
                using SCMiner::PhoneServer;
                PhoneServer phone;
                const std::string token = PhoneServer::newToken();
                const bool phoneUp = phone.start(token, 0, true) && phone.port() > 0;
                const auto ask = [&](const std::string& view) {
                    PhoneServer::fetchLocal(phone.port(), "/" + token + "/state?view=" + view + "&w=900");
                };
                const auto wantedWith = [&](const std::string& window) {
                    return host.wantsUex(MinerGUI::pluginPagesOpen(window, &phone, phone.plugin()));
                };
                const bool notYet = wantedWith("");
                ask("plugin&p=other");
                const bool onOther = wantedWith(""), pcOwn = wantedWith("haul");
                ask("plugin&p=haul");
                const bool onOwn = wantedWith(""), pcOther = wantedWith("other");
                ask("window");
                const bool onWindow = wantedWith(""), keptLast = phone.plugin() == "haul";
                ask("plugin&p=haul");
                phone.stop();
                const bool phoneOff = wantedWith("");
                const bool noPhone = host.wantsUex(MinerGUI::pluginPagesOpen("haul", nullptr, "haul")) &&
                                     !host.wantsUex(MinerGUI::pluginPagesOpen("other", nullptr, "haul"));
                const bool phoneOk = phoneUp && !notYet && !onOther && pcOwn && onOwn && pcOther && !onWindow &&
                                     keptLast && !phoneOff && noPhone;
                if (!phoneOk) {
                    std::cout << "    uex wanted, phone: up " << phoneUp << ", before it asks " << notYet
                              << ", on another's page " << onOther << " (window on its page " << pcOwn
                              << "), on its page " << onOwn << " (window on another's " << pcOther
                              << "), on another view " << onWindow << " (its plugin kept " << keptLast << "), off "
                              << phoneOff << ", no phone " << noPhone << std::endl;
                }
                allPassed &= check(phoneOk, "...and while a phone or tablet shows its page: wanted while a page asks "
                                            "for the phone's view of it - not before, nor on another plugin's page or "
                                            "another view, nor with the phone off; the window's page as before");
            }
        }
        // ...the player's money and seat, for a plugin with wallet or ship
        // access; nil while the game's stream is not up
        {
            P::Info me = info("probe");
            me.id = "player";
            const TempFolder playerFolder("bedrock_selftest_plugin_player");
            me.folder = playerFolder.path();
            writeFile(me.folder / "main.lua", R"LUA(
title = "PLAYER"
function draw(ui)
  local w, s = bedrock.wallet and bedrock.wallet(), bedrock.ship and bedrock.ship()
  local line = (bedrock.wallet and "w" or "-") .. (bedrock.ship and "s" or "-")
  if w then
    local c = w.session.changes[#w.session.changes]
    line = line .. " " .. w.balance .. " " .. w.updated .. " " .. w.session.from .. " " .. w.session.start .. " " ..
           w.session.total .. " " .. #w.session.changes .. " " .. c.at .. " " .. c.delta .. " " .. c.what .. "/" .. c.kind
  end
  if s then
    line = line .. " " .. s.class .. " " .. s.name .. " " .. tostring(s.pilot) .. " " .. tostring(s.onFoot) .. " " ..
           tostring(s.turret)
  end
  ui.text(line)
end
)LUA");
            P::Places places;
            P::Info both = me, none = me;
            both.access = {"wallet", "ship"};
            P::Plugin shut(none, me.folder / "a.json", &places);
            P::Plugin open(both, me.folder / "b.json", &places);
            P::UiState meState;
            shut.start();
            open.start();
            const std::vector<P::UiItem> before = open.draw(meState);
            auto who = std::make_shared<P::Player>();
            who->walletKnown = true;
            who->balance = 1250000;
            who->updated = 1795000200;
            who->sessionFrom = 1795000000;
            who->sessionStart = 1200000;
            who->changes = {{1795000100, 75000, 1275000, "Contract: Crash the Party", "Contracts"},
                            {1795000150, -25000, 1250000, "Bought FLTR-XL Module", "Mining gear"}};
            who->seatKnown = true;
            who->turret = 1;
            who->shipClass = "ARGO_MOLE";
            who->shipName = "Argo MOLE";
            places.player = who;
            const std::vector<P::UiItem> got = open.draw(meState);
            const std::vector<P::UiItem> other = shut.draw(meState);
            const bool player = before.size() == 1 && before[0].text == "ws" && other.size() == 1 && other[0].text == "--" &&
                                got.size() == 1 &&
                                got[0].text == "ws 1250000 1795000200000 1795000000000 1200000 50000 2 1795000150000 -25000 "
                                               "Bought FLTR-XL Module/Mining gear ARGO_MOLE Argo MOLE false false 2";
            if (!player) dumpItems("player", {&before, &got, &other}, open.error());
            allPassed &= check(player, "...the player's balance, session and changes with what made them, the ship "
                                       "and seat (a MOLE's front turret 2) for a plugin with wallet and ship access, nil "
                                       "before the game tells them, nothing for others");
        }
        // ...and stops alone: a loop that never ends, memory without end,
        // an error; saved state read again on the next start
        P::Plugin again(info("probe"), root / "state" / "probe.json");
        again.start();
        const bool reloaded = texts(again.draw(state)).find("saved 1|") != std::string::npos;
        const auto t0 = std::chrono::steady_clock::now();
        again.logLine("TheCollector LOOP", false);
        const double loopMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        const bool looped = !again.running() && again.error().find("took too long") != std::string::npos && loopMs < 2000 &&
                            again.draw(state).empty();
        P::Plugin hog(info("probe"), root / "state" / "probe.json");
        hog.start();
        hog.logLine("TheCollector HOG", false);
        const bool hogged = !hog.running() && hog.error().find("64 MB") != std::string::npos;
        P::Plugin failing(info("probe"), root / "state" / "probe.json");
        failing.start();
        failing.logLine("TheCollector FAIL", false);
        const bool failed = !failing.running() && failing.error().find("on purpose") != std::string::npos;
        P::Plugin loose(info("loose"), root / "state" / "loose.json");
        const bool refused = !loose.start() && loose.error().rfind("NOT SIGNED", 0) == 0;
        allPassed &= check(reloaded && looped && hogged && failed && refused,
                           "a plugin stops alone: after " + std::to_string(static_cast<int>(loopMs)) +
                               " ms of a loop, past 64 MB, at an error - and one not signed does not start");
        std::filesystem::remove_all(root, ec);

        // ---- what the server offers, and packages ----
        {
            std::vector<P::Offer> offers;
            std::string why;
            const bool read = P::readIndex(
                R"({"plugins":[{"id":"wikelo","name":"Wikelo","version":"1.0.0","bedrock":"2.8.0","description":"d",)"
                R"("url":"wikelo-1.0.0.bplugin"},{"id":"Bad Id","version":"1","url":"x"},{"id":"nourl","version":"1"}]})",
                offers, why);
            const std::string index = "https://the-forsaken.org/bedrock/plugins/index.json";
            allPassed &= check(read && offers.size() == 1 && offers[0].id == "wikelo" && offers[0].needs == "2.8.0" &&
                                   P::packageUrl(index, offers[0].url) ==
                                       "https://the-forsaken.org/bedrock/plugins/wikelo-1.0.0.bplugin" &&
                                   P::packageUrl(index, "https://example.org/p.bplugin") == "https://example.org/p.bplugin" &&
                                   P::packageUrl(index, "http://example.org/p.bplugin").empty() &&
                                   P::packageUrl(index, "/p.bplugin").empty() &&
                                   P::indexUrlBeside("https://the-forsaken.org/bedrock/bedrock-latest.txt") == index &&
                                   P::indexUrlBeside("").empty() && !P::readIndex("{\"plugins\": 5}", offers, why),
                               "the server's list of plugins: plain ids with a version and a package, the package "
                               "beside the list or at an https address of its own");
            allPassed &= check(P::updateOffered("1.0.1", "1.0.2", "", "3.0.5") &&
                                   P::updateOffered("1.9", "1.10", "3.0", "3.0.5") &&
                                   !P::updateOffered("1.0.2", "1.0.2", "", "3.0.5") &&
                                   !P::updateOffered("1.1.0", "1.0.2", "", "3.0.5") &&
                                   !P::updateOffered("1.0.1", "1.0.2", "3.1", "3.0.5") &&
                                   !P::updateOffered("1.0.1", "", "", "3.0.5"),
                               "an update of a plugin: a newer version on the server that this Bedrock runs - not the same "
                               "or an older one, nor one that needs a newer Bedrock");
        }
        {
            const std::filesystem::path src = root / "src" / "probe2";
            writeFile(src / "plugin.json", "{\"id\":\"probe2\",\"name\":\"Probe two\",\"version\":\"1.0\"}");
            writeFile(src / "main.lua",
                      "title = \"PROBE\\226\\128\\148TWO\"\nfunction draw(ui) ui.text(\"x\\ty\\r\\n\") end\n");
            writeFile(src / "data" / "things.json", "{\"a\": \"\\u00e9\\u00df\"}\r\n");
            std::string why;
            const std::string package = P::pack(src, seed, why);
            const std::filesystem::path installed = root / "installed";
            std::string id;
            const bool in = !package.empty() && P::unpack(package, installed, keys, false, id, why);
            const std::string a = readFile(src / "main.lua");
            const std::string b = readFile(installed / "probe2" / "main.lua");
            const std::vector<P::Info> there = P::discover(installed, keys, false, "2.7.0");
            // ...a second time, a new version over the old one
            writeFile(src / "plugin.json", "{\"id\":\"probe2\",\"name\":\"Probe two\",\"version\":\"1.1\"}");
            const std::string newer = P::pack(src, seed, why);
            const bool over = P::unpack(newer, installed, keys, false, id, why);
            const std::vector<P::Info> after = P::discover(installed, keys, false, "2.7.0");
            int leftOver = 0;
            for (const auto& e : std::filesystem::directory_iterator(installed, ec)) leftOver += e.path().filename().string()[0] == '.';
            // ...and what does not go in
            std::string tampered = newer;
            const size_t at = tampered.find("PROBE");
            if (at != std::string::npos) tampered[at] = 'Q';
            std::string bad1, bad2, bad3, bad4;
            const bool notTampered = !P::unpack(tampered, root / "t1", keys, false, id, bad1);
            const bool notOther = !P::unpack(newer, root / "t2", {P::publicKeyOf(otherSeed)}, false, id, bad2);
            std::string sneaky = newer;
            const size_t name = sneaky.find("\"data/things.json\"");
            if (name != std::string::npos) sneaky.replace(name, 18, "\"../evil.json\"");
            const bool notOutside = !P::unpack(sneaky, root / "t3", keys, true, id, bad3) &&
                                    !std::filesystem::exists(root / "evil.json");
            writeFile(src / "tool.exe", "MZ");
            const bool notPacked = P::pack(src, seed, bad4).empty();
            allPassed &= check(in && id == "probe2" && a == b && there.size() == 1 && there[0].trusted &&
                                   there[0].problem.empty() && over && after.size() == 1 && after[0].version == "1.1" &&
                                   after[0].trusted && leftOver == 0 && notTampered && notOther && notOutside && notPacked,
                               "a package: packed and signed, unpacked byte for byte and replacing the version before; "
                               "one changed, signed by another key, reaching out of its folder or holding a program "
                               "does not go in (" + bad1 + "; " + bad2 + "; " + bad3 + "; " + bad4 + ")");
        }
        {
            // the older logs once, oldest first, and the live log's lines
            // held back until they are read
            const std::filesystem::path game = root / "game", plugins = root / "hosted", state = root / "hoststate";
            writeFile(game / "logbackups" / "a.log",
                      "<2026-10-01T10:00:00.000Z> MARK A1\n<2026-10-01T10:00:01.000Z> other\n"
                      "<2026-10-01T10:00:02.000Z> MARK A2\r\n");
            writeFile(game / "logbackups" / "b.log", "<2026-10-02T10:00:00.000Z> MARK B1\n  MARK notaline\n");
            const auto now = std::filesystem::file_time_type::clock::now();
            std::filesystem::last_write_time(game / "logbackups" / "a.log", now - std::chrono::hours(48), ec);
            std::filesystem::last_write_time(game / "logbackups" / "b.log", now - std::chrono::hours(24), ec);
            writeFile(plugins / "rec" / "plugin.json", "{\"id\":\"rec\",\"name\":\"Rec\",\"version\":\"1\"}");
            writeFile(plugins / "rec" / "main.lua",
                      "local got = {}\n"
                      "bedrock.watch('MARK', function(line, old) got[#got + 1] = (old and 'o:' or 'l:') .. line:match('MARK (%w+)') ..\n"
                      "  ':' .. tostring(bedrock.time(line) % 60000) end, true)\n"
                      "function draw(ui) ui.text(table.concat(got, ',')) end\n");
            auto seen = [&](P::Host& host) {
                P::UiState st;
                const auto items = host.draw("rec", st);
                return items.empty() ? std::string("?") : items[0].text;
            };
            std::string first, second, third;
            int all = 0;
            {
                P::Host host(plugins, state, "2.7.0", keys, true);
                host.setGameFolder(game);
                host.load();
                host.liveLine("<2026-10-03T10:00:00.000Z> MARK L1");
                host.readingHistory("rec", nullptr, &all);
                for (int i = 0; i < 10 && host.readingHistory("rec"); i++) host.tick(50);
                first = seen(host);
            }
            {
                // started again: what was read stays read; a new backup is read
                writeFile(game / "logbackups" / "c.log", "<2026-10-04T10:00:00.000Z> MARK C1\n");
                P::Host host(plugins, state, "2.7.0", keys, true);
                host.setGameFolder(game);
                host.load();
                for (int i = 0; i < 10 && host.readingHistory("rec"); i++) host.tick(50);
                host.liveLine("<2026-10-04T11:00:00.000Z> MARK L2");
                second = seen(host);
                std::string why;
                const bool gone = host.remove("rec", why) && host.found().empty() && !std::filesystem::exists(plugins / "rec");
                third = gone ? "gone" : why;
            }
            allPassed &= check(all == 2 && first == "o:A1:0,o:A2:2000,o:B1:0,l:L1:0" && second == "o:C1:0,l:L2:0" &&
                                   third == "gone",
                               "the older logs are read once, oldest first and before the live log's lines; a plugin "
                               "started again reads the backups new since; a plugin removed is gone (" + first + " / " +
                                   second + ")");
        }
        {
            // The blueprint library reads them the same way: every backup
            // once, and when started again only the ones new since
            const std::filesystem::path live = root / "bp" / "LIVE";
            writeFile(live / "Game.log", "");
            writeFile(live / "logbackups" / "a.log", "<2026-10-01T10:00:00.000Z> other\n");
            writeFile(live / "logbackups" / "b.log", "<2026-10-02T10:00:00.000Z> other\n");
            const auto now = std::filesystem::file_time_type::clock::now();
            std::filesystem::last_write_time(live / "logbackups" / "a.log", now - std::chrono::hours(48), ec);
            std::filesystem::last_write_time(live / "logbackups" / "b.log", now - std::chrono::hours(24), ec);
            SCMiner::AppPaths::useDataFolder(root / "bpdata");
            auto readNow = [&]() {
                SCMiner::BlueprintLibrary lib;
                lib.load();
                lib.setGameLog(live / "Game.log");
                for (int i = 0; i < 10 && lib.historyPending(); i++) lib.poll();
                return lib.historyRead();
            };
            const int fresh = readNow();
            writeFile(live / "logbackups" / "c.log", "<2026-10-04T10:00:00.000Z> other\n");
            const int again = readNow();
            SCMiner::AppPaths::useDataFolder({});
            allPassed &= check(fresh == 2 && again == 1,
                               "the blueprint library reads the older logs once, and started again only the ones new "
                               "since (" + std::to_string(fresh) + ", then " + std::to_string(again) + " read)");
        }
    }
}

}  // namespace selftest_detail
