# Narrow English texts that reach the screen - the count behind NOTES.md R2.9

What this is: every narrow literal (std::string, const char*) of the app that is drawn, counted before task 9
changed anything, with the place it is made, the place it is made wide and what else uses it. NOTES.md R2.9
sums it up; this file is the proof of its numbers.

- 379 places, and 6 plain-text bodies the phone server sends: (a) 231, (b) 66, (c) 33, (d) 49.
- The rule of the count: a place is one narrow literal in the code that holds a letter and is drawn, whole
  or as a piece of a text that is put together ("Line " + n + " is not a note heading" is two places; the
  same words written at two lines are two). Not counted: a literal of signs only (")", ": ", " - "), a
  name the code only looks up or compares (a JSON key, UEX's answer codes), a time format. Literals the
  compiler joins are one; the phone's page is one long literal, and each of its 10 texts is a place. Each
  row below names its literals by file and line, and its count is the number of them.
- Task 9 (99d2b3b) marked 55 of them `TR_NOOP("...")`: 43 different texts, 40 new rows of the catalogue
  (`git grep -o 'TR_NOOP("[^"]*")' HEAD -- src include | grep -v GuiInternal.h | wc -l` = 55;
  `git grep -oh 'TR_NOOP("[^"]*")' HEAD -- src include | grep -v '\.\.\.' | sort -u | wc -l` = 43; the
  catalogue went from 1956 to 1996 texts because "Extraction power", "Laser power" and "Refinery" were in it
  already as wide texts). Of kind (a) 12 are marked and 219 are not; of kind (b) 43 are marked and 23 are not;
  of kinds (c) and (d) none is marked. The last section says which.
- Line numbers: those of commit 8f1b8dc, with these exceptions, which are the lines of 99d2b3b^ (the tree
  just before task 9): `toW` at GuiInternal.cpp:68 (8f1b8dc: 65), SettingsService.cpp:37, :74 and :123,
  SettingsWindow.cpp:435. SettingsWindow.cpp:1050, 1161, 1178, 1423, 682, 694 and 716 are 8f1b8dc's lines;
  in 99d2b3b^ and after they are 1059, 1204, 1221, 1466, 691, 703 and 725. No file in which a text is MADE
  differs between the two commits (`git diff --stat 8f1b8dc 99d2b3b^ -- src include`). Function names are
  given so that a line that moved can be found again: `git show 99d2b3b^:<file> | grep -n "<function>"`.
- How to count a row again: `git show 99d2b3b^:src/Datarunner.cpp | sed -n 579,626p` shows whyNotSend's 15
  literals, and so on for each row: the lines a row names, at 99d2b3b^, hold as many such literals as the
  row says (kind (a): 231 in its 29 rows and 22 files).

The column "smallest change" of the last table is what was seen before task 9; what was built is in NOTES.md
R2.9 (`TR_NOOP("...")` where a text is made, `shownW()` where it is drawn).

## 0. How narrow text becomes wide

| helper | where | use |
|---|---|---|
| `toW(const std::string&)` | src/gui/GuiInternal.cpp:68 (decl GuiInternal.h:139) | UTF-8 -> wide (`MultiByteToWideChar(CP_UTF8)`, byte-wise fallback). **The one path**: `git grep -o "toW(" 99d2b3b^ -- src/gui | wc -l` = 382, its definition and declaration among them |
| `Chars::toWide(u32)` | include/TextField.h:30 | typed field text only (search boxes, crew form) - no literals |
| `wide()` | src/Https.cpp:32 | WinHTTP URLs/paths only |
| `MinerGUI::fromW` | src/gui/NotesWindow.cpp:42 | wide -> UTF-8 (useful for `fromW(tr(L"..."))`) |
| `MessageBoxA`, `TextOutA` | Application.cpp:350, OverlayWindow.cpp:38 | narrow Win32 drawing, no conversion |
| phone page | PhoneServer.cpp:666 `page()` | narrow HTML/JS served to the phone as is |

`tr()` (src/Lang.cpp:95) is a content lookup, so `tr(toW(s).c_str())` works on a dynamic string, BUT: it returns
its argument when there is no line (copy into a `std::wstring` at once - the temporary dies), the catalogue
(scripts/i18n/catalogue.py) only learns keys from `tr(L"")`/`TR_NOOP("")` literals, and pseudo mode
(`Lang::pseudo`) would wrap whatever passes - so only sinks that carry app text, not ore/place/ship names.

Legend for column "use": **C** compared/parsed, **K** map key, **W** written to a file, **N** sent to a network
service, **P** handed to plugins (Lua), **L** std::cout/cerr only (fine), **-** nothing but drawing.
"where made?" = may it be translated where the literal is made: yes / NO (because of C/K/W/N/P).

## (a) Status / error message strings shown in a GUI line (231 literal sites)

| literals (file:line) | function | reaches screen via (toW site) | use | where made? |
|---|---|---|---|---|
| LauncherStart.cpp:148,162 "Windows did not let Bedrock change its startup list"; :156 "Bedrock could not find its own exe"; :225 "Only on Windows" (4) | `LauncherStart::setOn` | SettingsService.cpp:37 -> `setLauncherStart` (SettingsWindow.cpp:435) -> NewsWindow.cpp:930 `paint...state()`, SettingsWindow.cpp:1050 | L | yes |
| GameTelemetry.cpp:136 "Star Citizen is running", :142 "no settings file", :148 "not the game's settings file" (3) | `GameTelemetry::apply` | SettingsService.cpp:123 `c.name + ": " + why` -> telemetryNote_ (:74) -> NewsWindow.cpp:906, SettingsWindow.cpp:1161 ("Not changed - "+) | L | yes (but composed with channel name) |
| GameFiles.cpp:787 " is none of the game's settings files", :797 "could not write ", :810 same+" - ", :1200 (=787), :1208 "cannot make ", :1237 "cannot write into ", :1248 "cannot name the backup " (7) | `GameFiles::write`, `GameFiles::writeBackup` | same path as GameTelemetry (apply calls them) | L | yes, composed with paths |
| GameTexts.cpp:196 "No Data.p4k in ", :460 "Game text unreadable: ", :467/468 "No known contracts in this game text"/"No component class and grade in this game text", :495/562 "Another language file is installed - Left untouched", :504 "Game language is " and " - Marks are English only" (two pieces), :516 "Cannot write to ", :525 "Cannot place the file: ", :535 "Written, but g_language = english could not be set in user.cfg", :540 "Active in game from next start (written ", :561 "Cannot remove the file: ", :563 "Game shows its own texts", :564 "Removed - Game shows its own texts from next start" (15) | `baseText`, `GameTexts::build/write/remove` | GameLogFeed.cpp:408,424,442 -> gameTextsNote_ -> BlueprintsList.cpp:138, SettingsWindow.cpp:1178 | L | yes |
| GameLogFeed.cpp:414 "Awaiting game folder", "Writing..." (2) | `Application::gameTextsChosen` | same as above | L | yes |
| GameLogFeed.cpp:495 "No Game.log found - Tick manually, or set gamelog=<path> in region_config.txt", :497 "Reading old game logs, " and " so far" (two pieces), :499 "From game log (", :506 " lines kept in blueprint_log_backup.txt", :511 " from contracts without payout" (6) | `Application::pushLibrary` | `setOwnedBlueprints` (BlueprintsWindow.cpp:521) ownedNote_ -> BlueprintsList.cpp:149 `craftSubtitle(...toW(ownedNote_))` | - | yes (composed with counts) |
| Updater.cpp:209 "Invalid version file", :244 "Checksum mismatch - Nothing was unpacked", :258 "Cannot write to ", :324 "Not running as an AppImage - New package saved to ", :332 "Cannot write next to ", :340 "Cannot replace ", :348 "New version did not start - Installed at " (7) | `Updater::checkInBackground/downloadInBackground/apply` | `couldNotSay()` -> GameLogFeed.cpp:378 `setUpdateStatus` -> updateNote_ -> WindowFrame.cpp:1031 ("Update: "+) | - | yes |
| Https.cpp (Win) :82 "Only https is accepted: ", :94 "Invalid URL", :103 "No network session", :112/:173 "Server unreachable", :146 "Response too large", :178 "Server responded "+N, :189 "Empty server response", :212 "Request too large", :228 "Server unreachable"; (Linux) :268, :280, :287, :289, :293, :319, :341 same words (17 sites; 8 wordings, and on Linux "Server unreachable: " ends with a colon) | `openRequest`/`fetch`/`exchange` | the `why` of every httpsGet/postJson: Updater, UEX notes, plugin list/install, (Crews, Feedback answers) -> all sinks of this table | **C**: UexService.cpp:68 `why != "Server responded 401/403"` | **NO** |
| MiniJson.cpp:40 "not JSON", :41 " at byte ", :46 "more after the value, at byte " (3) | `parseJson` | inside UEX/plugin whys ("Price list unreadable: "+why ...) | - | yes |
| UexPrices.cpp:49 "Response without status", :59 "UEX responded: " and "nothing" (the word shown for an answer that names no status), :67 "Response contained no data", :89 "Price list unreadable: ", :177 "Price list empty" (6) | `rowsOf`, `UexPrices::read` | UexService.cpp:122 -> uexNote_ (:149) -> `setUexPrices` -> OreFinderPaint.cpp:572 "Prices could not be loaded from uexcorp.space (" | L | yes |
| WhereToBuy.cpp:152 "Shop list unreadable: ", :157 "Response without status"/"UEX responded: ", :162 "Response contained no data" (4); UexService.cpp:363 "none kept", "UEX sent nothing" (2); UexService.cpp:186 "UEX responded: " and "nothing" (2) | `UexShops::read`, `loadUexShops`, `uexListCached` | uexShopsNote_ (:397) -> `setGearShops` -> GearPage.cpp:290 "UEX unreachable: "+ | L | yes |
| UexMarket.cpp:60 "Marketplace items: ", :65 "Item list empty", :75 "Marketplace has no items", :91 "Listings: " (4); UexService.cpp:235 "Marketplace items: ", :244 "No " and " on the marketplace" (3) | `readItems`, `readListings`, `loadUexMarket` | :308 `setUexMarket` -> OreFinderWindow.cpp:1017 "Listings could not be loaded from uexcorp.space (" | - | yes |
| UexService.cpp:553 "UEX did not accept this key"/"Datarunner off", :567 "This build has no UEX app token", :579 "Not sent (", :607 "Refinery job at ", :609 ": Not reported (", :610 "Method unknown to UEX: ", :611 "Not listed on UEX: ", :612 "Job not read completely", :621 "This build has no UEX app token - Reporting unavailable", :635 ": Not sent (", :639 ": Accepted by UEX" (12) | `serviceUexReports` | uexReportNote_ -> `account.note` (:652) -> UexCard.cpp:278; sent.note -> shot->note (DatarunnerService.cpp:771) -> DatarunnerPage.cpp:1130/1132 | **W**: `keepRefineryNotes` (UexService.cpp:534,614 -> RefineryService.cpp:273 writes a notes file) | **NO** |
| UexService.cpp:675 "Not a UEX secret key. It must be 40 letters and digits.", :677 "The key could not be saved on this PC.", :683 "Key saved", :694 "Key removed, reporting off", :697/:748 "Paste your UEX secret key first", :701 "Reporting on", :709 "Reporting off"/"Account connected, reporting off", :753 "Datarunner on", :758 "Datarunner off" (11) | `uexAccountAction` | uexReportNote_ -> UexCard.cpp:278 | - (same variable is W at :614 only after :609) | yes |
| UexReports.cpp:332,333,336-339,343-350,352,354-356,360 "UEX responded: ",362 "UEX error ",363 (21 `verdict` sentences, e.g. "UEX rejected the key", "Already reported in the last 5 minutes"); :90 "Terminal list: ", :94 "Commodity list: ", :98 "Refining methods: ", :105 "UEX list without rows", :145 "UEX lists contain no terminals or commodities", :190 "No UEX refinery at ", :191 " refineries at " and " - Ambiguous" (29) | `verdict`, `UexDirectory::read/refineryTerminal` | sent.said -> sent.note (UexService.cpp:585,639) / why (:610) -> UexCard.cpp:278, DatarunnerPage.cpp:1130,1132 | **W** (keepRefineryNotes); said only tested `.empty()` in `Datarunner::answerOf` (Datarunner.cpp:726) | **NO** |
| Datarunner.cpp:580 "Sending - Waiting for UEX", :583 "Sent - This picture's report is on UEX", :584 "Picture older than 30 days - ...", :585 "Game version not known - ...", :586 "Terminal not known - ...", :587 "List not known - ...", :589 "Nothing to send - ...", :596 "A row", :597 " shows a price per unit - ...", :616 "Values missing - ...", :618 " value"/" values", :619 " to check - Compare with the picture, then click Confirm", :623 "Reported less than 5 minutes ago - Send in " and " min" (15) | `Datarunner::whyNotSend` | DatarunnerService.cpp:505 -> state.blocked -> DatarunnerPage.cpp:1159 | only `.empty()` tests (DatarunnerService.cpp:563, Datarunner.cpp:572,717) | yes |
| DatarunnerService.cpp:504 "Waiting for UEX's lists - The picture is checked once they are in", :507 "Game version not known yet - Waiting for UEX" (2) | `pushDatarunner` | DatarunnerPage.cpp:1159 | - | yes |
| DatarunnerService.cpp:83 "Screenshot ", :84 "The picture is black, nothing to read"/"No commodity terminal found", :759 "Sent to UEX", :760 " row"/" rows" (6) | `watchScreenshots`, `datarunnerAnswered` | datarunnerNote_ -> state.note (:520) -> WindowFrame.cpp:1038 | **C**: :757 `datarunnerNote_.rfind("Sent to UEX", 0)` | **NO** (at least :759) |
| DatarunnerService.cpp:771 "Not sent" (1) | `datarunnerAnswered` | shot->note -> DatarunnerPage.cpp:1132 | - | yes |
| PhoneServer.cpp:176 "Address has no token", :177 "Windows network sockets unavailable", :179 "No socket available", :198 "No free port", :199-200 "Ports ", " to " and " all in use" (three pieces), :204 "Cannot listen on the port" (8) | `PhoneServer::start` (`fail` -> error_ :173) | PhoneView.cpp:70 phoneError_ -> SettingsWindow.cpp:1423 "Could not start: " | - | yes |
| PluginService.cpp:160 "No plugin server in this build", :163/:170 "Checking for plugins...", :265 "Plugin list not available - ", :192 "Could not remove it - ", :277 "Not installed - " (6) | `pluginAction`, `servicePlugins` | `setPlugins(list, note)` (:128) -> pluginServerNote_ (PluginsPage.cpp:116) -> UiItem text (:313) -> PluginsPage.cpp toW(it.text) :575/:729 | L | yes |
| PluginHost.cpp:81,124,129,136,141(x2),153,164,172,178,183,199,200,201,210,220,318,327 (18; e.g. "not a Bedrock plugin", "bigger than 16 MB", "no such plugin") | `readIndex`, `pack`/install, `Host::remove` | appended to the PluginService notes above | L | yes |
| Plugins.cpp:457 "BROKEN - plugin.json missing or wrong", :483/:484 "NOT SIGNED - Install it again"/"FILES CHANGED - Install it again", :486 "NEEDS BEDROCK " and " - Update Bedrock to run it" (5) | `discover` | info.problem -> PluginService.cpp:101 e.problem -> PluginsPage.cpp:224 (chip = text before " - "), :241 (text after it); PluginService.cpp:77 | **C/parsed**: split at `" - "` (PluginsPage.cpp:224,241) | yes only if " - " is kept; safer at drawing |
| Plugins.cpp:1442 "an error", :1447 "used more than " and " MB of memory", :1465 "no memory for it" (4); not counted: :167, :231, :248 (toJson refusals, reach screen only inside an uncaught Lua error) | `Plugin::call`, `Plugin::start` | error_ -> e.error -> PluginsPage.cpp:244 ("Stopped by an error - "), :873 ("STOPPED - "), PluginService.cpp:77 | L | yes |
| NoteBook.cpp:443 "Not a Bedrock notes file - First line should read ", :457 "Line " and " is not a note heading", :469 "Line " and " has no note length", :473 "File incomplete: ends inside \"", :487 "No notes in the file" (7) | `NoteBook::readBundle` | DataFiles.cpp:141 `importNotesFrom` (+" - Nothing was imported") | - | yes |
| NoteBook.cpp:100 "Cannot create the notes folder: ", :164 "Cannot create the folder", :185/:524 "Cannot write the note" (4) | `load`, `addFolder`, `addNote`, `writeBody` | `lastError()` -> DataFiles.cpp:160 (only after an import; other error_ sets at :206,:223,:246,:275,:293,:373,:382,:585 are never drawn) | - | yes |
| DataBackup.cpp:134/:140 "Not a Bedrock backup - First line should read ", :158 "Invalid backup: a section heading names no file", :170 "Invalid backup: \"" and "\" has no length" (two pieces), :175 "Backup incomplete: ends inside \"", :187 "Backup is empty", :201 "Invalid backup path: \"", :210 "Backup contains nothing to restore", :234 "Cannot create ", :267 "Cannot write to " (11) | `DataBackup::read`, `restore` | DataFiles.cpp:362,367 (+" - Nothing was changed") | - | yes |
| DataBackup.cpp:342 "No folder for Blackbox backups", :351 "Cannot read ", :359/:379 "Cannot write to " (4) | `restoreBlackbox` | DataFiles.cpp:419 | - (:375 text goes to GameFiles::log = **W**, not drawn) | yes |
| MiningAdvice.h:630-631 "NEAR END OF LASER RANGE - Move closer to deposit" (one text: two literals the compiler joins), :633 "OUT OF RANGE - Laser cannot reach deposit", :681 "NO GADGET CAN HELP BREAK DEPOSIT - More laser power is required" (3) | `advise` (header-only) | RockView.cpp:1236 `out.line = toW(advice.because)` (only when no gadget). Not drawn: :565-585 and the snprintf texts :674-676, :690-692 (a gadget is set then, the line is composed wide) | - | yes |

Sum (a): 4+3+7+15+2+6+7+17+3+6+8+7+12+11+29+15+2+6+1+8+6+18+5+4+7+4+11+4+3 = **231** sites (Https alone 17).

## (b) Category / label tables (66 sites)

| literals | where | drawn at | use | where made? |
|---|---|---|---|---|
| Wallet kinds: "Not known" :264, "Contracts" :266, "Insurance claims" :267, "Refinery" :268, "Items" :269/:301, "Commodities" :271, "Mining gear" :279/:282/:285, "Ammunition" :295, "Medical" :296, "Weapons" :298, "Armor" :300 (14 sites, 11 distinct) | WalletLog.cpp `walletKindOf` | WalletPage.cpp:584 (`side` lambda, Summary EARNED/SPENT) | **K** WalletPage.cpp:351 map key; **C** WalletPage.cpp:586 `== "Not known"`; **P** WalletService.cpp:184 -> Plugins.cpp:938 field "kind" | **NO** |
| Rarity: "Legendary","Epic","Rare","Uncommon","Common" (+"-") include/MiningData.h:93-97 (5) | `rarityName` | ScanPage.cpp:700,762,1116; Overlay.cpp:1119; OreFinderPaint.cpp:197; SettingsWindow.cpp:682,694,716 | L (SignatureAnalyzer.cpp:589 console) | yes |
| Refinery workload: "light","moderate","heavy","extreme" RefineryTerminal.cpp:771 (4) | `refineryWorkloadName` | RefineryWindow.cpp:1202 | **N** RefineryShare.cpp:27 (JSON to service); **C** RefineryShare.cpp:60 | **NO** |
| Ore Finder group headings: "PLANETS","MOONS","ASTEROID FIELDS","CAVES","EVENTS","OTHER" include/OrePlaces.h:36 (6) | `placeKindHeading` | OreFinderPaint.cpp:236 (then `towupper`) | C internally: OrePlaces.h:76 `groups.back().kind != kind` | at drawing (safer) |
| Gear effect names: "Instability","Resistance","Optimal charge window","Optimal charge rate","Useful ore clustering" MiningAdvice.h:1052-1056; laser :1119-1123 (+"Inert material"); module :1130-1138 (+"Laser power","Extraction power","Shatter damage","Catastrophic charge rate") (19 sites, 10 distinct) | `gadgetEffects`, `laserEffects`, `moduleEffects` (GearEffect.what) | LoadoutCard.cpp:17 (`moduleListWords`), GearPage.cpp:506 | also typed-filter text (LoadoutCard.cpp `moduleSearchText`) - harmless | yes |
| Terminal stock words "OUT OF STOCK" ... "MAX INVENTORY" CommodityTerminal.cpp:553-560 (7) | `commodityLevelWords` | DatarunnerPage.cpp:688 (menu), :1328 | **W** into the Datarunner report text (Datarunner.cpp:660); they are the game terminal's own English words (read off its screen) | **NO** (and arguably game text) |
| Signature kinds "ROC Deposit","FPS Minable","Salvage" include/MiningData.h:195-197 (3) | `SPECIAL_SIGNATURES` | as scan result names: ScanPage.cpp:718, Overlay.cpp:1088, chips ScanPage.cpp:172 | **C** ScanPage.cpp:1213,1221, Wanted.cpp:155; **W** looking-for file (ScanPage.cpp:1180ff) | **NO** |
| Ore Finder ground groups "ROC deposits"/"Hand minables": BlueprintsWindow.cpp:593,602; OreFinderWindow.cpp:321 (x2); OreFinderPaint.cpp:217,221 (`oreRow`), :867 (x2, `toW("...")` directly) (8 making sites) | plannerMineral_ / gemMenu_ values | OreFinderPaint.cpp:163 (`oreRow` toW(name)), :392, :867, :972, :1023, :1099 | **C** ~15 places (OreFinderPaint.cpp:218,222,327,328; OreFinderWindow.cpp:370,371,468,766,767,844,846; ScanPage.cpp:1135-1136 `watchName`) | **NO** |

## (c) Units / pieces joined into a composed line (33 sites)

| literals | where | drawn at | use | where made? |
|---|---|---|---|---|
| Wallet "what": :161 "Sold "/"Bought ", :167 " each", :173 " each", :189 "Refinery order", :199 "Insurance claim", :216 "Contract completed", :233 "Contract: ", :248 "Sold "/"Bought "/" SCU "/"cargo", :258 "Refinery order" (13 sites, 9 distinct) | WalletLog.cpp `purchase`, `line`, `eventOf` (x2) -> `whatMade` | WalletService.cpp:144 -> `Wallet::label` -> WalletPage.cpp:530 `toW(c->what)` | **W** Wallet.cpp:96 ("L <at> <what>" in the wallet file); **C** WalletLog.cpp:232, walletKindOf prefixes :266-271, WalletService.cpp:127 `== "Insurance claim"`; **P** Plugins.cpp:937 "what" | **NO** |
| Crews.cpp:404 " min", :405 " h"/" min", :411 "just now", :412 " ago", :416 "ended", :417 "ends in " (7) | `hoursAndMinutes`, `agoWords`, `endsWords` | CommunityPage.cpp:513 ("min ago"), :459 | - (posts carry `ends`/`posted` numbers, Crews.cpp:259-266) | yes |
| WhereToBuy.cpp:268 "%.1f Gm", :284 " more" (2) | `gigametres`, `shopLine` | GearPage.cpp:385,402,428; ScanPage.cpp:518; OreFinderWindow.cpp:640 | - | yes |
| MiningAdvice.h:830 " while ", :831 " and ", :832 " run"/" runs", :833 " s" (5) | `whileRuns` | LoadoutCard.cpp:396 (`runs`, :392), RockView.cpp:1108,1142 (into a wide swprintf) | - | yes |
| Feedback.cpp:213 "Sent with it: Bedrock ", :215 "Star Citizen ", :216 "Installation number", :217 "Debug folder" (4) | `Feedback::sentWith` | FeedbackPage.cpp:458,460 | - (the POST body is built apart, Feedback.cpp:100-108) | yes |
| GameLogFeed.cpp:207 " - Open space", :211 " (set manually)" (2) | `Application::applyGameState` | `setPlace` -> toW at ScanPage.cpp:1201 -> placeLine_ drawn ScanPage.cpp:82, MissionsDatabase.cpp:127, GrindPlanner.cpp:69 | **N**: :210 `crewPlace_ = line` (with " - Open space") -> CommunityService.cpp:47 -> crew post JSON (Crews.cpp:263) | **NO** for :207; :211 yes |

## (d) Anything else (49 sites + 6 HTTP bodies)

| literals | where | drawn at | use | where made? |
|---|---|---|---|---|
| Built-in Plugins page UI: PluginsPage.cpp:173 "Plugins", :179 " installed"/"None installed", :180 " available", :210 "INSTALLED", :227 "STOPPED", :230 "READING LOGS", :233 "UPDATE ", :236 "RUNNING", :244 "Stopped by an error - ", :249 "Reading older game logs"/" of ", :262 "Update to ", :263 "Open", :264/:298 "Installing...", :265 "Start again", :267 "Show", :269 "Click again to remove"/"Remove", :275 "No plugins installed", :277 "AVAILABLE", :290 "NEEDS BEDROCK ", :302 "Install", :305 "Update Bedrock to install it", :315 "No other plugins available", :320 "Check again" (27); PluginService.cpp:77 "STOPPED - ", :83 "Start again" (2) | `MinerGUI::refreshPluginView` (PluginsPage.cpp), `Application::pluginView` | PluginsPage.cpp toW(it.text/chip/options[k]) :408-:729, title/subtitle :831,:834, WindowFrame.cpp:819,824 | - (ids, kinds are separate fields; :696 compares `kind`, not the label) | yes (`fromW(tr(L"..."))`) |
| Phone page (PhoneServer.cpp `page()`): :706 "Overlay","Window","Wallet" buttons, :707 "Full screen" (title + aria-label), :709 "Connecting to Bedrock&hellip;", :745 "This address no longer works. Scan the new code in Bedrock's settings.", :749 "Connecting to Bedrock…", :751 "Bedrock is not responding. Check that it is running and that this device is on the same network.", :824 "Tap here to keep the screen on." (10 occurrences, 8 distinct) | raw HTML/JS literal | the phone's browser (never widened) | data-view values ("overlay"...) are keys, the labels are not | yes, but the page is one constant: needs building per language |
| Plain-text HTTP bodies PhoneServer.cpp:272 "Request too long.", :311 "Invalid request.", :320 "Not that way.", :394 "No image yet.", :413 "View only.", :437 "Not found." (6, seen only on a bad request) | `PhoneServer` serve loop | browser | - | low value |
| Default note/folder names: NoteBook.cpp:133 "Mining", :134 "Crafting", :54 " note", :56 "Untitled", :377 "Restored", :496 "Imported"; NotesWindow.cpp:229 "Notes", :239 "New Note " (8) | `NoteBook::load/sanitise/restore/importNotes`, `MinerGUI::startTypedNote` | as folder/note names NotesWindow.cpp:453,479,576,636 | **W**: they become directory/file names on disk (and are compared as names, NoteBook.cpp:499) | made once, then the user's own data: translate at creation (owner's call), never at drawing |
| Application.cpp:350 `MessageBoxA(... "Failed to create the GUI!")`; OverlayWindow.cpp:38 `TextOutA(... "SCAN REGION")` (2) | `Application::run`, overlay WndProc | Win32 directly | L (Application.cpp:349 cerr) | yes: `MessageBoxW(tr(L"..."))`, `TextOutW(tr(L"SCAN REGION"))` |

