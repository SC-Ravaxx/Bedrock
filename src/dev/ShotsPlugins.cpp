// Shots of the Plugins window alone (BEDROCK_SHOT_PLUGINS): the repository's
// plugins run in the shot run's data folder, with a made-up game folder and
// backups for Blackbox. Nothing else is shot in such a run.
#if defined(BEDROCK_DEV_TOOLS) || !defined(_WIN32)

#include "DevSwitch.h"
#include "AppPaths.h"
#include "MinerGUI.h"
#include "SignatureAnalyzer.h"
#include "MiningHardware.h"
#include "RefineryData.h"
#include "CraftingData.h"
#include "UexPrices.h"
#include "UexVehicles.h"
#include "UexMarket.h"
#include "WhereToBuy.h"
#include "Datarunner.h"
#include "TextLineReader.h"
#include "PluginHost.h"
#include "GameFiles.h"
#include "resource.h"
#include <ctime>
#include <memory>

#include <Windows.h>
#include <opencv2/opencv.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include <dwmapi.h>
#include "ShotRun.h"

// ---- Blackbox: a made-up game folder and backups ------------------------------
// LIVE with five backups over a week - a layout saved by hand and kept,
// keybinds and settings changed, a character added - and PTU, whose keybinds
// fell back to the game's (a reset). Made-up binds, names and characters,
// nothing from a player's PC.
struct ShotBind {
    const char* map;
    const char* action;
    const char* input;
};

static const char* const SHOT_JOYSTICK = " T.16000M  {B10A044F-0000-0000-0000-504944564944}";

static std::string shotActionMaps(const std::vector<ShotBind>& binds, const char* indent) {
    std::string s, map;
    for (const ShotBind& b : binds) {
        if (map != b.map) {
            if (!map.empty()) s += std::string(indent) + "</actionmap>\n";
            s += std::string(indent) + "<actionmap name=\"" + b.map + "\">\n";
            map = b.map;
        }
        s += std::string(indent) + " <action name=\"" + b.action + "\">\n";
        s += std::string(indent) + "  <rebind input=\"" + b.input + "\"/>\n";
        s += std::string(indent) + " </action>\n";
    }
    if (!map.empty()) s += std::string(indent) + "</actionmap>\n";
    return s;
}

static std::string shotKeybinds(const std::vector<ShotBind>& binds) {
    return std::string("<ActionMaps>\n") +
           " <ActionProfiles version=\"1\" optionsVersion=\"2\" rebindVersion=\"2\" profileName=\"default\">\n"
           "  <options type=\"keyboard\" instance=\"1\" Product=\"Keyboard  {6F1D2B61-D5A0-11CF-BFC7-444553540000}\"/>\n"
           "  <options type=\"joystick\" instance=\"1\" Product=\"" + SHOT_JOYSTICK + "\"/>\n"
           "  <modifiers />\n" +
           shotActionMaps(binds, "  ") + " </ActionProfiles>\n</ActionMaps>\n";
}

static std::string shotLayout(const std::string& name, const std::vector<ShotBind>& binds) {
    return "<ActionMaps version=\"1\" optionsVersion=\"2\" rebindVersion=\"2\" profileName=\"" + name + "\">\n" +
           " <CustomisationUIHeader label=\"" + name + "\" description=\"\" image=\"\">\n" +
           "  <devices>\n   <keyboard instance=\"1\"/>\n   <mouse instance=\"1\"/>\n   <joystick instance=\"1\"/>\n"
           "  </devices>\n </CustomisationUIHeader>\n"
           " <options type=\"joystick\" instance=\"1\" Product=\"" + SHOT_JOYSTICK + "\"/>\n <modifiers />\n" +
           shotActionMaps(binds, " ") + "</ActionMaps>\n";
}

static std::string shotSettings(const std::vector<std::pair<const char*, const char*>>& values) {
    std::string s = "<Attributes Version=\"35\">\n";
    for (const auto& v : values) s += std::string(" <Attr name=\"") + v.first + "\" value=\"" + v.second + "\"/>\n";
    return s + "</Attributes>\n";
}

static std::string shotCharacter(const std::string& name, int seed) {
    std::string b(4096, '\0');
    b[0] = 1;
    b.replace(4, name.size(), name);
    for (int i = 64; i < 4096; i++) b[i] = static_cast<char>((i * 7 + seed) & 0xFF);
    return b;
}

