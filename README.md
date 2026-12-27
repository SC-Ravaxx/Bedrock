# Bedrock - Mining Companion for Star Citizen

Bedrock reads the mining scanner off your screen and tells you what you are
looking at, and grew from there into the rest of a mining run: what a rock is
made of, whether your laser can break it, where an ore is found and where it
sells best, your refinery work orders, and your blueprints.

It is free, needs no account and no installer, and runs on Windows and on
Linux (AppImage, also SteamOS). Current version: 3.3.0, for Star Citizen 5.0.

**Download:** the [Releases](https://github.com/SC-Ravaxx/Bedrock/releases) page - on Windows,
unzip it anywhere and start `Bedrock.exe`; on Linux, make the AppImage
executable and start it. The app tells you when a newer version is out.

| | |
|---|---|
| ![Signature scan](docs/screenshots/signature_scan.png) | ![Rock view](docs/screenshots/rock_view.png) |
| ![Ore Finder](docs/screenshots/ore_finder.png) | ![Refinery work orders](docs/screenshots/refinery_orders.png) |
| ![Shops](docs/screenshots/shops.png) | |

![Settings: the colours, with a preview of how each kind of colour blindness sees them](docs/screenshots/settings.png)

## What it does

- **Signature scan:** reads the number off the scanner marker and says which
  ore and how many rocks are behind it, the most likely match first. ROC
  deposits and hand minables are listed too, with how many there are and the
  gems they can hold.
- **Sound for target ores:** Settings › General: Play a sound for target
  ores - a ping when the signature scan finds an ore you are looking for.
  Choose sound takes a WAV or MP3 of your own, 5 seconds at most.
- **Ore under the signal marker:** while you scan, Bedrock writes the ore
  under the game's signal marker - Bexalite ×3 under 10,800 - and the name
  moves with the marker as you look around; target ores blink red for 10
  seconds. On by default: Settings › Overlay › Ore under the signal marker.
  On Linux it shows over a game under X11 or XWayland, and over one on the
  Wayland desktop itself when its whole screen is shared.
- **Rock view and overlay:** each ore in the rock with its quality and SCU,
  whether your laser can break it, which MOLE head to use and which gadget
  would help. The overlay shows the same over the game, and how far away the
  rock is, in yellow where your laser no longer has its full power. If a rock
  takes less than your laser's minimum, Bedrock says how far to back away and
  which laser power to set there. The icons beside the overlay
  open the Refinery, Ore Finder, Blueprints, Missions, Wallet and Notes
  without leaving the game: hold F, as in the game, and click one; a second
  click closes the window. Clicks go through the overlay itself to the game.
  Untick Settings › Overlay › Clicks go through to the game, and its buttons
  work without Alt-Tab. On Windows, the Delete key brings Bedrock's open
  windows in front of the game and, pressed again, goes back to it.
- **Ore Finder:** where an ore is found, what a rock of it usually holds, and
  where refined ore sells best right now (prices players report on
  [UEX](https://uexcorp.space)), next to your own trades from the game log.
  By place it goes the other way round: what is mined on a planet, a moon or
  in an asteroid field. Clicking the Aaron Halo in it opens a calculator: at
  which distance left to leave quantum travel for each band.
- **Gear:** the laser heads, modules and gadgets your ship takes, with the
  nearest shops that sell them and their prices from UEX.
- **Shops:** any item or ship by name, with the nearest shops that sell it and
  their prices from UEX. All, Personal, Ship parts and Ships narrow the
  search; a click on an entry lists every shop, a click on Blueprint opens its
  recipe, and what you can only craft says Craftable only.
- **Refinery:** reads your work orders off the refinery terminal and shows
  when each one is done, and how busy each station is - shared between
  players, so you can check a station before you fly there.
- **Blueprints:** your blueprint library from the game log, every crafting
  recipe with what quality does to it, and the contracts that hand them out.
  Optionally it writes into the game's own contract list: `[BP]` on
  contracts that pay out blueprints, and on every contract how hard it is,
  what it brings, where it goes and its terms: cooldown, rank, buy-in.
- **Fabricator:** at a fabricator kiosk, with the Owned filter on, point at
  a blueprint: Bedrock reads its name and marks it owned in your library -
  at stations, aboard ships and in the Greycat MFC. Meanwhile the foot of the
  main window lists the last ten it read, new ones marked New.
- **Missions:** every contract the game offers, with or without blueprints. Look
  up any contract you see on the board: who offers it, the rank it needs,
  the standing it brings, where it runs, its briefing and its cooldowns. The
  Missions window opens under Blueprints in the sidebar; the Grind Planner
  is its second tab.
- **Wallet:** your aUEC, live from the game, on a page of its own in the
  sidebar, LIVE and PTU apart: your balance and every change, with what it
  was - a contract, a purchase or a sale, a refinery order, an insurance
  claim. By day, with what you made per hour played, and a summary of
  today, 7 or 30 days or all, by activity: mining, contracts, trading. A
  sale is held against UEX's best price in its system, an income splits
  among the crew, a change the game's log doesn't explain takes the kind
  you pick, and Export CSV saves them all. A goal - a ship, gear or a sum -
  shows how far along you are and about how many hours it takes. On your
  phone too. Needs Game Telemetry.
- **Game Telemetry:** Star Citizen 5.0 shares live game data with apps on
  your PC, if you let it. Bedrock needs it for the Wallet, and it tells the
  scan at once which ship and seat you're in, and in which mode: signatures
  are read in scanning mode only, the scan panel is looked for in mining mode
  only (in a MOLE's turret always), and neither in the main menu or on a
  loading screen. The game has it off by
  default: turn it on under Settings › Star Citizen, and Bedrock sets it in
  the game's settings, after a backup of them. The game asks apps for a
  passphrase; Bedrock reads it from the game's settings. If the game turns
  it down, copy the Game Telemetry Passphrase from the game's options into
  the Passphrase field under Settings › Star Citizen.
- **Refinery jobs to UEX (optional):** connect your UEX account and Bedrock
  adds the refinery jobs you start to it. Off unless you agree.
- **UEX Datarunner (optional):** at a commodity terminal, Bedrock reads the
  price list when you hold it still or press Print Screen, and shows every
  row beside its part of the picture; you check the values, and your click on
  Send reports them to UEX, with that picture. Switch on sending without a
  click, and pages Bedrock read for sure go to UEX by themselves; anything
  unsure, and every Print Screen picture, still waits for your click. If the
  game saves the Print Screen picture black (seen with HDR on), Bedrock reads
  and sends its own picture of that moment instead. A look with another
  window over the terminal is never used. Off unless you switch it on.
- **Plugins:** install them under Plugins in the sidebar. Wikelo shows
  Wikelo's trades, your inventory and your contracts. Blackbox backs up your
  keybinds, settings and characters, so you can restore them after a patch
  resets them. Hauling shows what to carry where: pick your ship and the
  money you want to spend, and it shows the five routes that pay most at
  UEX's prices, through the jump points too, with the boxes that really fit
  your ship's cargo grids.
- **Community:** the Bedrock Discord, and the crews looking for players
  right now, in Bedrock and in #crew-finder on the Discord. Post your own
  crew with your in-game name from the game log; link your Discord account
  with `/link` and your crew shows a check, your rep and a voice channel.
  Feedback to the developer is on the same page.
- **Colours:** Settings, at the bottom of the sidebar, sets the colours of
  every window and the overlay - Bedrock's own, a set for protanopia, deuteranopia or tritanopia,
  or your own - with a preview that also shows how each kind of colour
  blindness sees them. The overlay's opacity, text size and size are set
  there too.
- **Languages:** Bedrock in German and Simplified Chinese: choose the
  language in Settings, it applies from the next start. Newer translations
  and new languages come from Bedrock's server, without a new version. Not in
  your language yet? [Translate Bedrock](#translate-bedrock).
- **Phone or tablet:** with one screen, the overlay or the whole window in
  the browser of a phone or tablet on your network, with nothing to install.
  Switch it on in the settings and scan the code: View is only to look at,
  and with Control a tap on it works like a click in Bedrock.

## How it reads the game

Bedrock uses the picture Windows already makes of the desktop (Desktop
Duplication, the same thing screen recorders use; on Linux the X11 window of
the game, or for a game on Wayland itself the window the desktop shares) and
mostly looks at a small area around the crosshair, at most
about three times a second. The reading runs on the CPU at below-normal
priority, so the game gets the CPU first, and it slows down when another
window covers the game. The overlay is a normal window on top of the game.

It also reads `Game.log`, the log the game writes itself, for places, trades,
contracts and blueprints. It does not read the game's memory, attach to its
process or inject anything. The `[BP]` option and the component names write a
language file into the game folder, the way language packs do.

Network: an update check, the plugin list and the plugins you install
(official builds only), UEX's public price lists (commodity prices and UEX's
lists of terminals, vehicles and commodities while the Ore Finder or Hauling
is open or a sale in LIVE's wallet waits for its check against UEX's prices;
gear prices from the start, at most every 12 hours; ship prices while the
Wallet's goal lists ships, at most every hour; all item and ship prices once
the Shops page is opened, at most every 12 hours, and UEX's item categories
once a week),
the list of language files on Bedrock's server, with a language other than
English chosen or while Settings › General is open, and from it a newer file
for your language or a language you pick there (official builds only, off
with the update check),
refinery workloads to and from Bedrock's server and the rocks you scan to it
(official builds only; untick "Share refinery workloads" in the Refinery
window or "Share rock scans" in Settings to stop sending - what is sent is
listed in `dist/README.txt`), the crews on the Community page while its
Crews tab is open, your own crew when you post it (shown in #crew-finder on
Bedrock's Discord too), the Discord link when you enter a code, and a
feedback message when you click Send (all official builds only), your
refinery jobs to UEX only if you
switch that on, and terminal prices to UEX only if you switch the UEX
Datarunner on: when you click Send, or by themselves for pages read for sure
if you switch that on too. The update check, the refinery workloads, the rock
scans, the Community page, feedback and plugin downloads carry a random number
made for the install
(`install_id.txt`), so that installs are counted rather than addresses;
`stats=0` in `region_config.txt` leaves it out.

## Translate Bedrock

Bedrock's own texts can be shown in any language: one text file per
language, with the English text and its translation on each line. To add
yours, start from [translations/template.tsv](translations/template.tsv):

1. Save it as `<code>.tsv` (`fr.tsv`, `pt-BR.tsv`, `ja.tsv`) and write your
   translation after the TAB on each line. A line you leave empty stays
   English; the rules are at the top of the file.
2. Close Bedrock and put the file into the `lang` folder of Bedrock's data
   folder: `%LOCALAPPDATA%\Bedrock\lang\`, on Linux
   `~/.local/share/bedrock/lang/`. Start Bedrock, choose the language under
   Settings › General, and start Bedrock again.
3. Send the file as a pull request on GitHub that adds it as
   `lang/<code>.tsv`: fork Bedrock, add the file, open the pull request.

Your file reaches players from Bedrock's server, without waiting for a
release: changes to a language Bedrock ships as a newer file, a new language
in the list under Settings › General. A file of your own in the data
folder's `lang` folder always wins over both, so remove it when you are done.

The steps in full: [translations/README.md](translations/README.md).

## Building

Bedrock is C++20 and builds with CMake. Everything the build needs is in this
repository; the game tables are already generated.

### Windows

You need Windows 10/11 (x64), Visual Studio 2022 or its Build Tools with
"Desktop development with C++", CMake 3.20 or newer (the one that comes with
Visual Studio is fine), Git, and [vcpkg](https://github.com/microsoft/vcpkg).

```powershell
git clone https://github.com/microsoft/vcpkg $env:USERPROFILE\vcpkg
& $env:USERPROFILE\vcpkg\bootstrap-vcpkg.bat

cmake -S . -B build -A x64 -DCMAKE_TOOLCHAIN_FILE="$env:USERPROFILE/vcpkg/scripts/buildsystems/vcpkg.cmake"
cmake --build build --config Release
.\build\Release\Bedrock.exe --selftest | Out-Host   # exit code 0 = all checks passed
```

vcpkg installs OpenCV and zstd itself when cmake runs (`vcpkg.json`) and
copies the DLLs next to `Bedrock.exe`; the `build\Release` folder runs as it
is. `build.ps1` does the same in one go.

### Linux

You need GCC 11 or newer, CMake 3.20+, pkg-config, Qt 6.2 or newer, OpenCV
4.10 or newer, zstd and the X11 development headers; with the D-Bus and
PipeWire headers the build also reads a game on Wayland itself (without
them, X11 alone). On Debian or Ubuntu:

```sh
sudo apt install build-essential cmake ninja-build pkg-config qt6-base-dev \
    libopencv-dev libzstd-dev libx11-dev libxcomposite-dev libxext-dev \
    libxfixes-dev libxcb1-dev libdbus-1-dev libpipewire-0.3-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target bedrock bedrock-read
QT_QPA_PLATFORM=offscreen ./build/bedrock --selftest
./build/bedrock
```

If your distribution's OpenCV is older than 4.10, build a small static one
and point CMake at it:

```sh
OPENCV_PREFIX=$HOME/opencv-static tools/linux/opencv_static.sh $HOME/opencv-work
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DOpenCV_DIR=$HOME/opencv-static/lib/cmake/opencv4
```

Bedrock reads the game window through X11. That covers Star Citizen under
Proton or Wine as it usually runs on a Wayland desktop too: the game is an
XWayland window, and nothing has to be set up.

A game on the Wayland desktop itself - Wine's Wayland driver, or Proton with
`PROTON_ENABLE_WAYLAND=1` - is no X11 window. For such a game Bedrock asks
the desktop's screen-cast portal once the game has run for 10 seconds, and
reads the window or screen you share through PipeWire. The desktop asks
which one to share the first time; Bedrock keeps its answer in
`portal_token.txt` in the data folder, and after a refusal it asks again
only when the game starts again. Ctrl+Alt+S then goes through the desktop's
GlobalShortcuts portal, which asks once to bind it. That portal serves only
a program with a desktop entry, so for this Bedrock writes a hidden one,
`~/.local/share/applications/io.github.sc_ravaxx.Bedrock.desktop`, that
starts the AppImage (an entry of your own under that name is left as it
is). Both need xdg-desktop-portal with your desktop's backend, and
PipeWire. Where you share the whole screen, Bedrock blacks its own windows
- the overlay, the ore under the signal marker - out of what it reads, and
shows the ore under the signal marker there too; where you share only the
game's window, it shows none there. Tested so far: the screen cast under sway with
xdg-desktop-portal-wlr (whole screens; it shares no single windows), with a
stand-in for the game showing a 5.0 scan panel and a signal marker, and the
keys with KDE's backend - not yet with the game itself, on GNOME or on
NVIDIA. If you play on Wayland, tell us in #help on the Bedrock Discord
whether it works, with your desktop and graphics card.

On a Wayland desktop Bedrock's own windows speak X11, through XWayland. An
X11 window that bypasses the window manager is the one kind every desktop
keeps over a full-screen game, at the place it was put, so the overlay is
one - as the ore under the signal marker always was. It stays over a game
under XWayland and over one on Wayland itself, and gamescope (SteamOS's game
mode) is told it is an overlay. No window manager moves such a window, so
Bedrock drags it itself. `BEDROCK_QT_PLATFORM=wayland` keeps the windows on
Wayland as before: then the desktop places the overlay, and a full-screen
game covers it. On GNOME with fractional scaling, XWayland windows look
blurred unless Xwayland's native scaling is on. Tested on KDE Plasma 6.6
and sway 1.11; [docs/linux-wayland.md](docs/linux-wayland.md) has the
measurements, and what other Star Citizen tools do on Wayland.

`tools/make_appimage.sh` packs an AppImage if linuxdeploy and its Qt plugin
are on your PATH.

### Options

- `-DBEDROCK_DEV_TOOLS=ON` adds the developer commands (benches, glyph
  harvesting, the screenshot run) and the `SCMINER_*` debug variables. It
  also links Tesseract (`vcpkg install tesseract:x64-windows` or
  `libtesseract-dev`); add `-DBEDROCK_WITH_TESSERACT=OFF` to leave it out.
- `-DBEDROCK_UPDATE_URL=<https address>` sets where the app looks for a newer
  version, and beside it for plugins and newer language files. Without it, the
  build never checks for updates. Official builds set
  it; please don't point a changed build at the official address.
- `-DBEDROCK_REFINERY_URL=<https address>` sets the service for refinery
  workloads, rock scans, feedback and - unless `BEDROCK_COMMUNITY_URL` says
  otherwise - crews (`server/refinery`). Without it, the build neither sends
  nor fetches workloads, sends no rock scans and has no Feedback tab.
  Official builds set it; here too, please don't point a changed build at
  the official address.
- `-DBEDROCK_COMMUNITY_URL=<https address>` sets the service for the
  Community page's crews and Discord link alone; empty, they go to
  `BEDROCK_REFINERY_URL`. Without either, the build has no Community page.
  Builds with the developer tools mark their crews as tests: they go to
  Discord's test channel, never to #crew-finder.
- UEX: a build works without a UEX app token. Prices are still loaded;
  sending refinery jobs to UEX is switched off. If you have your own UEX app token,
  put it alone in a file `uex_token.txt` in the repository root (git ignores
  it) and run cmake again. The token does not go into the program: the build
  writes it, mixed, into `uex_token.dat` beside it, and Bedrock reads it from
  there. Official releases carry Bedrock's own token that way.

### Self-test

`Bedrock.exe --selftest` (Linux: `QT_QPA_PLATFORM=offscreen ./bedrock
--selftest`) checks the signature tables, the readers against the test
pictures in `tests/`, the place and trade parsing and much more. It needs no
game, no network and no token. Exit code 0 and `=== Self-test PASSED ===` at
the end mean everything passed.

## Reproducing a release

Official builds are reproducible: the same commit, built with the same tools,
gives byte for byte the same `Bedrock.exe` and the same Linux `bedrock`
binary. Every release package carries `BUILDINFO.txt` (the commit and the
tools it was built with) and `SHA256SUMS.txt` (the hash of every file in it),
and the ? window shows the commit. Bedrock's UEX app token is not in the
program but in `uex_token.dat` beside it, so the program can be rebuilt
without it.

### Windows

Use the versions `BUILDINFO.txt` names - for 3.3.0: Visual Studio 2022
Build Tools with MSVC 19.44.35222 (toolset v143), Windows SDK 10.0.26100.0,
CMake 3.31, and vcpkg; `vcpkg.json` pins every library to one vcpkg
baseline, which vcpkg installs on its own when cmake runs.

```powershell
git clone https://github.com/SC-Ravaxx/Bedrock
cd Bedrock
git checkout <commit from BUILDINFO.txt>
cmake -S . -B build-release -A x64 -DCMAKE_TOOLCHAIN_FILE="$env:USERPROFILE/vcpkg/scripts/buildsystems/vcpkg.cmake" -DBEDROCK_UPDATE_URL=https://the-forsaken.org/bedrock/bedrock-latest.txt -DBEDROCK_REFINERY_URL=https://the-forsaken.org/bedrock/api
cmake --build build-release --config Release
Get-FileHash build-release\Release\Bedrock.exe
```

The hash matches the `Bedrock.exe` line of `SHA256SUMS.txt`. Both addresses
have to be given exactly as above: they are part of the program.

### Linux

The official binary is built in an Ubuntu 22.04 root (GCC 11.4.0, Qt 6.2.4,
OpenCV 4.10.0 built static): `tools/linux/jammy_setup.sh` makes the root,
`tools/linux/opencv_static.sh` builds OpenCV in it, and
`tools/linux/build_package.sh` builds Bedrock there (with
`BEDROCK_UPDATE_URL` and `BEDROCK_REFINERY_URL` set as above) and prints the binary's sha256. Compare it
with `usr/bin/bedrock` inside the AppImage
(`./Bedrock-<version>-x86_64.AppImage --appimage-extract`).

### What is not rebuilt from this repository

The DLLs beside `Bedrock.exe` are vcpkg's builds of the pinned libraries and
Microsoft's C++ runtime; the AppImage carries Qt and other libraries from
Ubuntu 22.04. Their hashes are in `SHA256SUMS.txt`, but they come from those
projects, not from this source.

## Where things live

| | |
|---|---|
| the program | wherever you unzip it; it holds nothing of yours |
| your things | `%LOCALAPPDATA%\Bedrock` (Linux: `~/.local/share/bedrock`) - library, notes, shopping list, settings |

The program folder can be replaced or deleted without losing anything of the
player's. A file called `portable.txt` beside the exe keeps everything next
to the exe instead, for a USB stick. See `include/AppPaths.h`.

## What is in here

| | |
|---|---|
| `src/`, `include/` | the app |
| `src/linux/`, `include/win32/`, `include/*Shim.h` | the Linux port: the Win32 and GDI+ calls the app makes, answered with Qt |
| `include/CraftingData.h`, `GameTextMarks.h`, `MiningHardware.h`, `CommodityData.h`, `MiningLocations.h`, `RefineryData.h`, `RefiningData.h` | generated game tables |
| `gen_*.py`, `p4k_to_tables.py` | the scripts that read the game files into those tables |
| `glyphs/`, `glyphs_mfd/` | digit templates the readers match against |
| `resources/` | icons, fonts, the text-line recognition model, embedded pictures |
| `tests/` | pictures the self-test reads |
| `dist/README.txt` | the README that ships to players |
| `lang/` | the languages Bedrock ships |
| `translations/` | the file a new translation starts from, and how |
| `server/refinery/` | the service that keeps the refinery workloads and rock scans players share, the crews, the Discord links and the feedback messages (Python and SQLite) |
| `tools/` | release and packaging scripts |

## The signature model (Star Citizen 4.10)

Every rock carries a fixed signature that identifies its ore. The scanner
shows base signature x number of rocks in the cluster, and the value always
matches exactly. The rarity of an ore limits the cluster size.

| Rarity | Max cluster | Ores (base signature) |
|---|---|---|
| Legendary | 2x | Quantainium 3170 · Stileron 3185 · Savrilium 3200 |
| Epic | 3x | Ouratite 3370 · Riccite 3385 · Lindinium 3400 |
| Rare | 4x | Beryl 3540 · Taranite 3555 · Borase 3570 · Gold 3585 · Bexalite 3600 |
| Uncommon | 5x | Laranite 3825 · Aslarite 3840 · Titanium 3855 · Tungsten 3870 · Agricium 3885 · Torite 3900 |
| Common | 6x | Hephaestanite 4180 · Tin 4195 · Quartz 4210 · Corundum 4225 · Copper 4240 · Silicon 4255 · Iron 4270 · Aluminium 4285 · Ice 4300 |

Ground signals are matched as well: ROC deposits (4000 x N), hand minables
(3000 x N) and salvage (2000 x N). A scan of 6,370 is Stileron x 2; 8,600 is
Ice x 2. Every signature stands for one resource type; signatures are never
mixed or summed. Ground fields get large (54,000 and 84,000 have been seen);
above 120,000 nothing matches and the reading is treated as a misread.

## The game's own contract texts

Ticking "Show them in the game's contracts" in the Blueprints window makes
Bedrock write `data\Localization\english\global.ini` beside the game's
`Data.p4k`: the game's own text, taken out of `Data.p4k`, with `[BP]` on the
titles of contracts that pay out blueprints and the blueprints listed under
their descriptions (missing ones blue, owned ones plain). Every title also
gets how hard the contract is and what it brings -
`· Hard · 3,200 STD · 50 AFF` for Standing and Affinity, the Security, Bounty
Hunting and Hauling careers as `SEC`, `BH` and `HAUL`, Wikelo's Barter & Trade
as `B&T` - and a haul where it goes, the places filled in by the game. Where
contracts of several ranks share a title, it names each rank's amount, the
lowest rank's first (`100/400 STD`), or only the least and the most
(`100–425 STD`). The description lists the difficulty, how many enemy ships
come at once, the reputation and the contract's terms, each where it applies:
the `COOLDOWN` after completing it, the `RANK` it is offered at and the
reputation that rank starts at, the `REGION` of Pyro it runs in, the `BUY-IN`
in aUEC, and that it `CANNOT BE SHARED` or comes
`ONCE ONLY`. It is rewritten whenever the library changes, and again after a
game patch; the game reads it at its next start. `user.cfg` gets
`g_language = english` if it names no language.

A language pack already there stays in use, a translation too. In an English
pack, contracts that Bedrock marks get the game's own text with Bedrock's marks
in place of the pack's. A translation keeps its own text, with Bedrock's marks
behind it, in English as in every pack. Everything else in the pack stays as it
is, byte for byte. Bedrock writes into the file the game reads, in the folder
that `g_language` in `user.cfg` names. The original is saved beside it as
`global.ini.before-bedrock`, and Bedrock always writes from that copy. A new
version of the pack goes over the file as usual; Bedrock writes into it at its
next start or with the next blueprint. A file VerseKit writes into is left
alone. Unticking the box takes Bedrock's file away and puts the original back.
See `include/GameTexts.h`.

The rock scanner takes the scan panel's three labels from the language file the
game reads (`include/PanelLabels.h`), so it works with any pack in Latin
letters, translations too. Refinery and trade terminals, the Fabricator and
your ship's laser and modules are read by the game's English words only.

With a translation, the game writes its log in that language. Bedrock reads
out of the pack what the log calls a blueprint received, a contract accepted,
completed or failed, and each blueprint, and keeps it in `log_words.tsv`. See
`include/LogWords.h`.

The box beside it, "Show class and grade in component names", puts the same
file to a second use: each ship component's class, size and grade go before
its name (`Mil/1/D Tundra`: military, size 1, grade D - with `Civ`, `Ind`,
`Sth` for stealth and `Cmp` for competition), and each missile's and
torpedo's tracking signal and size before its own (`[IR10]`, `[EM2]`,
`[CS1]`), the way MrKraken's StarStrings names them. Bedrock reads them off
the game's own item descriptions, so they follow every patch; the names
themselves stay the game's, except that a missile's name drops the size
numeral the prefix already shows (`[CS1] Spark Missile` for `Spark I
Missile`). In an English pack, a name the pack has changed stays the pack's;
in a translation, one that shows size or grade itself does. The file goes once
both boxes are unticked.

## Updating the game data

The generated tables are made from one build of the game by the `gen_*.py`
scripts.

1. Out of that build's `Data.p4k`, with unp4k and unforge: the game's own
   English text and its record database.

       unp4k <channel>\Data.p4k english/global.ini
       unp4k <channel>\Data.p4k *.dcb
       unforge Data/Game2.dcb                (about 25 minutes)

   The text must be the game's own, the one inside `Data.p4k`, never a
   language pack's: packs add text the game does not have.

2. From the repository root, with `<x>` the folder that holds `Data\`, `<ini>`
   its `Data\Localization\english\global.ini` and `<out>` a scratch folder:

       python gen_mining_hardware.py <x> <ini> include\MiningHardware.h
       python gen_blueprints_from_p4k.py <x> <ini> resource_guids.json <out>\bp.json   (about 15 minutes)
       python p4k_to_tables.py <out>\bp.json item_classes.json <out>\tables
       python gen_bands_from_p4k.py <x> <out>\bands.json
       set SIGCOMP_BLUEPRINT_NAMES=<out>\bp.json
       set BP_CONTRACT_KEYS=<out>\bp_contract_keys.json
       set ALL_CONTRACT_KEYS=<out>\all_contract_keys.json
       set REPUTATION_JSON=<out>\reputation.json
       python gen_contracts_from_p4k.py <x> <ini> <out>\contracts.json
       python gen_crafting.py <out>\tables\blueprints_all.json <out>\tables\detail <out>\tables\items <out>\bands.json <out>\contracts.json include\CraftingData.h <out>\reputation.json
       python gen_game_texts.py <ini> <out>\bp_contract_keys.json <out>\all_contract_keys.json <out>\bp.json include\CraftingData.h include\GameTextMarks.h <out>\reputation.json
       python gen_commodities.py <x> <ini> resource_guids.json include\CommodityData.h

   The last two headers belong together: the marks name blueprints by their
   row in `CraftingData.h`. `MiningLocations.h`, `RefineryData.h` and
   `RefiningData.h` come from `gen_locations.py`, `gen_refineries.py` and
   `gen_refining.py`, which read a mining-data export from
   [scmdb.net](https://scmdb.net) (not included) and `regolith_lookups.json`.

3. Before committing, compare with what was there as sets, not lines: the
   contracts are sorted by title, and every pool's index moves with any change
   in front of it.

## Command line

| Flag | Effect |
|---|---|
| `--selftest` | runs the built-in tests and exits (exit code 0 = pass) |
| `--debug` | the app plus a console window with diagnostic output |
| `--console` / `-c` | console mode without the window |
| `--updatecheck` | asks for a newer version once and prints the answer |
| `--snapshot` | saves the current game picture for a bug report (also Ctrl+Alt+S) |

A developer build (`-DBEDROCK_DEV_TOOLS=ON`) adds many more: readers run on
saved pictures (`--ocr`, `--glyph`, `--locate`, `--refinery`), template
harvesting (`--harvest`, `--glyphprune`), benches, and `--screenshot <dir>`,
which renders every window with example data.

## Licence

Bedrock is free software under the GNU General Public License, version 3 or
later: see [LICENSE](LICENSE). Some parts are under their own licences or are
not the author's to license (the fonts, the text-line model, Regolith's
tables, the UEX badge and the game's own data); [NOTICE.txt](NOTICE.txt) lists
them. The libraries Bedrock is built on are listed with their licences in
[THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt) and
[THIRD-PARTY-NOTICES-LINUX.txt](THIRD-PARTY-NOTICES-LINUX.txt).

## Data sources and thanks

- The game's own files (`Data.p4k`, read with unp4k and unforge) and
  `Game.log`.
- [scmdb.net](https://scmdb.net): mining locations, refinery profiles and
  signature values.
- [Regolith](https://regolith.rocks) (RegolithCo-Common, MIT): refining
  tables.
- [UEX](https://uexcorp.space): commodity, item and ship prices and the player
  marketplace.
- [Star Citizen Wiki API](https://api.star-citizen.wiki) and
  [Strata](https://strata.celd.space): blueprint and field-size checks.
- [Stiyl-Magnus](https://github.com/Stiyl-Magnus): the Simplified Chinese
  translation.

## Disclaimer

Bedrock is an unofficial fan tool, not made by, endorsed by or affiliated
with Cloud Imperium Games. Star Citizen®, Roberts Space Industries®,
Squadron 42® and Cloud Imperium® are trademarks of Cloud Imperium Rights LLC
and Cloud Imperium Rights Ltd; the game data and in-game text shown are their
property.