Not narrow, but missed for the same reason (wide text wrap.py cannot wrap - noted because the picture run counted
them under these files): InfoCards.cpp:193-194 `L"Version " BEDROCK_VERSION_W L"  ·  commit " ... L"  ·  Mining
companion for Star Citizen"` (macro concatenation; the picture run's "Application.cpp" hit); Wallet.cpp:185,187,188,
190 `L" k"`, `L" Mil"` (the "Wallet.cpp 2"); LoadoutCard.cpp:228 format `L"%ls  ·  %.0f m  ·  %d slot%ls"` (the
"4,930 · 30 m · 3 slots" line, unit "m" and plural by `L"s"`).

## Files of the picture run that have no narrow drawn literal

- **src/panel/ShapePanel.cpp - hands-off.** 0 drawn. Its literals are `panel.note` pieces (:67,:80,:110,:509-510,
  :585,:696,:708,:729,:748) going to the rock_looks debug CSV (RockFeed.cpp:218) and the console, and `StageClock`
  names (:267-:578) printed by `reportPanelStages` (ScanPanel.cpp:37) only with SCMINER_PANELSTAGES. The 9 hits
  were text matches, not drawing.
- **src/DevTools.cpp** (listed separately, as asked): the developer measurement benches (`runPanelBench`,
  `runGaugeReplay`, `runRefinery`, `runDatarunner`, `runPluginCheck`... started by command-line switches from
  main.cpp / linux_cli.cpp; compiled into every build, CMakeLists.txt:396). Writes console/CSV only; no
  DrawString/putText (grep). 0 drawn - its "2" are refinery workload words it prints (DevTools.cpp:947,990), whose
  drawn source is RefineryTerminal.cpp:771 above.
- **src/TradeBook.cpp**: 0. `TradeBook::nameOf` (:125) returns commodity names from the data table; its
  literals are log keys ("SendCommoditySellRequest>", "Selling"...) compared against the game log - must never be
  translated. The drawn "Sold 35 SCU ..." is WalletLog.cpp:248.
- **src/Wallet.cpp**: 0 narrow (see the wide L" k"/L" Mil" above); its narrow "S "/"C "/"L "/"E " are file records.

## Excluded (game data, dev, logs)

- Game data tables/names: CraftingData.h (GENERATED by gen_crafting.py from Data.p4k - CRAFT_TYPES "blueprint type
  names", CRAFT_SLOT_NAMES, CRAFT_STAT_NAMES, CRAFT_CLASSES, riskText), RefiningData.h, MissionBook/REP_* rank
  names, mining hardware names/blurbs, commodity names, MiningLocations.h columns. Note for the owner: CRAFT_TYPES
  are drawn at BlueprintsList.cpp:351,361,375,379,777,912, BlueprintsRecipe.cpp:549 and **compared**
  (BlueprintsWindow.cpp:175-182 GROUP_* matched at BlueprintsList.cpp:343; :788 `== "Shield"`) - if ever
  translated, only at those drawing sites. MiningLocations.h `kind` ("planet","moon",...) and `note`
  ("granite ground", "same rocks as Yela Asteroid Belt", "caves") are drawn raw at ScanPage.cpp:962-963,
  OreFinderPaint.cpp:379,437-441 and compared (OrePlaces.h:27-31, OreFinderPaint.cpp:369 `"caves"`).
- src/dev/, src/selftest/, `*ForShot` helpers (GearPage.cpp:643 "no laser head", GrindPlanner.cpp:289-296),
  linux_gui_demo.cpp, BEDROCK_DEV_TOOLS blocks (PluginService.cpp:148 "the file cannot be read").
- std::cout/cerr-only strings (e.g. UexService.cpp:151-155, GameLogFeed.cpp:134, DatarunnerService.cpp:740-743,
  UexService.cpp:95 placesNote), file formats/comments written (ShipFits, MinerGUI window file, region config),
  Updater apply script, Datarunner report text (Datarunner.cpp:645-671), GameTelemetry.cpp:156 backup summary
  (written into the backup's info file).
- Markers that are never drawn: BlueprintsWindow.cpp:1160 "by hand" (searched by BlueprintsRecipe.cpp:325),
  Wanted.cpp:134 "Salvage", Crews.cpp codes, CommunityService "post"/"extend".

## Summary: kind -> count -> smallest change

| kind | sites (distinct files) | smallest change, as seen before task 9 (never where the narrow string is compared/written/sent) |
|---|---|---|
| (a) status/error notes | **231** (29 rows, 22 files) | Add one GUI helper `std::wstring trW(const std::string& s){ std::wstring w = toW(s); return std::wstring(tr(w.c_str())); }` and use it instead of `toW` at the ~20 note sinks only: WindowFrame.cpp:1031,1038; NewsWindow.cpp:906,930; SettingsWindow.cpp:1050,1161,1178,1423; BlueprintsList.cpp:138,149; GearPage.cpp:290; OreFinderPaint.cpp:572; OreFinderWindow.cpp:1017; UexCard.cpp:278; DataFiles.cpp:141,160,362,367,419; DatarunnerPage.cpp:1130,1132,1159; PluginsPage.cpp:873,880; RockView.cpp:1236. Mark each whole literal `TR_NOOP("...")` where made (TR_NOOP is identity, so Https/UEX/Datarunner strings that are compared or written stay byte-equal). Limit: only whole sentences match; composed notes ("Not installed - "+why, "Ports N to M all in use", ": Not reported (" ...) need a split - prefix looked up at the sink, or `{0}` formats - a second step. |
| (b) category tables | **66** (8 tables) | `TR_NOOP` on the table entries + `tr()` at the drawing: WalletPage.cpp:584; the 8 rarity sites (or one `rarityWord(Rarity)` wide helper in GuiInternal); RefineryWindow.cpp:1202; OreFinderPaint.cpp:236 (before `towupper`); LoadoutCard.cpp:17 + GearPage.cpp:506; ScanPage.cpp:172,718 + Overlay.cpp:1088 for "ROC Deposit"/"FPS Minable"/"Salvage"; OreFinderPaint.cpp:163,392,867,972,1023,1099 for "ROC deposits"/"Hand minables". commodityLevelWords: leave (game's words, written to the report). |
| (c) units/pieces | **33** (6 producers) | Not written/sent (Crews, WhereToBuy, whileRuns, Feedback::sentWith, " (set manually)"): give the GUI a wide twin built from `tr(L"%ls min ago")`-style formats and call it at the toW site (CommunityPage.cpp:459,513; GearPage.cpp:385,402,428, ScanPage.cpp:518, OreFinderWindow.cpp:640; LoadoutCard.cpp:392/396, RockView.cpp:1108,1142; FeedbackPage.cpp:458,460). Wallet "what" (W/C/P) and " - Open space" (N): only in the GUI - a `walletWhatShown()` in WalletPage.cpp that swaps the known heads ("Sold ", "Bought ", "Insurance claim", "Contract completed", "Contract: ", "Refinery order", " each", " SCU ", "cargo") before WalletPage.cpp:530; for the place line pass `inSpace`/`byHand` as flags to `setPlace` and compose the tail wide in ScanPage.cpp:1200. |
| (d) other | **49** (+6 HTTP bodies) | Plugins page: `fromW(tr(L"..."))` where the UiItems are made (PluginsPage.cpp:173-320, PluginService.cpp:77,83) - not compared/written; or `trW` at the toW(it.text/chip/options) sites, which would also look up plugin-supplied text (harmless, but pseudo mode would mark it). MessageBoxA/TextOutA -> the W calls with `tr(L"...")`. Phone page: build `page()` per language at serve time (UTF-8 of `tr()`), or send the 8 texts in the state JSON. Default note/folder names: owner's decision (translate at creation; they then are user data on disk). |
| **total** | **379** narrow sites (+6) | |

Sums: (b) 14 wallet kinds + 5 rarity + 4 workload + 6 group headings + 19 gear effects + 7 stock words + 3
signature kinds + 8 ground groups = 66. (c) 13 wallet lines + 7 + 2 + 5 + 4 + 2 = 33. (d) 27 on the Plugins
page + 2 in PluginService.cpp + 10 on the phone page + 8 default names + 2 narrow Win32 calls = 49.

## What task 9 marked, and what stays English

| kind | places | marked `TR_NOOP` by task 9 | not marked |
|---|---|---|---|
| (a) | 231 | 12: 8 of whyNotSend's 15 (Datarunner.cpp), 2 in DatarunnerService.cpp, 2 in Updater.cpp | 219: UEX's status and refusal lines, Https, the launcher message, game texts, plugins, notes and backup import, the phone server, the 7 pieces of whyNotSend's composed notes |
| (b) | 66 | 43: 14 wallet kinds (WalletLog.cpp), 4 workload words (RefineryTerminal.cpp), 6 group headings (OrePlaces.h), 19 gear effects (MiningAdvice.h) | 23: 5 rarity names, 7 terminal stock words, 3 signature kinds ("ROC Deposit", "FPS Minable", "Salvage"), 8 places of "ROC deposits" / "Hand minables" |
| (c) | 33 | 0 | 33: the Wallet's lines, "min ago" on the Community page, "%.1f Gm", "while ... runs", "Sent with it", " - Open space" |
| (d) | 49 | 0 | 49: the built-in Plugins page, the phone page, default note and folder names, the two narrow Win32 calls |
| all | 379 | 55 | 324 |

Per file (`git grep -c 'TR_NOOP("' HEAD -- src include`): include/MiningAdvice.h 19, include/OrePlaces.h 6
(2 lines), src/Datarunner.cpp 8, src/RefineryTerminal.cpp 4 (1 line), src/Updater.cpp 2, src/WalletLog.cpp 14,
src/app/DatarunnerService.cpp 2; the one in src/gui/GuiInternal.h is a comment.

Outside this count and English as well (see "Excluded" above): the ore table's kind and note words
(include/MiningLocations.h: planet, moon, belt, lagrange, cave, event; "caves", "granite ground" and the
like - drawn at OreFinderPaint.cpp:379, :437-441 and ScanPage.cpp:962-963 of HEAD, and compared) and the
blueprint type names (include/CraftingData.h CRAFT_TYPES - drawn at BlueprintsList.cpp:361, :375, :379,
:777, :912 and BlueprintsRecipe.cpp:549 of HEAD, and compared).

A narrow text in `TR_NOOP` is written in plain ASCII, as one literal: since 7c8a769 wrap.py and catalogue.py
end with the file and the line of one that holds an escape or is joined to a macro, because its key in the
catalogue would not be the text tr() is asked for.

## After the narrow round (branch i18n-narrow)

Of the 324 places above that task 9 left English, 315 are looked up where they are drawn; 9 stay English.

| kind | places | translatable now | how | left English, and why |
|---|---|---|---|---|
| (a) | 219 | 219 | `TR_NOOP` where made; a note glued round values as one sentence through `englishNote` (same bytes); `shownW` at 24 more drawing places | - |
| (b) | 23 | 23 | `TR_NOOP` in the tables; rarity through `shownW` at its 8 drawing places; the ROC/FPS/Salvage words and the ground groups through `groupNameW` (an ore's name stays as it is) | - (the 7 stock words: a key each, but the game's own English words - lang/de.tsv leaves them empty) |
| (c) | 33 | 32 | sentences with {0} through `englishNote` (Crews.cpp, whileRuns, Feedback.cpp, the place line's tails, "{0} more"); the Wallet's lines parsed at drawing (WalletPage.cpp `walletWhatW`), as they are read back from the wallet file | WhereToBuy.cpp `gigametres` "%.1f Gm": a unit |
| (d) | 49 | 41 | the Plugins page's texts `TR_NOOP` / `englishNote`, drawn through `shownW`; `MessageBoxW`, `TextOutW` (Windows; the Linux shim keeps TextOutA); the phone page served with the language's texts put in, escaped (PhoneServer.cpp `pageInLanguage`) | the 8 default note and folder names: they become folder and file names on disk - the owner's decision |

