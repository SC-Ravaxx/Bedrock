// Shots of the Wallet page: the balance while the game runs, with the
// day's course and changes, and on the PTU; History, an earlier day looked
// at there and one past midnight; the game closed; Game Telemetry off; the
// game loading; nothing yet; a day of many changes, at the top and scrolled
// to its end; and the rail's balance in red on the scan page. The figures
// are made up.
#if defined(BEDROCK_DEV_TOOLS) || !defined(_WIN32)

#include "DevSwitch.h"
#include "MinerGUI.h"
#include "Wallet.h"
#include "WalletActivity.h"
#include "WalletGoal.h"
#include "WhereToBuy.h"
#include "RefineryOrders.h"
#include "UexPrices.h"

#include <Windows.h>
#include <opencv2/opencv.hpp>

#include <ctime>
#include <iostream>
#include <memory>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "ShotRun.h"

namespace SCMiner::dev_detail {

namespace {

// A local time on a day of November 2026, whatever the run's time zone
long long at(int day, int hour, int minute) {
    std::tm t{};
    t.tm_year = 2026 - 1900;
    t.tm_mon = 10;
    t.tm_mday = day;
    t.tm_hour = hour;
    t.tm_min = minute;
    t.tm_isdst = -1;
    return (long long)std::mktime(&t);
}

struct Made {
    int minute;
    long long delta;
    const char* what;
};

Wallet::Session session(int day, int fromH, int fromM, int toH, int toM, long long first,
                        const std::vector<Made>& changes) {
    Wallet::Session s;
    s.game = at(day, fromH, fromM) - 120;
    s.from = at(day, fromH, fromM);
    s.to = at(day, toH, toM);
    s.first = first;
    long long balance = first;
    for (const Made& c : changes) {
        Wallet::Change change;
        change.at = s.from + c.minute * 60LL;
        change.delta = c.delta;
        change.what = c.what ? c.what : "";
        balance += c.delta;
        change.balance = balance;
        s.changes.push_back(change);
    }
    return s;
}

// The standard day without its first session: a panel open under the evening's changes would push that session's sale
// onto the window's edge, its figures cut there - which the text check takes for a fault
std::vector<Wallet::Session> withoutAfternoon(const std::vector<Wallet::Session>& standard) {
    std::vector<Wallet::Session> sessions = standard;
    std::erase_if(sessions, [](const Wallet::Session& s) {
        return s.changes.size() == 1 && s.changes[0].what.rfind("Sold 2 SCU Gold", 0) == 0;
    });
    return sessions;
}

// The Day tab's changes up close: the KIND panel open on the unknown change, a kind set, the sales checked against
// UEX (one the best, one under it); the standard day afterwards
void shootWalletLabels(ShotRun& run, const std::vector<Wallet::Session>& standard, long long now) {
    using V = MinerGUI::WalletView;
    std::vector<Wallet::Session> sessions = withoutAfternoon(standard);
    const auto put = [&](const std::vector<Wallet::Session>& list) {
        V view;
        view.mode = V::Live;
        view.sessions = list;
        view.now = now;
        run.gui.setWallet(view);
    };
    Wallet::Change& unknown = sessions.back().changes.back();   // the evening's last: nothing in the log
    put(sessions);
    run.gui.walletPageForShot(0, -1);
    run.gui.walletOpenForShot(unknown.at);
    run.pump();
    run.shoot(run.gui.windowHandle(), "main_page_wallet_kind.png");
    unknown.what = "Fuel and repair";
    put(sessions);
    run.pump();
    run.shoot(run.gui.windowHandle(), "main_page_wallet_kind_set.png");
    run.gui.walletOpenForShot(0);
    sessions = standard;   // (the whole day again, the kind set above undone)
    for (Wallet::Session& s : sessions) {
        for (Wallet::Change& c : s.changes) {
            if (c.what.rfind("Sold 35 SCU Quantainium", 0) == 0) c.sale = {0, "Stanton", "ARC-L1"};
            if (c.what.rfind("Sold 2 SCU Gold", 0) == 0) c.sale = {4, "Stanton", "CRU-L1"};
        }
    }
    put(sessions);
    run.pump();
    run.shoot(run.gui.windowHandle(), "main_page_wallet_sale_check.png");
    put(standard);
}

// The SPLIT panel: the evening's sale open among three, its station's refinery bill ticked off first (the approved
// mockup); Copy pressed; a contract's reward open, no bill to take off. The standard day afterwards.
void shootWalletSplit(ShotRun& run, const std::vector<Wallet::Session>& standard, long long now) {
    MinerGUI::WalletView view;
    view.mode = MinerGUI::WalletView::Live;
    view.sessions = withoutAfternoon(standard);
    view.now = now;
    for (Wallet::Change& c : view.sessions.back().changes) {
        // (the sale's check against UEX, as the mockup shows it)
        if (c.what.rfind("Sold 35 SCU Quantainium", 0) == 0) c.sale = {0, "Stanton", "ARC-L1"};
    }
    run.gui.setWallet(view);
    const auto atOf = [&](const char* head) {
        for (const Wallet::Change& c : view.sessions.back().changes) {
            if (c.what.rfind(head, 0) == 0) return c.at;
        }
        return 0LL;
    };
    run.gui.walletPageForShot(0, -1);
    run.gui.walletOpenForShot(atOf("Sold 35 SCU Quantainium"));
    run.gui.walletSplitForShot(3, false);
    run.pump();
    run.shoot(run.gui.windowHandle(), "main_page_wallet_split.png");
    run.gui.walletSplitForShot(3, true);
    run.pump();
    run.shoot(run.gui.windowHandle(), "main_page_wallet_split_copied.png");
    run.gui.walletOpenForShot(atOf("Contract: Crash the Party"));
    run.gui.walletSplitForShot(3, false);
    run.pump();
    run.shoot(run.gui.windowHandle(), "main_page_wallet_split_nobill.png");
    run.gui.walletOpenForShot(0);
    run.gui.walletSplitForShot(SPLIT_PLAYERS_MIN, false);
    view.sessions = standard;
    run.gui.setWallet(view);
}

// The savings goal (WalletGoalCard.cpp) on the standard day: the mockup's Drake Golem set, also on a phone; the
// picker on Ship, Gear and Amount; a goal the balance has passed; none. UEX's answers made up from the fields it
// sends (ships: 19 Dec 2026), two shops a ship. Afterwards no goal, no ships, the gear shops as they were.
void shootWalletGoal(ShotRun& run) {
    const std::tuple<int, const char*, long long> SHIPS[] = {
        {168, "Greycat ROC", 172000},       {251, "Drake Golem", 1476000},  {148, "MISC Prospector", 2061000},
        {122, "Argo MOLE", 5130000},        {201, "Drake Vulture", 2296000}, {151, "Argo RAFT", 1610000}};
    std::string rows;
    int row = 0;
    for (const auto& [id, name, price] : SHIPS) {
        for (const auto& [shop, more] : {std::pair<const char*, long long>{"New Deal Lorville", 0},
                                         std::pair<const char*, long long>{"Teach's Levski", 104000}}) {
            rows += std::string(rows.empty() ? "" : ",") + "{\"id\":" + std::to_string(++row) +
                    ",\"id_vehicle\":" + std::to_string(id) + ",\"id_terminal\":149,\"price_buy\":" +
                    std::to_string(price + more) + ",\"date_added\":1755382472,\"date_modified\":1794520587," +
                    "\"vehicle_name\":\"" + name + "\",\"terminal_name\":\"" + shop + "\"}";
        }
    }
    auto ships = std::make_shared<std::vector<GoalItem>>();
    std::string why;
    if (!readUexShipPrices("{\"status\":\"ok\",\"http_code\":200,\"data\":[" + rows + "],\"message\":\"\"}", *ships, why)) {
        std::cout << "wallet goal ships: " << why << std::endl;
    }
    // ...and the Gear page's shops for a few of its items
    std::string items;
    for (const auto& [item, price] : std::vector<std::pair<const char*, int>>{
             {"Helix II Mining Laser", 108000}, {"Arbor MH2 Mining Laser", 74250}, {"Surge Module", 61800},
             {"Rieger-C3 Module", 48400}, {"FLTR-XL Module", 35200}, {"BoreMax", 24600}, {"OptiMax", 18900}}) {
        items += std::string(items.empty() ? "" : ",") + "{\"item_name\":\"" + item + "\",\"price_buy\":" +
                 std::to_string(price) + ",\"terminal_name\":\"Refinery Shop - ARC-L1\",\"star_system_name\":" +
                 "\"Stanton\",\"date_modified\":1794096000}";
    }
    auto gear = std::make_shared<UexShops>();
    if (!gear->read("{\"status\":\"ok\",\"data\":[" + items + "]}", why)) std::cout << "wallet goal gear: " << why << std::endl;
    const std::shared_ptr<const UexShops> gearBefore = run.gui.gearShopsForShot();
    run.gui.setGearShops(gear, "");
    run.gui.setWalletGoalShips(ships, "");

    WalletGoal golem;
    golem.kind = GoalKind::Ship;
    golem.name = "Drake Golem";
    golem.price = 1476000;
    golem.uexId = 251;
    run.gui.walletGoalForShot(golem);
    run.gui.walletPageForShot(0, -1);
    run.pump();
    run.shoot(run.gui.windowHandle(), "main_page_wallet_goal.png");
    run.shootPhone(SCMiner::PhoneServer::View::Wallet, 1170, "phone_wallet_goal.png");
    const std::pair<int, const wchar_t*> PICKS[] = {{0, L""}, {1, L""}, {2, L"1.5m"}};
    const char* const PICK_NAMES[] = {"main_page_wallet_goal_pick.png", "main_page_wallet_goal_gear.png",
                                      "main_page_wallet_goal_amount.png"};
    for (size_t i = 0; i < 3; i++) {
        run.gui.walletGoalPickForShot(true, PICKS[i].first, PICKS[i].second);
        run.pump();
        run.shoot(run.gui.windowHandle(), PICK_NAMES[i]);
    }
    // ...a ship list as long as UEX's (made-up prices), at its top and scrolled to its end: the rows whole at the
    // view's edges
    {
        const char* const MORE[] = {"Aegis Avenger Titan", "Anvil Arrow", "Argo MPUV Cargo",
                                    "Crusader Mercury Star Runner", "Drake Cutlass Black", "Drake Corsair",
                                    "MISC Freelancer", "MISC Hull A", "Origin 300i", "RSI Aurora MR",
                                    "RSI Constellation Andromeda", "Anvil Carrack", "Aegis Hammerhead",
                                    "Crusader C2 Hercules", "Drake Caterpillar", "MISC Reliant Kore", "Origin 400i",
                                    "RSI Zeus Mk II ES", "Anvil Valkyrie", "Aegis Vanguard Warden", "Crusader Spirit C1",
                                    "Drake Buccaneer", "MISC Starfarer", "Origin 600i Explorer"};
        auto many = std::make_shared<std::vector<GoalItem>>(*ships);
        for (int k = 0; k < (int)(sizeof(MORE) / sizeof(MORE[0])); k++) {
            many->push_back({MORE[k], 2400000 + 350000LL * k, 300 + k});
        }
        run.gui.setWalletGoalShips(many, "");
        run.gui.walletGoalPickForShot(true, 0, L"");
        run.pump();
        run.shoot(run.gui.windowHandle(), "main_page_wallet_goal_pick_long.png");
        run.gui.walletPageForShot(0, -1, 100000.0f);   // (held to the list's end when drawn)
        run.pump();
        run.shoot(run.gui.windowHandle(), "main_page_wallet_goal_pick_end.png");
        run.gui.setWalletGoalShips(ships, "");
    }
    run.gui.walletGoalPickForShot(false, 0, L"");
    WalletGoal roc = golem;
    roc.name = "Greycat ROC";
    roc.price = 172000;
    roc.uexId = 168;
    run.gui.walletGoalForShot(roc);
    run.pump();
    run.shoot(run.gui.windowHandle(), "main_page_wallet_goal_reached.png");
    run.gui.walletGoalForShot(WalletGoal());
    run.pump();
    run.shoot(run.gui.windowHandle(), "main_page_wallet_goal_none.png");
    run.gui.setWalletGoalShips(nullptr, "");
    run.gui.setGearShops(gearBefore, "");
}

}  // namespace

void ShotRun::shootWallet() {
    using V = MinerGUI::WalletView;
    // three evenings before - the 18th's in two goes, the 19th's on past
    // midnight - then today's: a short afternoon, and the evening going on:
    // bought, refined, sold
    std::vector<Wallet::Session> sessions;
    sessions.push_back(session(17, 17, 40, 20, 45, 128000, {{35, -2400, nullptr}, {80, 186400, nullptr}, {150, 36400, nullptr}}));
    sessions.push_back(session(18, 19, 2, 20, 0, 348400, {{12, -84000, nullptr}, {40, -4950, nullptr}}));
    sessions.push_back(session(18, 21, 35, 22, 20, 259450, {{20, 61300, nullptr}}));
    sessions.push_back(session(19, 20, 10, 24, 41, 320750,
                               {{42, 128240, nullptr}, {65, -2340, nullptr}, {141, 286400, nullptr}, {250, -61300, nullptr}}));
    sessions.push_back(session(20, 13, 10, 14, 5, sessions.back().last(),
                               {{25, 18400, "Sold 2 SCU Gold \xC2\xB7 ARC-L1 Wide Forest Station"}}));
    const long long today = sessions.back().last();
    sessions.push_back(session(20, 18, 5, 20, 41, today,
                               {{16, -4230, "Bought 30 \xC3\x97 P8-ARM Rifle Magazine (30 cap) \xC2\xB7 141 each"},
                                {42, -12600, "Refinery order \xC2\xB7 ARC-L1 Wide Forest Station"},
                                {87, 312880, "Sold 35 SCU Quantainium \xC2\xB7 ARC-L1 Wide Forest Station"},
                                {113, 25000, "Contract: Crash the Party"},
                                {121, -16338, "Insurance claim \xC2\xB7 Anvil F7C-M Super Hornet Mk II"},
                                {124, -7650, "Bought P4-AR Rifle"},
                                {129, -1150, nullptr}}));
    // two refinery orders still running, and what UEX says their metal fetches
    std::vector<RefineryOrder> orders(2);
    orders[0].station = "ARC-L1 Wide Forest Station";
    orders[0].number = 1;
    orders[0].parts = {{"Quantainium (Raw)", 612, 312}, {"Gold (Ore)", 553, 141}};
    orders[1].station = "ARC-L1 Wide Forest Station";
    orders[1].number = 2;
    orders[1].parts = {{"Laranite (Ore)", 480, 1210}};
    const auto prices = std::make_shared<UexPrices>();
    {
        const long long reported = (long long)std::time(nullptr) - 86400;
        const std::string terminals =
            "{\"status\":\"ok\",\"data\":[{\"id\":1,\"star_system_name\":\"Stanton\",\"planet_name\":\"ArcCorp\","
            "\"moon_name\":null,\"orbit_name\":\"ArcCorp Lagrange Point 1\",\"space_station_name\":"
            "\"ARC-L1 Wide Forest Station\"}]}";
        std::string rows;
        for (const auto& [commodity, price] : std::vector<std::pair<const char*, int>>{
                 {"Quantainium", 170000}, {"Gold", 26500}, {"Laranite", 9100}}) {
            if (!rows.empty()) rows += ",";
            rows += std::string("{\"id_terminal\":1,\"terminal_name\":\"ARC-L1\",\"commodity_name\":\"") + commodity +
                    "\",\"price_sell\":" + std::to_string(price) + ",\"status_sell\":1,\"date_modified\":" +
                    std::to_string(reported) + "}";
        }
        std::string why;
        prices->read("{\"status\":\"ok\",\"data\":[" + rows + "]}", terminals, reported + 86400, why);
    }
    gui.setRefineryOrders(orders);
    gui.setUexPrices(true, prices, (long long)std::time(nullptr) - 600, "");

    const auto put = [&](V::Mode mode, std::vector<Wallet::Session> list, long long now) {
        V view;
        view.mode = mode;
        view.sessions = std::move(list);
        view.now = now;
        gui.setWallet(view);
    };
    const long long now = at(20, 20, 41);
    put(V::Live, sessions, now);
    gui.walletPageForShot(0, -1);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet.png");
    shootWalletWindow();
    // ...the PTU's wallet: its channel beside the label
    {
        V view;
        view.mode = V::Live;
        view.sessions = sessions;
        view.now = now;
        view.channel = "PTU";
        gui.setWallet(view);
    }
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_ptu.png");
    put(V::Live, sessions, now);
    // Summary: the evening by kind, and an hour's worth
    gui.walletPageForShot(1, -1);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_summary.png");
    // ...and on a phone: its own view, on its own tab (the session's)
    shootPhone(SCMiner::PhoneServer::View::Wallet, 1170, "phone_wallet.png");
    // History: the evenings before; the 18th looked at
    gui.walletPageForShot(2, -1);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_history.png");
    gui.walletPageForShot(2, 1);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_earlier.png");
    // ...and the 19th, on past midnight
    gui.walletPageForShot(2, 2);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_midnight.png");
    // the changes up close: kinds by hand, sales checked, an income split among the crew
    shootWalletLabels(*this, sessions, now);
    shootWalletSplit(*this, sessions, now);
    // the savings goal
    shootWalletGoal(*this);
    // the game closed: the last day
    put(V::Closed, sessions, now);
    gui.walletPageForShot(0, -1);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_closed.png");
    // Game Telemetry off, the sessions before kept (today's afternoon too):
    // their last balance all the same, where to turn it on under it
    std::vector<Wallet::Session> before(sessions.begin(), sessions.end() - 1);
    put(V::Off, before, now);
    gui.walletPageForShot(0, -1);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_off.png");
    gui.walletPageForShot(2, -1);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_off_history.png");
    // the game running, its Game Telemetry server not started - the port
    // blocked: the last day's balance all the same, the warning under it
    {
        V view;
        view.mode = V::Refused;
        view.sessions = before;
        view.now = now;
        view.port = 2942;
        gui.setWallet(view);
    }
    gui.walletPageForShot(0, -1);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_blocked.png");
    // the game loading, the sessions before kept: the last one's course and
    // changes all the same, and its summary
    put(V::Waiting, before, now);
    gui.walletPageForShot(0, -1);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_waiting_last.png");
    gui.walletPageForShot(1, -1);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_waiting_summary.png");
    // the game loading; nothing at all yet
    put(V::Waiting, {}, now);
    gui.walletPageForShot(0, -1);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_waiting.png");
    put(V::Closed, {}, now);
    gui.walletPageForShot(0, -1);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_none.png");
    gui.walletPageForShot(2, -1);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_none_history.png");
    // an evening of many changes, the list longer than the window
    std::vector<Made> many;
    for (int i = 0; i < 16; i++) {
        many.push_back({8 + i * 9, (i % 3 == 2) ? 48250 + i * 1310 : -(1200 + i * 215),
                        (i % 3 == 2) ? "Sold 6 SCU Laranite \xC2\xB7 MIC-L1 Shallow Frontier Station" : nullptr});
    }
    std::vector<Wallet::Session> long_ = before;
    long_.push_back(session(20, 18, 5, 20, 41, today, many));
    put(V::Live, long_, now);
    gui.walletPageForShot(0, -1);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_long.png");
    gui.walletPageForShot(0, -1, 10000.0f);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_long_end.png");

    // the rail on the scan page: a day that has cost, in millions
    std::vector<Wallet::Session> down = before;
    down.push_back(session(20, 18, 5, 20, 41, 12480000, {{30, -38250, "Insurance claim"}}));
    put(V::Live, down, now);
    gui.railPickForShot(MinerGUI::RailItem::Scan);
    pump();
    shoot(gui.windowHandle(), "main_rail_wallet_down.png");

    put(V::Closed, {}, now);
    gui.setRefineryOrders({});
    gui.setUexPrices(true, nullptr, 0, "");
    gui.railPickForShot(MinerGUI::RailItem::Scan);
    pump();
}

namespace {

// Forty days of play to 20 November, made up: evenings with gaps between
// them, two days that cost (cargo bought and the ship lost; gear), a big day
// of Quantainium; the last week's days as the standard pictures have them.
// Days before November are November's days below 1 (0 the 31st of October).
std::vector<Wallet::Session> fortyDays() {
    const char* const ORE = "Sold 24 SCU Taranite \xC2\xB7 CRU-L1 Ambitious Dream Station";
    const char* const GOLD = "Sold 2 SCU Gold \xC2\xB7 ARC-L1 Wide Forest Station";
    const char* const QUANT = "Sold 35 SCU Quantainium \xC2\xB7 ARC-L1 Wide Forest Station";
    const char* const REFINE = "Refinery order \xC2\xB7 ARC-L1 Wide Forest Station";
    const char* const CONTRACT = "Contract: Crash the Party";
    const char* const AMMO = "Bought 30 \xC3\x97 P8-ARM Rifle Magazine (30 cap) \xC2\xB7 141 each";
    const char* const GEAR = "Bought FLTR-XL Module";
    struct Evening {
        int day, fromH, fromM, toH, toM;
        std::vector<Made> made;
    };
    const std::vector<Evening> evenings = {
        {-19, 19, 30, 22, 10, {{20, -9800, REFINE}, {95, 142600, ORE}, {120, -4230, AMMO}}},
        {-17, 20, 5, 21, 40, {{30, 25000, CONTRACT}, {70, 18400, GOLD}}},
        {-14, 14, 10, 18, 25, {{25, -12600, REFINE}, {180, 214560, ORE}, {200, -16900, GEAR}}},
        {-13, 19, 0, 20, 15, {{40, 18400, GOLD}, {60, -1150, nullptr}}},
        {-9, 19, 40, 23, 5, {{30, -24860, REFINE}, {150, 312880, QUANT}, {190, 25000, CONTRACT}}},
        {-8, 20, 0, 21, 10, {{20, -4230, AMMO}, {60, 96400, ORE}}},
        {-5, 18, 30, 21, 50, {{20, -12600, REFINE}, {160, 188300, ORE}}},
        {-3, 19, 15, 20, 40, {{50, 25000, CONTRACT}, {70, -4230, AMMO}}},
        {-1, 19, 0, 21, 30, {{25, -48000, "Insurance claim \xC2\xB7 Argo MOLE"}, {60, -38500, GEAR}, {90, -4230, AMMO},
                             {140, 6230, GOLD}}},
        {1, 15, 20, 19, 45, {{30, -24860, REFINE}, {200, 312880, QUANT}, {240, 143700, ORE}}},
        {4, 20, 30, 22, 0, {{40, 25000, CONTRACT}, {70, -9800, REFINE}}},
        {6, 13, 0, 22, 40, {{40, -37200, REFINE}, {300, 625760, QUANT}, {520, 646100, QUANT}, {560, 25000, CONTRACT}}},
        {7, 19, 0, 20, 0, {{20, -4230, AMMO}}},
        {9, 18, 0, 20, 30, {{30, -285900, "Bought 96 SCU Agricium \xC2\xB7 Area18 TDD"},
                            {110, -26500, "Insurance claim \xC2\xB7 Drake Caterpillar"}}},
        {11, 19, 45, 23, 20, {{30, -12600, REFINE}, {190, 214560, ORE}}},
        {12, 20, 10, 21, 0, {{35, 18400, GOLD}}},
        {17, 17, 40, 20, 45, {{35, -2400, AMMO}, {80, 186400, ORE}, {150, 36400, CONTRACT}}},
        {18, 19, 2, 20, 0, {{12, -84000, GEAR}, {40, -4950, AMMO}}},
        {18, 21, 35, 22, 20, {{20, 61300, ORE}}},
        {19, 20, 10, 24, 41, {{42, 128240, ORE}, {65, -2340, AMMO}, {141, 286400, QUANT}, {250, -61300, REFINE}}},
        {20, 13, 10, 14, 5, {{25, 18400, GOLD}}},
        {20, 18, 5, 20, 41, {{16, -4230, AMMO}, {42, -12600, REFINE}, {87, 312880, QUANT}, {113, 25000, CONTRACT},
                             {121, -16338, "Insurance claim \xC2\xB7 Anvil F7C-M Super Hornet Mk II"},
                             {124, -7650, "Bought P4-AR Rifle"}, {129, -1150, nullptr}}},
    };
    std::vector<Wallet::Session> sessions;
    long long balance = 412000;
    for (const Evening& e : evenings) {
        sessions.push_back(session(e.day, e.fromH, e.fromM, e.toH, e.toM, balance, e.made));
        balance = sessions.back().last();
    }
    return sessions;
}

}  // namespace

void ShotRun::shootWalletPeriods() {
    using V = MinerGUI::WalletView;
    // Summary over the last 7 days (as the standard pictures' week), the
    // last 30 - across the change from summer time - and all forty, by week
    V view;
    view.mode = V::Live;
    view.sessions = fortyDays();
    view.now = at(20, 20, 41);
    gui.setWallet(view);
    gui.walletPageForShot(1, -1);
    const char* const NAMES[] = {"main_page_wallet_summary_7.png", "main_page_wallet_summary_30.png",
                                 "main_page_wallet_summary_all.png"};
    for (int period = 1; period <= 3; period++) {
        gui.walletPeriodForShot(period);
        pump();
        shoot(gui.windowHandle(), NAMES[period - 1]);
    }
    // ...and on a phone, a period of its own: a tap on Summary, then on
    // 7 days (the PC's page stays on All)
    if (gui.phoneForShot("192.168.178.20")) {
        int x = 0, y = 0;
        const auto tap = [&](int kind, int value, const char* what) {
            gui.phonePictureForShot(PhoneServer::View::Wallet, 1170);
            if (!gui.walletSpotForShot(kind, value, x, y)) {
                std::cout << "phone_wallet_summary_7.png: no " << what << " to tap" << std::endl;
                return;
            }
            std::cout << "phone tap on " << what << " at " << x << "," << y << std::endl;
            gui.phoneTapForShot(PhoneServer::View::Wallet, x, y);
            pump();
        };
        tap(3, 1, "Summary");
        tap(10, 1, "7 days");
        shootPhone(PhoneServer::View::Wallet, 1170, "phone_wallet_summary_7.png");
        // (its own tab and period back as they were)
        tap(10, 0, "Today");
        tap(3, 0, "Day");
        gui.phoneOffForShot();
    }
    gui.walletPeriodForShot(0);
    view.mode = V::Closed;
    view.sessions.clear();
    gui.setWallet(view);
    gui.railPickForShot(MinerGUI::RailItem::Scan);
    pump();
}

namespace {

// A session's time by activity, made up: one span after the other from its
// start, `minutes` each
struct Spent {
    int minutes;
    WalletActivity activity;
    const char* ship;
};

Wallet::Session timed(Wallet::Session s, const std::vector<Spent>& spent) {
    long long from = s.from;
    for (const Spent& p : spent) {
        Wallet::Span span;
        span.from = from;
        span.to = from + p.minutes * 60LL;
        span.activity = p.activity;
        span.ship = p.ship ? p.ship : "";
        s.spans.push_back(span);
        from = span.to;
    }
    return s;
}

// Days of play to 20 November, made up: three in early November before the
// time was recorded (amounts only), then the last week's four with their time
// - mining in a Prospector and a MOLE, a hauling contract, a trade run, a
// gathering order - adding up to the approved mockup's week (+858,062 in
// 12 h 50 min; Mining +626,580 in 6 h 40 min)
std::vector<Wallet::Session> activityDays() {
    using A = WalletActivity;
    const char* const ARC = " \xC2\xB7 ARC-L1 Wide Forest Station";
    const auto label = [](const char* what, const char* where) { return std::string(what) + where; };
    const std::string refine = label("Refinery order", ARC);
    const std::string quant = label("Sold 35 SCU Quantainium", ARC), taranite = label("Sold 24 SCU Taranite", ARC),
                      bexalite = label("Sold 12 SCU Bexalite", ARC), gold = label("Sold 2 SCU Gold", ARC);
    const std::string bought = "Bought 96 SCU Medical Supplies \xC2\xB7 Area18 TDD",
                      sold = "Sold 96 SCU Medical Supplies \xC2\xB7 Lorville TDD";
    std::vector<Wallet::Session> days;
    long long balance = 3120000;
    const auto add = [&](Wallet::Session s) {
        balance = s.last();
        days.push_back(std::move(s));
    };
    add(session(3, 19, 10, 21, 40, balance,
                {{20, -9800, refine.c_str()}, {120, 214560, taranite.c_str()}, {140, 25000, "Contract: Crash the Party"}}));
    add(session(6, 20, 0, 21, 30, balance,
                {{15, -4230, "Bought 30 \xC3\x97 P8-ARM Rifle Magazine (30 cap) \xC2\xB7 141 each"}, {70, 18400, gold.c_str()}}));
    add(session(9, 18, 30, 21, 0, balance, {{100, 128240, "Contract: Large Multi-Pickup Supply Run"}}));
    add(timed(session(17, 17, 40, 21, 30, balance, {{20, -12600, refine.c_str()}, {200, 312880, quant.c_str()}}),
              {{230, A::Mining, "MISC Prospector"}}));
    add(timed(session(18, 19, 0, 22, 0, balance,
                      {{40, 128240, "Contract: Large Multi-Pickup Supply Run"},
                       {130, -4230, "Bought 30 \xC3\x97 P8-ARM Rifle Magazine (30 cap) \xC2\xB7 141 each"},
                       {150, -16338, "Insurance claim \xC2\xB7 Anvil F7C-M Super Hornet Mk II"}}),
              {{125, A::Contracts, nullptr}, {55, A::Other, nullptr}}));
    add(timed(session(19, 20, 10, 23, 0, balance,
                      {{10, -172800, bought.c_str()}, {110, 280410, sold.c_str()}, {140, -7650, "Bought P4-AR Rifle"}}),
              {{110, A::Trading, nullptr}, {60, A::Other, nullptr}}));
    add(timed(session(20, 17, 31, 20, 41, balance,
                      {{12, -12000, "Insurance claim \xC2\xB7 Argo MOLE"},
                       {60, -12260, refine.c_str()},
                       {140, 214560, taranite.c_str()},
                       {150, 117600, bexalite.c_str()},
                       {165, 18400, "Contract: Med. Purchase Order: Ship Mined Ore"},
                       {175, 25000, "Contract: Crash the Party"},
                       {185, -1150, nullptr}}),
              {{20, A::Other, nullptr}, {170, A::Mining, "Argo MOLE"}}));
    return days;
}

}  // namespace

void ShotRun::shootWalletActivity() {
    using V = MinerGUI::WalletView;
    // Summary by activity: the last 7 days, Mining opened, Trading opened;
    // today; the last 30 days (the early November days' amounts without
    // time); and on a phone, a row opened by a tap
    V view;
    view.mode = V::Live;
    view.sessions = activityDays();
    view.now = at(20, 20, 41);
    gui.setWallet(view);
    gui.walletPageForShot(1, -1);
    gui.walletPeriodForShot(1);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_activity.png");
    gui.walletActivityForShot((int)WalletActivity::Mining);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_activity_mining.png");
    gui.walletActivityForShot((int)WalletActivity::Trading);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_activity_trading.png");
    gui.walletActivityForShot(-1);
    gui.walletPeriodForShot(0);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_activity_today.png");
    gui.walletPeriodForShot(2);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_activity_30.png");
    if (gui.phoneForShot("192.168.178.20")) {
        int x = 0, y = 0;
        const auto tap = [&](int kind, int value, const char* what) {
            gui.phonePictureForShot(PhoneServer::View::Wallet, 1170);
            if (!gui.walletSpotForShot(kind, value, x, y)) {
                std::cout << "phone_wallet_activity.png: no " << what << " to tap" << std::endl;
                return;
            }
            std::cout << "phone tap on " << what << " at " << x << "," << y << std::endl;
            gui.phoneTapForShot(PhoneServer::View::Wallet, x, y);
            pump();
        };
        tap(3, 1, "Summary");
        tap(10, 0, "Today");
        tap(30, (int)WalletActivity::Mining, "Mining");
        shootPhone(PhoneServer::View::Wallet, 1170, "phone_wallet_activity.png");
        // (its own row, tab and period back as they were)
        tap(30, (int)WalletActivity::Mining, "Mining");
        tap(3, 0, "Day");
        gui.phoneOffForShot();
    }
    gui.walletPeriodForShot(0);
    view.mode = V::Closed;
    view.sessions.clear();
    gui.setWallet(view);
    gui.railPickForShot(MinerGUI::RailItem::Scan);
    pump();
}

}  // namespace SCMiner::dev_detail

#endif  // BEDROCK_DEV_TOOLS || !_WIN32
