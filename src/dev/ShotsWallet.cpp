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
#include "RefineryOrders.h"
#include "UexPrices.h"

#include <Windows.h>
#include <opencv2/opencv.hpp>

#include <ctime>
#include <memory>
#include <string>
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

}  // namespace SCMiner::dev_detail

#endif  // BEDROCK_DEV_TOOLS || !_WIN32