// `binds` with these set: a bind changed where its map and action are there,
// else added after its map's last
static std::vector<ShotBind> shotChanged(std::vector<ShotBind> binds, const std::vector<ShotBind>& changes) {
    for (const ShotBind& c : changes) {
        auto same = std::find_if(binds.begin(), binds.end(), [&](const ShotBind& b) {
            return !std::strcmp(b.map, c.map) && !std::strcmp(b.action, c.action);
        });
        if (same != binds.end()) {
            same->input = c.input;
            continue;
        }
        size_t at = binds.size();
        for (size_t i = 0; i < binds.size(); i++) {
            if (!std::strcmp(binds[i].map, c.map)) at = i + 1;
        }
        binds.insert(binds.begin() + static_cast<std::ptrdiff_t>(at), c);
    }
    return binds;
}

struct BlackboxShot {
    std::filesystem::path game;      // LIVE's folder
    std::filesystem::path backups;
    std::string liveNewest, liveKept;
};

// Writes the game folder (<base>/StarCitizen/LIVE and PTU) and the backups
// (<base>/backups), each backup's age counted back from `now`
static BlackboxShot blackboxShotFolders(const std::filesystem::path& base, long long now) {
    namespace GF = SCMiner::GameFiles;
    std::error_code ec;
    std::filesystem::remove_all(base, ec);
    const std::vector<ShotBind> mine = {
        {"spaceship_movement", "v_strafe_up", "js1_hat1_up"},
        {"spaceship_movement", "v_strafe_down", "js1_hat1_down"},
        {"spaceship_movement", "v_strafe_left", "js1_button13"},
        {"spaceship_movement", "v_strafe_right", "js1_button12"},
        {"spaceship_movement", "v_strafe_forward", "kb1_r"},
        {"spaceship_weapons", "v_weapon_preset_attack", "js1_button2"},
        {"spaceship_weapons", "v_weapon_gimbals_state_toggle", "kb1_lalt+g"},
        {"spaceship_missiles", "v_weapon_toggle_launch_missile", "js1_button2"},
        {"spaceship_missiles", "v_weapon_cycle_missile_fwd", "js1_button3"},
        {"spaceship_targeting", "v_target_toggle_lock_index_1", "js1_button4"},
        {"spaceship_targeting", "v_target_unlock", "js1_button5"},
        {"spaceship_power", "v_power_toggle", "kb1_ralt+u"},
        {"spaceship_power", "v_power_toggle_shields", "kb1_ralt+o"},
        {"spaceship_power", "v_power_toggle_weapons", "kb1_ralt+p"},
        {"spaceship_mining", "v_toggle_mining_laser_fire", "js1_button6"},
        {"spaceship_mining", "v_toggle_mining_laser_type", "js1_button7"},
        {"spaceship_mining", "v_increase_mining_throttle", "js1_button8"},
        {"spaceship_mining", "v_decrease_mining_throttle", "js1_button9"},
        {"seat_general", "v_toggle_mining_mode", "kb1_n"},
        {"seat_general", "v_eject", "kb1_ralt+e"},
        {"seat_general", "v_emergency_exit", "kb1_ralt+x"},
        {"spaceship_hud", "v_starmap", "kb1_f3"},
        {"spaceship_hud", "visor_wipe", "kb1_v"},
        {"spaceship_radar", "v_invoke_ping", "js1_button10"},
    };
    std::vector<std::pair<const char*, const char*>> settings = {
        {"AudioMasterVolume", "1"}, {"AudioMusicVolume", "0.8"}, {"FOV", "90"},
        {"HeadtrackingToggle", "0"}, {"MouseSensitivity", "0.5"}, {"SpeedThrottleDefaultFixedSpeed", "0"},
    };
    const std::string keybinds = "client\\0\\Profiles\\default\\actionmaps.xml";
    const std::string attributes = "client\\0\\Profiles\\default\\attributes.xml";
    const std::string layout = "client\\0\\controls\\mappings\\layout_T16000M_exported.xml";
    const std::string pilot = "client\\0\\CustomCharacters\\Pilot.chf";
    const std::string scout = "client\\0\\CustomCharacters\\Scout.chf";
    using Files = std::map<std::string, std::string>;

    std::vector<Files> live(5);
    live[0] = {{keybinds, shotKeybinds(mine)}, {attributes, shotSettings(settings)}, {pilot, shotCharacter("Pilot", 3)}};
    live[1] = live[0];
    live[1][layout] = shotLayout("T16000M", mine);
    const std::vector<ShotBind> mine3 = shotChanged(mine, {{"spaceship_mining", "v_increase_mining_throttle", "js1_hat1_right"},
                                                           {"spaceship_mining", "v_decrease_mining_throttle", "js1_hat1_left"},
                                                           {"seat_general", "v_toggle_mining_mode", "kb1_lalt+m"}});
    settings[1].second = "0.4";
    live[2] = live[1];
    live[2][keybinds] = shotKeybinds(mine3);
    live[2][attributes] = shotSettings(settings);
    live[3] = live[2];
    live[3][scout] = shotCharacter("Scout", 11);
    const std::vector<ShotBind> mine5 = shotChanged(mine3, {{"spaceship_power", "v_power_toggle_shields", "kb1_ralt+s"},
                                                            {"spaceship_targeting", "v_target_remove_all_pins", "js1_button11"}});
    settings[2].second = "100";
    live[4] = live[3];
    live[4][keybinds] = shotKeybinds(mine5);
    live[4][attributes] = shotSettings(settings);
    settings[1].second = "0.8";
    settings[2].second = "90";
    std::vector<ShotBind> reset;
    for (const ShotBind& b : mine) {
        if (!std::strcmp(b.action, "v_strafe_forward") || !std::strcmp(b.action, "v_power_toggle")) reset.push_back(b);
    }
    const std::vector<Files> ptu = {{{keybinds, shotKeybinds(mine)}, {attributes, shotSettings(settings)}},
                                    {{keybinds, shotKeybinds(reset)}, {attributes, shotSettings(settings)}}};

    auto put = [&](const std::filesystem::path& user, const Files& files) {
        for (const auto& f : files) {
            std::string rel = f.first;
            std::replace(rel.begin(), rel.end(), '\\', '/');
            const std::filesystem::path p = user / rel;
            std::filesystem::create_directories(p.parent_path(), ec);
            std::ofstream(p, std::ios::binary) << f.second;
        }
    };
    BlackboxShot out;
    out.game = base / "StarCitizen" / "LIVE";
    out.backups = base / "backups";
    put(out.game / "user", live.back());
    put(base / "StarCitizen" / "PTU" / "user", ptu.back());
    // played last: LIVE 25 minutes ago, PTU before it
    const auto written = std::filesystem::file_time_type::clock::now();
    std::filesystem::last_write_time(out.game / "user/client/0/Profiles/default/actionmaps.xml",
                                     written - std::chrono::minutes(25), ec);
    std::filesystem::last_write_time(base / "StarCitizen/PTU/user/client/0/Profiles/default/actionmaps.xml",
                                     written - std::chrono::minutes(50), ec);

    // what Blackbox itself wrote into each backup-info.txt (its diff of the
    // files against the backup before)
    struct Made {
        const char* channel;
        const Files* files;
        long long age;
        const char *reason, *summary, *detail, *flag;
        bool kept;
        int binds;
    };
    const long long minute = 60 * 1000, hour = 60 * minute, day = 24 * hour;
    const Made made[] = {
        {"LIVE", &live[0], 6 * day + 2 * hour, "start", "First backup", "", "", false, 24},
        {"LIVE", &live[1], 2 * day + 5 * hour, "manual", "1 layout", "Layout \"T16000M\" (new)", "", true, 24},
        {"LIVE", &live[2], day + 3 * hour, "game-exit", "3 keybinds, 1 game setting",
         "Decrease Mining Laser Power \xC2\xB7 T.16000M: Button 9 \xE2\x86\x92 Hat 1 left   (+3 more)", "", false, 24},
        {"LIVE", &live[3], 3 * hour + 10 * minute, "change", "1 character", "Character \"Scout\" (new)", "", false, 24},
        {"LIVE", &live[4], 25 * minute, "while-playing", "2 keybinds, 1 game setting",
         "Toggle Power - Shields \xC2\xB7 Keyboard: Right Alt + O \xE2\x86\x92 Right Alt + S   (+2 more)", "", false, 25},
        {"PTU", &ptu[0], 3 * day, "start", "First backup", "", "", false, 24},
        {"PTU", &ptu[1], 50 * minute, "while-playing", "22 keybinds",
         "Map \xC2\xB7 Keyboard: F3 \xE2\x86\x92 F2 (default)   (+21 more)", "reset", false, 2},
    };
    for (const Made& m : made) {
        const long long at = now - m.age;
        const std::time_t t = static_cast<std::time_t>(at / 1000);
        std::tm local{}, utc{};
        localtime_s(&local, &t);
        gmtime_s(&utc, &t);
        char id[32], created[48];
        std::strftime(id, sizeof id, "%Y-%m-%d_%H-%M-%S", &local);
        std::strftime(created, sizeof created, "%Y-%m-%dT%H:%M:%S", &utc);
        const std::filesystem::path folder = out.backups / m.channel / id;
        put(folder / "user", *m.files);
        GF::Set set;
        int characters = 0;
        for (const auto& f : *m.files) {
            set[f.first].data = f.second;
            if (GF::kindOf(f.first) == GF::Kind::Character) characters++;
        }
        const GF::Hashes h = GF::hashesOf(set);
        char ms[16];
        std::snprintf(ms, sizeof ms, ".%03d0000Z", static_cast<int>(at % 1000));
        std::ofstream info(folder / "backup-info.txt", std::ios::binary);
        info << "# SC Blackbox. The game files are in the \"user\" folder next to this file.\r\n"
             << "created=" << created << ms << "\r\nchannel=" << m.channel << "\r\nsource=\r\nreason=" << m.reason
             << "\r\nrestoredfrom=\r\nrestoredparts=\r\nsummary=" << m.summary << "\r\ndetail=" << m.detail
             << "\r\nflag=" << m.flag << "\r\nkept=" << (m.kept ? "1" : "0") << "\r\nbinds=" << m.binds
             << "\r\nallhash=" << h.all << "\r\nkeybindhash=" << h.keybinds << "\r\ncharacters=" << characters << "\r\n";
        if (!std::strcmp(m.channel, "LIVE")) {
            out.liveNewest = id;
            if (m.kept) out.liveKept = id;
        }
    }
    return out;
}

