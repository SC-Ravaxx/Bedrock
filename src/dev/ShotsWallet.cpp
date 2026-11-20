// Shots of the Wallet page: the balance while the game runs, with the
// session's course and changes; History, and an earlier session looked at
// there; the game closed; Game Telemetry off; the game loading; nothing
// yet; a session of many changes, at the top and scrolled to its end; and
// the rail's balance in red on the scan page. The figures are made up.
#if defined(BEDROCK_DEV_TOOLS) || !defined(_WIN32)

#include "DevSwitch.h"
#include "MinerGUI.h"
#include "Wallet.h"

#include <Windows.h>
#include <opencv2/opencv.hpp>

#include <ctime>
#include <string>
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

Wallet::Session session(int day, int fromH, int fromM, int toH, int toM, long long first,
                        const std::vector<std::pair<int, long long>>& changes) {
    Wallet::Session s;
    s.game = at(day, fromH, fromM) - 120;
    s.from = at(day, fromH, fromM);
    s.to = at(day, toH, toM);
    s.first = first;
    long long balance = first;
    for (const auto& c : changes) {
        Wallet::Change change;
        change.at = s.from + c.first * 60LL;
        change.delta = c.second;
        balance += c.second;
        change.balance = balance;
        s.changes.push_back(change);
    }
    return s;
}

}  // namespace

void ShotRun::shootWallet() {
    using V = MinerGUI::WalletView;
    // three evenings before, then today's: bought, refined, sold
    std::vector<Wallet::Session> sessions;
    sessions.push_back(session(17, 17, 40, 20, 45, 128000, {{35, -2400}, {80, 186400}, {150, 36400}}));
    sessions.push_back(session(18, 19, 2, 20, 0, 348400, {{12, -84000}, {40, -4950}}));
    sessions.push_back(session(19, 20, 10, 22, 41, 259450, {{42, 128240}, {65, -2340}, {141, 286400}}));
    const long long today = sessions.back().last();
    sessions.push_back(session(20, 18, 5, 20, 41, today, {{16, -4230}, {42, -12600}, {87, 312880}, {113, 25000}, {129, -1150}}));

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
    // History: the evenings before; the 18th looked at
    gui.walletPageForShot(1, -1);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_history.png");
    gui.walletPageForShot(1, 1);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_earlier.png");
    // the game closed: the last session
    put(V::Closed, sessions, now);
    gui.walletPageForShot(0, -1);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_closed.png");
    // Game Telemetry off, the sessions before kept
    std::vector<Wallet::Session> before(sessions.begin(), sessions.end() - 1);
    put(V::Off, before, now);
    gui.walletPageForShot(0, -1);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_off.png");
    gui.walletPageForShot(1, -1);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_off_history.png");
    // the game loading; nothing at all yet
    put(V::Waiting, {}, now);
    gui.walletPageForShot(0, -1);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_waiting.png");
    put(V::Closed, {}, now);
    gui.walletPageForShot(0, -1);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_none.png");
    gui.walletPageForShot(1, -1);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_none_history.png");
    // an evening of many changes, the list longer than the window
    std::vector<std::pair<int, long long>> many;
    for (int i = 0; i < 16; i++) many.push_back({8 + i * 9, (i % 3 == 2) ? 48250 + i * 1310 : -(1200 + i * 215)});
    std::vector<Wallet::Session> long_ = before;
    long_.push_back(session(20, 18, 5, 20, 41, today, many));
    put(V::Live, long_, now);
    gui.walletPageForShot(0, -1);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_long.png");
    gui.walletPageForShot(0, -1, 10000.0f);
    pump();
    shoot(gui.windowHandle(), "main_page_wallet_long_end.png");

    // the rail on the scan page: a session that has cost, in millions
    std::vector<Wallet::Session> down = before;
    down.push_back(session(20, 18, 5, 20, 41, 12480000, {{30, -38250}}));
    put(V::Live, down, now);
    gui.railPickForShot(MinerGUI::RailItem::Scan);
    pump();
    shoot(gui.windowHandle(), "main_rail_wallet_down.png");

    put(V::Closed, {}, now);
    gui.railPickForShot(MinerGUI::RailItem::Scan);
    pump();
}

}  // namespace SCMiner::dev_detail

#endif  // BEDROCK_DEV_TOOLS || !_WIN32