namespace SCMiner::dev_detail {

int ShotRun::shootPluginsAlone(const char* from) {
    namespace P = SCMiner::Plugins;
    std::filesystem::remove_all(data / "plugins", ec);
    std::filesystem::create_directories(data / "plugins", ec);
    for (const auto& entry : std::filesystem::directory_iterator(from, ec)) {
        if (!std::filesystem::exists(entry.path() / "plugin.json")) continue;   // the repository's tools and all
        std::filesystem::copy(entry.path(), data / "plugins" / entry.path().filename(),
                              std::filesystem::copy_options::recursive, ec);
        if (ec) std::cout << "plugin not copied: " << ec.message() << std::endl;
    }
    std::filesystem::remove_all(data / "plugin_data", ec);
    const long long now = (long long)std::time(nullptr) * 1000;
    const long long hour = 3600LL * 1000, day = 24 * hour;
    {
        std::filesystem::create_directories(data / "plugin_data", ec);
        std::ofstream out(data / "plugin_data" / "wikelo.json", std::ios::binary);
        out << "{\"since\":" << now - 30 * day << ",\"session\":" << now - 2 * hour
            << ",\"inv\":{\"Monolith Armor Legs\":1,\"Monolith Armor Arms\":1,\"Monolith Armor Core\":1,"
               "\"Monolith Helmet\":1,\"Vanduul Metal\":6,\"Saldynium (Ore)\":25,\"Carinite (Pure)\":2,"
               "\"Antium Core\":1,\"Antium Helmet\":1,\"Antium Legs\":1,\"Antium Arms\":1,\"Wikelo Favor\":3,"
               "\"Vendetta HMG\":1,\"ASD Secure Drive\":4,\"Zenith Laser Sniper Rifle\":1}"
            << ",\"done\":{\"TheCollector_apar_hmg\":{\"n\":1,\"last\":" << now - 8 * day
            << "},\"TheCollector_Favours_CouncilScrip\":{\"n\":3,\"last\":" << now - 8 * day
            << "},\"TheCollector_Intro\":{\"n\":1,\"last\":" << now - 120 * day << "}}"
            << ",\"missions\":{\"a3087271-8cb9-4af0-8519-d02f49806953\":{\"trade\":\"TheCollector_GreyHeavyCombatArmour\","
               "\"title\":\"Monolith Armor Very Smooth\",\"accepted\":" << now - 90 * 60 * 1000 << ",\"seen\":" << now - 2 * hour
            << ",\"parts\":{\"dropoff_0\":{\"name\":\"Monolith Armor Legs\",\"need\":1,\"handed\":" << now - 40 * 60 * 1000
            << "},\"dropoff_1\":{\"name\":\"Monolith Armor Arms\",\"need\":1,\"handed\":" << now - 40 * 60 * 1000
            << "},\"dropoff_2\":{\"name\":\"Monolith Armor Core\",\"need\":1},\"dropoff_3\":{\"name\":\"Monolith Helmet\","
               "\"need\":1},\"dropoff_4\":{\"name\":\"Monolith Backpack\",\"need\":1},\"dropoff_5\":{\"name\":\"Vanduul Metal\","
               "\"need\":10},\"dropoff_6\":{\"name\":\"Saldynium (Ore)\",\"need\":25}}},"
               "\"4abc0769-bf25-4d0a-820b-148de0bb3f56\":{\"trade\":\"TheCollector_apar_hmg\",\"title\":\"Too Much Gun\","
               "\"accepted\":" << now - 8 * day - hour << ",\"ended\":\"complete\",\"endedAt\":" << now - 8 * day
            << ",\"parts\":{}}}}";
    }
    // ...and Blackbox on a made-up game folder and backups of the run's own
    const BlackboxShot blackbox = blackboxShotFolders(data / "blackbox", now);
    P::Host host(data / "plugins", data / "plugin_data", BEDROCK_VERSION, P::trustedKeys(), true);
    host.setGameFolder(blackbox.game);
    host.setBackupRoot(blackbox.backups);
    host.load();
    // its first look at the files, as when Bedrock starts: nothing new to
    // back up, PTU's reset noticed
    host.runTimers(true);
    std::string clickNext;   // a click in a plugin's window, for its next draw
    gui.setPluginCallbacks(
        [&](const std::string& id, P::UiState& state) {
            SCMiner::MinerGUI::PluginView view;
            P::Plugin* p = host.plugin(id);
            if (!p) return view;
            if (!clickNext.empty()) {
                // answered, and the window drawn once more, as after a real one
                state.clicked = clickNext;
                clickNext.clear();
                host.draw(id, state);
            }
            view.items = host.draw(id, state);
            view.title = p->title();
            view.subtitle = p->subtitle();
            return view;
        },
        [](const std::string&, const std::string&) {});
    std::vector<SCMiner::MinerGUI::PluginEntry> list;
    for (const auto& info : host.found()) {
        SCMiner::MinerGUI::PluginEntry e;
        e.id = info.id;
        e.name = info.name;
        e.version = info.version;
        e.description = info.description;
        e.installed = true;
        e.problem = info.problem;
        e.icon = info.icon;
        const P::Plugin* p = host.plugin(info.id);
        e.running = p && p->running();
        if (p && !e.running && info.problem.empty()) e.error = p->error();
        e.offered = info.version;
        list.push_back(e);
        std::cout << "plugin " << info.id << ": " << (e.running ? "running" : e.problem + e.error) << std::endl;
    }
    gui.setPlugins(list, "");
    gui.openPlugin("");
    pump();
    if (gui.pluginsWindow()) shoot(gui.pluginsWindow(), "plugins_list.png", true);
    gui.pluginStateForShot("wikelo", {"t:TheCollector_GreyHeavyCombatArmour"}, {}, {});
    gui.openPlugin("wikelo");
    pump();
    if (gui.pluginsWindow()) shoot(gui.pluginsWindow(), "plugin_wikelo_trades.png", true);
    gui.pluginStateForShot("wikelo", {}, {{"filter", 1}}, {{"find", "antium"}});
    pump();
    if (gui.pluginsWindow()) shoot(gui.pluginsWindow(), "plugin_wikelo_search.png", true);
    gui.pluginStateForShot("wikelo", {}, {{"tab", 2}, {"items", 1}}, {});
    pump();
    if (gui.pluginsWindow()) shoot(gui.pluginsWindow(), "plugin_wikelo_inventory.png", true);
    gui.pluginStateForShot("wikelo", {"m:" + std::to_string(now - 90 * 60 * 1000) + ":TheCollector_GreyHeavyCombatArmour"},
                           {{"tab", 3}}, {});
    pump();
    if (gui.pluginsWindow()) shoot(gui.pluginsWindow(), "plugin_wikelo_log.png", true);
    gui.togglePlugins();
    pump();
    // ...and the main window, the plugin on its rail
    shoot(gui.windowHandle(), "plugins_header.png");
    // ...and the list and Wikelo as pages of the main window, as the
    // rail opens them
    using Rail = SCMiner::MinerGUI::RailItem;
    gui.railPickForShot(Rail::Plugins);
    pump();
    shoot(gui.windowHandle(), "main_page_plugins.png");
    gui.pluginStateForShot("wikelo", {"t:TheCollector_GreyHeavyCombatArmour"}, {}, {});
    gui.railPickForShot(Rail::Plugin, "wikelo");
    pump();
    shoot(gui.windowHandle(), "main_page_wikelo.png");
    // ...and a trade whose parts have long names, on the page's 480 px
    gui.pluginStateForShot("wikelo", {"t:TheCollector_Vehicle_Medium_F7_MK2"}, {}, {{"find", "navy f7"}});
    pump();
    shoot(gui.windowHandle(), "main_page_wikelo_long.png");
    // Blackbox: LIVE's backups, the newest open
    if (host.plugin("blackbox")) {
        const std::string newest = "b:" + blackbox.liveNewest, kept = "b:" + blackbox.liveKept;
        gui.pluginStateForShot("blackbox", {newest}, {{"channel", 1}}, {});
        gui.railPickForShot(Rail::Plugin, "blackbox");
        pump();
        shoot(gui.windowHandle(), "main_page_blackbox.png");
        // ...what changed in it
        clickNext = "show:" + blackbox.liveNewest;
        gui.pluginStateForShot("blackbox", {newest}, {{"channel", 1}}, {});
        pump();
        shoot(gui.windowHandle(), "main_page_blackbox_changes.png");
        clickNext = "show:" + blackbox.liveNewest;
        gui.pluginStateForShot("blackbox", {newest}, {{"channel", 1}}, {});
        // ...restoring the kept one: the part as first picked, before the button
        clickNext = "restore:" + blackbox.liveKept;
        gui.pluginStateForShot("blackbox", {kept}, {{"channel", 1}}, {});
        pump();
        shoot(gui.windowHandle(), "main_page_blackbox_restore.png");
        clickNext = "cancel:" + blackbox.liveKept;
        gui.pluginStateForShot("blackbox", {kept}, {{"channel", 1}}, {});
        // ...and PTU, whose keybinds were reset
        gui.pluginStateForShot("blackbox", {}, {{"channel", 2}}, {});
        pump();
        shoot(gui.windowHandle(), "main_page_blackbox_reset.png");
    }
    // Hauling: the five routes, the best open; a commodity's terminals; a
    // ship looked for - on a made-up UEX list
    if (host.plugin("hauling")) {
        const long long at = now / 1000;
        std::string rows;
        const auto line = [&](const char* commodity, const char* terminal, int id, double buy, double sell, int scuBuy,
                              int stockBuy, int stockSell, const char* boxes, int hoursAgo) {
            if (!rows.empty()) rows += ",";
            rows += std::string("{\"id_terminal\":") + std::to_string(id) + ",\"terminal_name\":\"" + terminal +
                    "\",\"commodity_name\":\"" + commodity + "\",\"price_buy\":" + std::to_string(buy) +
                    ",\"price_sell\":" + std::to_string(sell) + ",\"scu_buy\":" + std::to_string(scuBuy) +
                    ",\"status_buy\":" + std::to_string(stockBuy) + ",\"scu_sell_stock\":" +
                    std::to_string(stockSell * 40) + ",\"status_sell\":" + std::to_string(stockSell) +
                    ",\"container_sizes\":\"" + boxes + "\",\"date_modified\":" + std::to_string(at - hoursAgo * 3600) + "}";
        };
        const char* all = "1,2,4,8,16,24,32";
        line("Laranite", "Shubin Mining SAL-5", 1, 2410, 0, 640, 5, 0, all, 3);
        line("Laranite", "Area18", 2, 0, 3105, 0, 0, 2, all, 5);
        line("Laranite", "Ruin Station", 3, 0, 3380, 0, 0, 1, all, 9);
        line("Laranite", "Orison", 4, 0, 2990, 0, 0, 4, all, 2);
        line("Agricium", "ArcCorp Mining Area 045", 5, 2380, 0, 180, 3, 0, "8,16,24,32", 4);
        line("Agricium", "Lorville", 6, 0, 2795, 0, 0, 2, all, 6);
        line("Quartz", "Checkmate", 3, 155, 0, 960, 6, 0, all, 1);
        line("Quartz", "Area18", 2, 0, 375, 0, 0, 3, all, 7);
        line("Medical Supplies", "Port Tressler", 7, 1830, 0, 410, 4, 0, "1,2,4,8,16", 2);
        line("Medical Supplies", "Ruin Station", 3, 0, 2402, 0, 0, 1, all, 3);
        line("Titanium", "Lorville", 6, 790, 0, 2400, 6, 0, all, 2);
        line("Titanium", "Orbituary", 8, 0, 1012, 0, 0, 3, all, 8);
        line("Gold", "Pyro Gateway", 9, 5900, 0, 96, 2, 0, all, 12);
        line("Gold", "Area18", 2, 0, 6630, 0, 0, 2, all, 4);
        line("Laranite", "Rod's Fuel 'N Supplies", 10, 2350, 0, 300, 3, 0, all, 6);
        // ...and a good UEX marks illegal
        line("Altruciatoxin", "Rod's Fuel 'N Supplies", 10, 880, 0, 1200, 4, 0, all, 5);
        line("Altruciatoxin", "Ruin Station", 3, 0, 1260, 0, 0, 2, all, 8);
        const std::string commodities =
            "{\"status\":\"ok\",\"data\":[{\"id\":4,\"name\":\"Altruciatoxin\",\"is_illegal\":1}]}";
        const std::string terminals = "{\"status\":\"ok\",\"data\":["
            "{\"id\":1,\"star_system_name\":\"Stanton\",\"planet_name\":\"microTech\",\"moon_name\":\"Calliope\"},"
            "{\"id\":2,\"star_system_name\":\"Stanton\",\"planet_name\":\"ArcCorp\"},"
            "{\"id\":3,\"star_system_name\":\"Pyro\",\"planet_name\":\"Pyro VI\"},"
            "{\"id\":4,\"star_system_name\":\"Stanton\",\"planet_name\":\"Crusader\"},"
            "{\"id\":5,\"star_system_name\":\"Stanton\",\"planet_name\":\"ArcCorp\",\"moon_name\":\"Wala\"},"
            "{\"id\":6,\"star_system_name\":\"Stanton\",\"planet_name\":\"Hurston\"},"
            "{\"id\":7,\"star_system_name\":\"Stanton\",\"planet_name\":\"microTech\"},"
            "{\"id\":8,\"star_system_name\":\"Stanton\",\"planet_name\":\"ArcCorp\"},"
            "{\"id\":9,\"star_system_name\":\"Pyro\",\"orbit_name\":\"Pyro Gateway\",\"space_station_name\":\"Pyro Gateway\"},"
            "{\"id\":10,\"star_system_name\":\"Pyro\",\"planet_name\":\"Pyro I\"}]}";
        auto prices = std::make_shared<SCMiner::UexPrices>();
        std::string why;
        prices->read("{\"status\":\"ok\",\"data\":[" + rows + "]}", terminals, at, why, commodities);
        auto vehicles = std::make_shared<std::vector<SCMiner::UexVehicle>>();
        SCMiner::readUexVehicles(
            "{\"status\":\"ok\",\"data\":["
            "{\"name\":\"Freelancer MAX\",\"name_full\":\"MISC Freelancer MAX\",\"scu\":120,\"container_sizes\":\"1,2,4,8,16,24,32\"},"
            "{\"name\":\"Freelancer\",\"name_full\":\"MISC Freelancer\",\"scu\":66,\"container_sizes\":\"1,2,4,8,16\"},"
            "{\"name\":\"Freelancer DUR\",\"name_full\":\"MISC Freelancer DUR\",\"scu\":36,\"container_sizes\":\"1,2,4,8,16\"},"
            "{\"name\":\"Cutlass Black\",\"name_full\":\"Drake Cutlass Black\",\"scu\":46,\"container_sizes\":\"1,2,4,8,16\"},"
            "{\"name\":\"Galaxy\",\"name_full\":\"RSI Galaxy\",\"scu\":468,\"container_sizes\":null}]}",
            *vehicles, why);
        host.setUex(prices, at - 20 * 60, vehicles);
        {
            std::ofstream out(data / "plugin_data" / "hauling.json", std::ios::binary);
            out << "{\"scu\":120,\"money\":750000,\"ship\":\"MISC Freelancer MAX\",\"shipBoxes\":[1,2,4,8,16,24,32]}";
        }
        host.restart("hauling");   // (what it saved read again)
        gui.pluginStateForShot("hauling", {"r1"}, {}, {});
        gui.railPickForShot(Rail::Plugin, "hauling");
        pump();
        shoot(gui.windowHandle(), "main_page_hauling.png");
        gui.pluginStateForShot("hauling", {"c1"}, {{"tab", 2}}, {{"find", "laranite"}});
        pump();
        shoot(gui.windowHandle(), "main_page_hauling_commodity.png");
        // ...an illegal good's: its heading and its terminals' cards marked
        gui.pluginStateForShot("hauling", {"buy", "sell"}, {{"tab", 2}}, {{"find", "altruc"}});
        pump();
        shoot(gui.windowHandle(), "main_page_hauling_commodity_illegal.png");
        gui.pluginStateForShot("hauling", {}, {}, {{"ship", "freelancer"}});
        pump();
        shoot(gui.windowHandle(), "main_page_hauling_ship.png");
        // ...a ship that takes other modules: the Galaxy, its Cargo Module
        // fitted - the one that carries most, none picked yet
        {
            std::ofstream out(data / "plugin_data" / "hauling.json", std::ios::binary);
            out << "{\"scu\":792,\"money\":750000,\"ship\":\"RSI Galaxy\"}";
        }
        host.restart("hauling");
        gui.pluginStateForShot("hauling", {"r1"}, {}, {});
        pump();
        shoot(gui.windowHandle(), "main_page_hauling_galaxy.png");
        // ...in the game: sitting in a Freelancer MAX, the wallet's money,
        // and what hauling brought this session
        {
            auto who = std::make_shared<SCMiner::Plugins::Player>();
            who->walletKnown = true;
            who->balance = 1184250;
            who->updated = at;
            who->sessionFrom = at - 2 * 3600;
            who->sessionStart = 902500;
            who->changes = {{at - 5400, -286800, 615700, "Bought 120 SCU Laranite \xC2\xB7 Shubin Mining SAL-5", "Commodities"},
                            {at - 3000, 405600, 1021300, "Sold 120 SCU Laranite \xC2\xB7 Ruin Station", "Commodities"},
                            {at - 600, 162950, 1184250, "Contract: Crash the Party", "Contracts"}};
            who->seatKnown = true;
            who->pilot = true;
            who->shipClass = "MISC_Freelancer_MAX";
            who->shipName = "MISC Freelancer MAX";
            host.setPlayer(who);
        }
        {
            std::ofstream out(data / "plugin_data" / "hauling.json", std::ios::binary);
            out << "{\"scu\":66,\"money\":750000,\"ship\":\"MISC Freelancer\",\"shipBoxes\":[1,2,4,8,16]}";
        }
        host.restart("hauling");
        gui.pluginStateForShot("hauling", {"session"}, {}, {});
        pump();
        shoot(gui.windowHandle(), "main_page_hauling_game.png");
        // ...and on a phone, its own view
        gui.phonePluginForShot("hauling");
        shootPhone(SCMiner::PhoneServer::View::Plugin, 1170, "phone_hauling.png");
        host.setPlayer(nullptr);
    }
    // the list with Blackbox's Show box unticked: off the rail
    for (auto& e : list) e.shown = e.id != "blackbox";
    gui.setPlugins(list, "");
    gui.railPickForShot(Rail::Plugins);
    pump();
    shoot(gui.windowHandle(), "main_page_plugins_hidden.png");
    gui.railPickForShot(Rail::Scan);
    pump();
    // the rail rearranged: Wallet held and dragged up between Scan and
    // Refinery, then let go there; a plugin dragged to the top of theirs
    for (auto& e : list) e.shown = true;
    gui.setPlugins(list, "");
    pump();
    gui.railDragForShot("wallet", "refinery", false);
    pump();
    shoot(gui.windowHandle(), "main_page_rail_drag.png");
    gui.railDragForShot("wallet", "refinery", true);
    pump();
    gui.railDragForShot("plugin:" + list.back().id, "plugin:" + list.front().id, true);
    pump();
    shoot(gui.windowHandle(), "main_page_rail_order.png");
    gui.setRailOrder({});
    pump();
    // an update on the server for Wikelo (its version a step on): the list
    // with its Update button, and the rail's Plugins with the count
    for (auto& e : list) {
        if (e.id != "wikelo") continue;
        const size_t dot = e.version.rfind('.');
        const std::string head = dot == std::string::npos ? std::string() : e.version.substr(0, dot + 1);
        e.offered = head + std::to_string(std::atoi(e.version.c_str() + head.size()) + 1);
    }
    gui.setPlugins(list, "");
    gui.railPickForShot(Rail::Plugins);
    pump();
    shoot(gui.windowHandle(), "main_page_plugins_update.png");
    for (auto& e : list) e.offered = e.version;
    gui.setPlugins(list, "");
    gui.railPickForShot(Rail::Scan);
    pump();
    return 0;
}

}  // namespace SCMiner::dev_detail

#endif  // BEDROCK_DEV_TOOLS || !_WIN32
