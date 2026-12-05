// Shots of the UEX cards over the main window: the first start's offer of an
// account, and the Datarunner - its part of the UEX card, the pictures waiting
// and the card with a commodity terminal's rows.
#if defined(BEDROCK_DEV_TOOLS) || !defined(_WIN32)

#include "DevSwitch.h"
#include "AppPaths.h"
#include "MinerGUI.h"
#include "SignatureAnalyzer.h"
#include "MiningHardware.h"
#include "RefineryData.h"
#include "CraftingData.h"
#include "UexPrices.h"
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

// A commodity terminal's rows for the Datarunner's card: a real picture's,
// read as the app reads it, where SCMINER_DATARUNNER_SHOT names one (the
// picture stays where it is and goes nowhere); else drawn here, a dark card
// with the game's lines on it. Every value read, UEX's name beside it.
static std::vector<SCMiner::Datarunner::Row> shotDatarunnerRows(const std::vector<std::pair<std::string, int>>& names) {
    namespace D = SCMiner::Datarunner;
    using SCMiner::Certainty;
    std::vector<D::Row> rows;
    if (const char* path = std::getenv("SCMINER_DATARUNNER_SHOT")) {
        static SCMiner::TextLineReader reader;
        static const bool loaded = reader.loadEmbedded();
        if (loaded) rows = D::readPicture(std::filesystem::path(path), reader).rows;
        std::cout << "  Datarunner rows from " << path << ": " << rows.size() << std::endl;
    }
    if (rows.empty()) {
        struct Drawn { const char* name; int level; int stock; int price; };
        static const Drawn DRAWN[] = {{"HEPHAESTANITE", 7, 1050, 4167}, {"IRON", 2, 4, 2850},
                                      {"ALUMINUM", 4, 509, 3128},       {"ARGON", 7, 24000, 316},
                                      {"SHIP AMMUNITION - SIZE 1", 7, 12000, 6868},
                                      {"SHIP AMMUNITION - SIZE 2", 7, 12000, 7126},
                                      {"SHIP AMMUNITION - SIZE 3", 7, 12000, 7384}};
        for (const Drawn& d : DRAWN) {
            cv::Mat card(68, 420, CV_8UC3, cv::Scalar(52, 40, 26));
            cv::rectangle(card, cv::Rect(6, 8, 4, 52), cv::Scalar(70, 190, 230), cv::FILLED);
            cv::putText(card, d.name, cv::Point(18, 28), cv::FONT_HERSHEY_SIMPLEX, 0.5, cv::Scalar(235, 235, 235), 1, cv::LINE_AA);
            cv::putText(card, SCMiner::commodityLevelWords(d.level), cv::Point(18, 52), cv::FONT_HERSHEY_SIMPLEX, 0.38,
                        cv::Scalar(70, 190, 230), 1, cv::LINE_AA);
            char line[48];
            std::snprintf(line, sizeof(line), "%d SCU", d.stock);
            cv::putText(card, line, cv::Point(300, 28), cv::FONT_HERSHEY_SIMPLEX, 0.45, cv::Scalar(235, 235, 235), 1, cv::LINE_AA);
            std::snprintf(line, sizeof(line), "%d/SCU", d.price);
            cv::putText(card, line, cv::Point(300, 52), cv::FONT_HERSHEY_SIMPLEX, 0.45, cv::Scalar(235, 235, 235), 1, cv::LINE_AA);
            D::Row row;
            row.read = d.name;
            row.level = d.level;
            row.stock = d.stock;
            row.price = d.price;
            row.snippet = card;
            rows.push_back(row);
        }
    }
    for (D::Row& row : rows) {
        SCMiner::Certainty sure = Certainty::Missing;
        row.commodity = D::matchCommodity(row.read, names, {}, row.name, sure);
        row.nameSure = row.levelSure = row.stockSure = row.priceSure = Certainty::Sure;
        if (row.commodity == 0) row.nameSure = Certainty::Missing;
        if (row.level < 1) row.levelSure = Certainty::Missing;
        if (row.stock < 0) row.stockSure = Certainty::Missing;
        if (row.price < 0) row.priceSure = Certainty::Missing;
    }
    return rows;
}

namespace SCMiner::dev_detail {

void ShotRun::shootUexOffer() {
    // The first start's UEX offer over the main window: the account, then -
    // a key pasted - whether to send refinery jobs
    {
        SCMiner::MinerGUI::UexAccount account;
        account.hasToken = true;
        gui.setUexAccount(account);
        gui.openUexWelcomeForShot(1);
        pump();
        shoot(gui.windowHandle(), "uex_welcome.png");
        account.keyEnd = "7f3a";
        account.note = "Key saved";
        account.noteAt = (long long)std::time(nullptr) - 5;
        gui.setUexAccount(account);
        gui.openUexWelcomeForShot(3);
        pump();
        shoot(gui.windowHandle(), "uex_welcome_ask.png");
        // ...and No said: the account kept, no refinery jobs sent
        account.note = "Account connected, reporting off";
        gui.setUexAccount(account);
        gui.openUexWelcomeForShot(1);
        pump();
        shoot(gui.windowHandle(), "uex_welcome_kept.png");
        // ...and refinery jobs going, the last one taken; then UEX took
        // nothing from the account - then the same in the narrowest window
        account.on = true;
        account.since = (long long)std::time(nullptr) - 3600;
        account.note = "Refinery job at Levski: accepted by UEX";
        account.noteAt = (long long)std::time(nullptr) - 40;
        gui.setUexAccount(account);
        gui.openUexWelcomeForShot(1);
        pump();
        shoot(gui.windowHandle(), "uex_reported.png");
        account.accountTrouble = "datarunner";
        account.note = "Refinery job at Levski: UEX doesn't take reports from this account";
        account.noteAt = (long long)std::time(nullptr) - 40;
        gui.setUexAccount(account);
        gui.openUexWelcomeForShot(1);
        pump();
        shoot(gui.windowHandle(), "uex_datarunner.png");
        RECT was = {};
        GetWindowRect(gui.windowHandle(), &was);
        SetWindowPos(gui.windowHandle(), nullptr, 0, 0, 1, was.bottom - was.top, SWP_NOMOVE | SWP_NOZORDER);
        pump();
        shoot(gui.windowHandle(), "uex_datarunner_narrow.png");
        gui.openUexWelcomeForShot(3);
        pump();
        shoot(gui.windowHandle(), "uex_welcome_ask_narrow.png");
        SetWindowPos(gui.windowHandle(), nullptr, 0, 0, was.right - was.left, was.bottom - was.top,
                     SWP_NOMOVE | SWP_NOZORDER);
        account.on = false;
        account.accountTrouble.clear();
        gui.openUexWelcomeForShot(0);
        gui.setUexAccount(SCMiner::MinerGUI::UexAccount());
        pump();
    }
}

void ShotRun::shootDatarunner() {
    // The UEX Datarunner: its part of the UEX card, off and then on; the
    // foot of the main window with pictures waiting; and the card - a
    // picture read whole, one with values to check and missing and a figure
    // being typed, a terminal that is one of two with its list down, a
    // commodity's list, a cargo box picked, sent, and turned down with the
    // way to sign up; the narrowest window last
    {
        namespace D = SCMiner::Datarunner;
        using SCMiner::Certainty;
        const long long now = (long long)std::time(nullptr);
        SCMiner::MinerGUI::UexAccount account;
        account.hasToken = true;
        account.keyEnd = "7f3a";
        gui.setUexAccount(account);
        gui.openUexWelcomeForShot(1);
        pump();
        shoot(gui.windowHandle(), "uex_datarunner_off.png");
        account.datarunner = true;
        account.datarunnerSince = now - 60;
        account.note = "Datarunner on";
        account.noteAt = now - 5;
        gui.setUexAccount(account);
        pump();
        shoot(gui.windowHandle(), "uex_datarunner_on.png");
        // ...with its pages read for sure going without a click, then the
        // same in the narrowest window
        account.datarunnerAuto = true;
        gui.setUexAccount(account);
        pump();
        shoot(gui.windowHandle(), "uex_datarunner_auto.png");
        {
            RECT wide = {};
            GetWindowRect(gui.windowHandle(), &wide);
            SetWindowPos(gui.windowHandle(), nullptr, 0, 0, 1, wide.bottom - wide.top, SWP_NOMOVE | SWP_NOZORDER);
            pump();
            shoot(gui.windowHandle(), "uex_datarunner_auto_narrow.png");
            SetWindowPos(gui.windowHandle(), nullptr, 0, 0, wide.right - wide.left, wide.bottom - wide.top,
                         SWP_NOMOVE | SWP_NOZORDER);
        }
        gui.openUexWelcomeForShot(0);
        gui.setUexAccount(SCMiner::MinerGUI::UexAccount());
        pump();

        auto names = std::make_shared<std::vector<std::pair<std::string, int>>>(std::vector<std::pair<std::string, int>>{
            {"Hephaestanite", 57}, {"Iron", 39}, {"Aluminum", 1}, {"Argon", 105}, {"Ship Ammunition - Size 1", 201},
            {"Ship Ammunition - Size 2", 202}, {"Ship Ammunition - Size 3", 203}, {"Gold", 30}, {"Hydrogen", 33},
            {"Hydrogen Fuel", 120}, {"Iodine", 35}, {"Titanium", 24}, {"Tin", 25}});
        auto terminals = std::make_shared<std::vector<std::pair<int, std::string>>>(std::vector<std::pair<int, std::string>>{
            {18, "CBD - Central Business District - Lorville"}, {51, "Admin - L19 Residences - Metro Center - Lorville"},
            {252, "Admin - Pyro Gateway (Stanton)"}, {436, "Admin - Checkmate"}});
        const std::vector<D::Row> read = shotDatarunnerRows(*names);
        // ...and as the player completes them: a level the picture cut off
        // at its foot, picked (only the picture with doubts keeps it missing)
        std::vector<D::Row> rows = read;
        for (D::Row& row : rows) {
            if (row.level >= 1) continue;
            row.level = 7;
            row.levelSure = Certainty::Sure;
        }
        auto shotOf = [&](int id) {
            auto shot = std::make_shared<D::Shot>();
            shot->id = id;
            shot->file = "ScreenShot_" + std::to_string(id) + ".jpg";
            shot->taken = now - 120;
            shot->width = 5120;
            shot->height = 1440;
            shot->channel = "LIVE";
            shot->side = 1;
            shot->sideSure = true;
            shot->shop = "SCShop_Admin_lt_base_g";
            shot->place = "Pyro Gateway (Stanton)";
            shot->terminals = {{252, "Admin - Pyro Gateway (Stanton)"}};
            shot->terminal = 252;
            shot->rows = rows;
            shot->matched = true;
            return shot;
        };
        // each its own visit to a terminal (Datarunner::sameVisit): the card
        // shows a visit at a time
        auto elsewhere = [](const std::shared_ptr<D::Shot>& shot, int terminal, const char* name, const char* place,
                            const char* shop) {
            shot->terminal = terminal;
            shot->terminals = {{terminal, name}};
            shot->place = place;
            shot->shop = shop;
        };
        auto good = shotOf(1);
        // read with doubts: a price and a level to check, a name UEX does
        // not have, a stock not made out
        auto doubts = shotOf(2);
        elsewhere(doubts, 436, "Admin - Checkmate", "Checkmate", "SCShop_Admin_checkmate");
        doubts->rows = read;
        if (doubts->rows.size() >= 5) {
            doubts->rows[1].priceSure = Certainty::Check;
            doubts->rows[2].levelSure = Certainty::Check;
            doubts->rows[3].commodity = 0;
            doubts->rows[3].read = "ARG0N1";
            doubts->rows[3].nameSure = Certainty::Missing;
            doubts->rows[4].stock = -1;
            doubts->rows[4].stockSure = Certainty::Missing;
            doubts->rows[0].removed = true;
        }
        // at a city with two terminals, neither picked
        auto city = shotOf(3);
        city->place = "Lorville";
        city->shop = "SCShop_Admin_hur";
        city->terminals = {{18, "CBD - Central Business District - Lorville"},
                           {51, "Admin - L19 Residences - Metro Center - Lorville"}};
        city->terminal = 0;
        // a cargo box picked in the game: one box's price on the picture
        auto box = shotOf(4);
        elsewhere(box, 18, "CBD - Central Business District - Lorville", "Lorville", "SCShop_CBD");
        if (!box->rows.empty()) {
            box->rows[0].perUnit = true;
            box->rows[0].price = 1879;
            box->rows[0].priceSure = Certainty::Missing;
        }
        auto stateOf = [&](const std::vector<std::shared_ptr<D::Shot>>& shots, bool signUp) {
            SCMiner::MinerGUI::DatarunnerState state;
            for (const auto& shot : shots) {
                state.shots.push_back(shot);
                state.blocked.push_back(D::whyNotSend(*shot, {}, now));
                state.holds.push_back(std::vector<int>(shot->rows.size(), 0));
                state.versions.push_back("4.10.2");
            }
            state.commodities = names;
            state.terminals = terminals;
            state.signUp = signUp;
            return state;
        };
        const std::vector<std::shared_ptr<D::Shot>> waiting = {good, doubts, city, box};
        gui.setDatarunner(stateOf(waiting, false));
        pump();
        shoot(gui.windowHandle(), "main_datarunner_waiting.png");
        // ...its page, as the rail opens it (its introduction put away: it
        // has pictures of its own further on)
        gui.railPickForShot(SCMiner::MinerGUI::RailItem::Datarunner);
        gui.closeDatarunnerIntroForShot();
        pump();
        shoot(gui.windowHandle(), "main_page_datarunner.png");
        gui.openDatarunnerForShot(0);
        pump();
        shoot(gui.windowHandle(), "datarunner_ready.png");
        gui.openDatarunnerForShot(1);
        pump();
        shoot(gui.windowHandle(), "datarunner_check.png");
        gui.openDatarunnerForShot(1, 7, 1, L"716");
        pump();
        shoot(gui.windowHandle(), "datarunner_typing.png");
        gui.openDatarunnerForShot(1, 8, 3);
        pump();
        shoot(gui.windowHandle(), "datarunner_commodity_list.png");
        gui.openDatarunnerForShot(1, 5, 2);
        pump();
        shoot(gui.windowHandle(), "datarunner_level_list.png");
        gui.openDatarunnerForShot(2);
        pump();
        shoot(gui.windowHandle(), "datarunner_terminal.png");
        gui.openDatarunnerForShot(2, 9, -1);
        pump();
        shoot(gui.windowHandle(), "datarunner_terminal_list.png");
        gui.openDatarunnerForShot(3);
        pump();
        shoot(gui.windowHandle(), "datarunner_cargo_box.png");
        // sent, then turned down - and an account UEX takes nothing from yet
        auto sent = shotOf(5);
        sent->state = D::Shot::State::Sent;
        sent->ids = std::vector<std::string>(sent->rows.size(), "964307");
        auto refused = shotOf(6);
        elsewhere(refused, 436, "Admin - Checkmate", "Checkmate", "SCShop_Admin_checkmate");
        refused->state = D::Shot::State::Refused;
        refused->note = "Already reported in the last 5 minutes";
        auto notRunner = shotOf(7);
        notRunner->state = D::Shot::State::Refused;
        notRunner->note = "UEX does not accept reports from this account";   // UexReports::verdict's words
        gui.setDatarunner(stateOf({sent, refused}, false));
        gui.openDatarunnerForShot(0);
        pump();
        shoot(gui.windowHandle(), "datarunner_sent.png");
        gui.openDatarunnerForShot(1);
        pump();
        shoot(gui.windowHandle(), "datarunner_refused.png");
        gui.setDatarunner(stateOf({notRunner}, true));
        gui.openDatarunnerForShot(0);
        pump();
        shoot(gui.windowHandle(), "datarunner_sign_up.png");
        // A visit to a terminal - its BUY list, LOCAL MARKET VALUE in three
        // pages - on the card as one report: real pictures where
        // SCMINER_DATARUNNER_VISIT names them (';' between), each row as the
        // first page whole with it has it; else the rows drawn here
        {
            const std::vector<std::pair<std::string, int>> theta = {
                {"Compboard", 18},       {"Dymantium", 127}, {"Degnous Root", 24},           {"Sunset Berries", 72},
                {"Organics", 186},       {"Iodine", 43},     {"Stims", 70},                  {"Medical Supplies", 51},
                {"Processed Food", 56},  {"Iron", 44},       {"Audio-Visual Equipment", 10}, {"Beryl", 11},
                {"Borase (Ore)", 16}};
            std::vector<std::shared_ptr<D::Shot>> pictures;
            auto page = [&](int side) {
                auto shot = shotOf(20 + (int)pictures.size());
                elsewhere(shot, 839, "Admin - People's Service Station Theta", "People's Service Station Theta",
                          "SCShop_AdminOffice_Nyx_SocialStation");
                shot->channel = "PTU";
                shot->taken = now - 300 + 20 * (long long)pictures.size();
                shot->side = side;
                shot->rows.clear();
                return shot;
            };
            if (const char* list = std::getenv("SCMINER_DATARUNNER_VISIT")) {
                static SCMiner::TextLineReader reader;
                static const bool loaded = reader.loadEmbedded();
                std::vector<std::string> seen;
                std::string rest = list;
                while (loaded && !rest.empty()) {
                    const size_t cut = rest.find(';');
                    const std::string path = rest.substr(0, cut);
                    rest = cut == std::string::npos ? std::string() : rest.substr(cut + 1);
                    const D::Shot look = D::wholeRowsOf(D::readPicture(std::filesystem::path(path), reader));
                    auto shot = page(look.side);
                    shot->file = path;
                    shot->sideSure = look.sideSure;
                    for (D::Row row : look.rows) {
                        Certainty sure = Certainty::Missing;
                        row.commodity = D::matchCommodity(row.read, theta, {}, row.name, sure);
                        const std::string key = std::to_string(look.side) + ":" + std::to_string(row.commodity);
                        if (row.commodity == 0 || std::find(seen.begin(), seen.end(), key) != seen.end()) continue;
                        seen.push_back(key);
                        row.nameSure = row.levelSure = row.stockSure = row.priceSure = Certainty::Sure;
                        if (row.level < 1) row.levelSure = Certainty::Missing;
                        if (row.stock < 0) row.stockSure = Certainty::Missing;
                        if (row.price < 0) row.priceSure = Certainty::Missing;
                        shot->rows.push_back(row);
                    }
                    std::cout << "  Datarunner visit page from " << path << ": " << shot->rows.size() << " rows"
                              << std::endl;
                    if (!shot->rows.empty()) pictures.push_back(shot);
                }
            }
            if (pictures.empty()) {
                for (size_t from = 0; from < rows.size(); from += 3) {
                    auto shot = page(from == 0 ? 1 : 2);
                    for (size_t r = from; r < (std::min)(rows.size(), from + 3); r++) shot->rows.push_back(rows[r]);
                    pictures.push_back(shot);
                }
            }
            gui.setDatarunner(stateOf(pictures, false));
            gui.openDatarunnerForShot(0);
            pump();
            shoot(gui.windowHandle(), "datarunner_visit.png");
            // ...and the foot of the main window with it waiting
            gui.openDatarunnerForShot(-1);
            pump();
            shoot(gui.windowHandle(), "main_datarunner_visit_waiting.png");
        }
        // the narrowest, shortest window: the rows scroll
        gui.setDatarunner(stateOf(waiting, false));
        RECT was = {};
        GetWindowRect(gui.windowHandle(), &was);
        SetWindowPos(gui.windowHandle(), nullptr, 0, 0, 1, 1, SWP_NOMOVE | SWP_NOZORDER);
        gui.openDatarunnerForShot(1);
        pump();
        shoot(gui.windowHandle(), "datarunner_narrow.png");
        SetWindowPos(gui.windowHandle(), nullptr, 0, 0, was.right - was.left, was.bottom - was.top,
                     SWP_NOMOVE | SWP_NOZORDER);
        gui.openDatarunnerForShot(-1);
        gui.setDatarunner(SCMiner::MinerGUI::DatarunnerState());
        pump();
        // ...and the rail's page with no picture waiting - its introduction
        // first, as the rail opens it: as it opens, the third step being
        // read, at the end with the box ticked, in the narrowest window and
        // in a tall one; then put away, the page under it
        gui.railPickForShot(SCMiner::MinerGUI::RailItem::Datarunner);
        gui.datarunnerIntroForShot(0, false);
        pump();
        shoot(gui.windowHandle(), "datarunner_intro.png");
        gui.datarunnerIntroForShot(2, false);
        pump();
        shoot(gui.windowHandle(), "datarunner_intro_step3.png");
        gui.datarunnerIntroForShot(-1, true);
        pump();
        shoot(gui.windowHandle(), "datarunner_intro_end.png");
        // ...its step Send as it reads with sending without a click on
        {
            SCMiner::MinerGUI::UexAccount automatic;
            automatic.datarunnerAuto = true;
            gui.setUexAccount(automatic);
            gui.datarunnerIntroForShot(-1, true);
            pump();
            shoot(gui.windowHandle(), "datarunner_intro_end_auto.png");
            gui.setUexAccount(SCMiner::MinerGUI::UexAccount());
        }
        {
            RECT size = {};
            GetWindowRect(gui.windowHandle(), &size);
            SetWindowPos(gui.windowHandle(), nullptr, 0, 0, 1, 1, SWP_NOMOVE | SWP_NOZORDER);
            gui.datarunnerIntroForShot(2, false);
            pump();
            shoot(gui.windowHandle(), "datarunner_intro_narrow.png");
            SetWindowPos(gui.windowHandle(), nullptr, 0, 0, size.right - size.left, 1400, SWP_NOMOVE | SWP_NOZORDER);
            gui.datarunnerIntroForShot(2, false);
            pump();
            shoot(gui.windowHandle(), "datarunner_intro_tall.png");
            SetWindowPos(gui.windowHandle(), nullptr, 0, 0, size.right - size.left, size.bottom - size.top,
                         SWP_NOMOVE | SWP_NOZORDER);
        }
        gui.closeDatarunnerIntroForShot();
        pump();
        shoot(gui.windowHandle(), "main_page_datarunner_empty.png");
        gui.railPickForShot(SCMiner::MinerGUI::RailItem::Scan);
        pump();
        // The Community page as the rail opens it, with crews made up for
        // the pictures - nothing is asked of the service: four crews, none
        // at all, and its Feedback tab
        {
            namespace C = SCMiner::Crews;
            const long long now = 1796100000;
            const auto crew = [&](const char* id, const char* handle, int minutes, const char* ship, const char* place,
                                  int tz, const char* text, const char* discord) {
                C::Crew c;
                c.id = id;
                c.handle = handle;
                c.discord = discord;
                c.text = text;
                c.ship = ship;
                c.place = place;
                c.tz = tz;
                c.channel = "LIVE";
                c.posted = now - minutes * 60;
                c.ends = c.posted + 3 * 3600;
                return c;
            };
            const std::vector<C::Crew> crews = {
                crew("3f9c0a7d21b84e65", "NovaDrift", 4, "Argo MOLE", "Stanton - Aaron Halo", 60,
                     "Quantainium run, need 2 turret operators. Voice on Discord, EU evening.", "novadrift"),
                crew("3f9c0a7d21b84e66", "Halvorsen", 18, "Drake Golem", "Pyro - Monox", -300,
                     "Two Golems on Monox, bring yours. We sell together at the end.", "halvorsen.sc"),
                crew("3f9c0a7d21b84e67", "IronLark", 31, "Greycat ROC", "Stanton - Daymar", 600,
                     "Gems on Daymar, new players welcome. I show you how the ROC works.", "ironlark"),
                crew("3f9c0a7d21b84e68", "Tessaly", 52, "MISC Prospector", "Nyx - Keeger Belt", 120,
                     "Two Prospectors, looking for a third.", "tessaly_")};
            gui.railPickForShot(SCMiner::MinerGUI::RailItem::Community);
            gui.communityForShot(0, crews, now);
            pump();
            shoot(gui.windowHandle(), "main_page_community.png");
            gui.communityForShot(0, {}, now);
            pump();
            shoot(gui.windowHandle(), "main_page_community_empty.png");
            // The post form as Post your crew opens it: empty, typed in, with
            // a link in the text, turned down by the service, and without a
            // handle off the game yet
            {
                const std::wstring text =
                    L"MOLE run in the Keeger Belt, need 2 turret operators. EU evening, voice on Discord.";
                gui.setCrewHandle("Ravaxx");
                gui.setCrewAlong(C::along("Argo MOLE", "Nyx - Keeger Belt", 60, "LIVE"));
                gui.communityForShot(0, crews, now);
                gui.crewFormForShot(true, L"", L"", 1);
                pump();
                shoot(gui.windowHandle(), "main_page_community_form.png");
                gui.crewNameForShot(L"Keeger Belt run");
                gui.crewFormForShot(true, L".ravaxx", text, 2);
                pump();
                shoot(gui.windowHandle(), "main_page_community_form_filled.png");
                gui.crewFormForShot(true, L".ravaxx", L"MOLE run in the Keeger Belt, need 2 turret operators. Join on "
                                                      L"discord.gg/keeger", 2);
                pump();
                shoot(gui.windowHandle(), "main_page_community_form_fault.png");
                C::Answer limited;
                limited.what = "post";
                limited.status = 429;
                limited.code = "limited";
                limited.outcome = C::outcome(limited.status, limited.code);
                gui.crewFormForShot(true, L".ravaxx", text, 2, 2, limited);
                pump();
                shoot(gui.windowHandle(), "main_page_community_form_refused.png");
                gui.setCrewHandle("");
                gui.crewFormForShot(true, L".ravaxx", text, 2);
                pump();
                shoot(gui.windowHandle(), "main_page_community_form_nohandle.png");
                gui.crewFormForShot(false, L"", L"", 1);
                gui.setCrewHandle("Ravaxx");
            }
            // The player's crew listed: on top with LISTED, how long it is
            // shown still, Extend and Remove; three crews under it
            {
                C::Crew mine = C::along("Argo MOLE", "Nyx - Keeger Belt", 60, "LIVE");
                mine.id = "3f9c0a7d21b84e60";
                mine.handle = "Ravaxx";
                mine.discord = ".ravaxx";
                mine.text = "MOLE run in the Keeger Belt, need 2 turret operators. EU evening, voice on Discord.";
                mine.ends = now + 2 * 3600 + 52 * 60;
                mine.posted = mine.ends - 3 * 3600;
                gui.communityForShot(0, {mine, crews[0], crews[1], crews[2]}, now);
                gui.ownCrewForShot(mine);
                pump();
                shoot(gui.windowHandle(), "main_page_community_own.png");
                gui.ownCrewForShot(C::Crew{});
            }
            // A crew's Discord name just copied
            gui.communityForShot(0, crews, now);
            gui.crewCopiedForShot(crews[0].id, 1);
            pump();
            shoot(gui.windowHandle(), "main_page_community_copied.png");
            gui.crewCopiedForShot("", 0);
            // ...and the list again, which did not come: the one before stays
            gui.crewsRefreshFailedForShot();
            pump();
            shoot(gui.windowHandle(), "main_page_community_refresh_failed.png");
            // The Discord link: crews linked, with a check and their rep (one
            // linked without any); the player's own handle linked; a rep
            // unfolded with its newest reasons, and one whose ask got no
            // answer; the link form - empty, a code typed, on its way, each
            // refusal, without a handle off the game -; the post form with
            // the linked name; the page without the Feedback tab, as a build
            // with a community address alone has it. Made-up names and
            // reasons; nothing is asked of the service.
            {
                namespace L = SCMiner::DiscordLink;
                std::vector<C::Crew> linked = crews;
                linked[0].linked = true;
                linked[0].rep = L::Rep{12, 1};
                linked[1].linked = true;
                linked[1].rep = L::Rep{3, 0};
                linked[3].linked = true;
                gui.communityForShot(0, linked, now);
                pump();
                shoot(gui.windowHandle(), "main_page_community_link_crews.png");
                L::State mine;
                mine.read = true;
                mine.linked = true;
                mine.handle = "Ravaxx";
                mine.discord = ".ravaxx";
                mine.since = now - 3 * 86400;
                mine.rep = L::Rep{4, 0};
                gui.ownLinkForShot(mine);
                pump();
                shoot(gui.windowHandle(), "main_page_community_linked.png");
                L::State nova;
                nova.read = true;
                nova.linked = true;
                nova.handle = "NovaDrift";
                nova.discord = "novadrift";
                nova.since = now - 40 * 86400;
                nova.rep = L::Rep{12, 1};
                const auto reason = [&](int value, const char* giver, long long ago, const char* why) {
                    L::Reason r;
                    r.value = value;
                    r.giver = giver;
                    r.at = now - ago;
                    r.reason = why;
                    return r;
                };
                nova.recent = {reason(1, "Keeger Kid", 25 * 60, "Steady turret work, stayed until the hold was full."),
                               reason(1, "Orin Vale", 5 * 3600 + 12 * 60, "Knew the belt and shared the haul fairly."),
                               reason(-1, "dustwalker", 3 * 86400, "Left halfway through the run without a word."),
                               reason(1, "Mara Quell", 9 * 86400,
                                      "Patient with a new player, explained the MOLE's turrets and the break window "
                                      "step by step. Would fly with again.")};
                gui.repOpenForShot(linked[0].id, nova);
                pump();
                shoot(gui.windowHandle(), "main_page_community_rep_open.png");
                gui.repOpenForShot(linked[0].id, L::State{});
                pump();
                shoot(gui.windowHandle(), "main_page_community_rep_failed.png");
                gui.repOpenForShot("", L::State{});
                // the player's own crew listed, linked, with its rep
                {
                    C::Crew own = C::along("Argo MOLE", "Nyx - Keeger Belt", 60, "LIVE");
                    own.id = "3f9c0a7d21b84e60";
                    own.handle = "Ravaxx";
                    own.discord = ".ravaxx";
                    own.text = "MOLE run in the Keeger Belt, need 2 turret operators. EU evening, voice on Discord.";
                    own.ends = now + 2 * 3600 + 52 * 60;
                    own.posted = own.ends - 3 * 3600;
                    own.linked = true;
                    own.rep = L::Rep{4, 0};
                    gui.communityForShot(0, {own, linked[0], linked[1], linked[2]}, now);
                    gui.ownCrewForShot(own);
                    pump();
                    shoot(gui.windowHandle(), "main_page_community_own_linked.png");
                    gui.ownCrewForShot(C::Crew{});
                }
                // the post form with the linked name
                gui.communityForShot(0, linked, now);
                gui.crewFormForShot(true, L"", L"MOLE run in the Keeger Belt, need 2 turret operators.", 2);
                pump();
                shoot(gui.windowHandle(), "main_page_community_form_linked.png");
                gui.crewFormForShot(false, L"", L"", 1);
                gui.ownLinkForShot(L::State{});
                // the link form
                gui.communityForShot(0, linked, now);
                gui.linkFormForShot(true, L"");
                pump();
                shoot(gui.windowHandle(), "main_page_community_link_form.png");
                gui.linkFormForShot(true, L"k7qm-4p");
                pump();
                shoot(gui.windowHandle(), "main_page_community_link_typed.png");
                gui.linkFormForShot(true, L"K7QM4P", 1);
                pump();
                shoot(gui.windowHandle(), "main_page_community_link_sending.png");
                const auto refused = [&](int status, const char* code, const char* name) {
                    gui.linkFormForShot(true, L"K7QM4P", 2, L::sent(status, std::string("{\"ok\": false, \"code\": \"") + code + "\"}"));
                    pump();
                    shoot(gui.windowHandle(), name);
                };
                refused(404, "code", "main_page_community_link_code.png");
                refused(409, "taken", "main_page_community_link_taken.png");
                refused(429, "limited", "main_page_community_link_limited.png");
                refused(0, "", "main_page_community_link_noconnection.png");
                refused(400, "code", "main_page_community_link_refused.png");
                gui.setCrewHandle("");
                gui.linkFormForShot(true, L"K7QM4P");
                pump();
                shoot(gui.windowHandle(), "main_page_community_link_nohandle.png");
                gui.setCrewHandle("Ravaxx");
                gui.linkFormForShot(false, L"");
                // the page without the Feedback tab
                gui.setFeedback(false, 41003, true);
                gui.communityForShot(0, linked, now);
                pump();
                shoot(gui.windowHandle(), "main_page_community_dev.png");
                gui.setFeedback(true, 41003, true);
            }
            // The crew's name and its voice channel: named crews, Join voice
            // where the bot made a channel (the last one of an older build,
            // without a name); the player's own with its channel, and without
            // one while its handle is not linked; a long Discord name beside
            // Join voice; the post form's crew name typed, too short, with a
            // link, and turned down for it. Made-up names; nothing is asked
            // of the service.
            {
                namespace L = SCMiner::DiscordLink;
                std::vector<C::Crew> named = crews;
                named[0].linked = true;
                named[0].rep = L::Rep{12, 1};
                named[0].name = "Aaron Halo quanta run";
                named[0].voice = "https://discord.gg/kV3xQm8Z";
                named[1].linked = true;
                named[1].rep = L::Rep{3, 0};
                named[1].name = "Two Golems on Monox";
                named[1].voice = "https://discord.gg/Hq7Lp2Wd";
                named[2].name = "Daymar gems, new players welcome";
                gui.communityForShot(0, named, now);
                pump();
                shoot(gui.windowHandle(), "main_page_community_voice.png");
                C::Crew own = C::along("Argo MOLE", "Nyx - Keeger Belt", 60, "LIVE");
                own.id = "3f9c0a7d21b84e60";
                own.handle = "Ravaxx";
                own.discord = ".ravaxx";
                own.name = "Keeger Belt run";
                own.text = "MOLE run in the Keeger Belt, need 2 turret operators. EU evening, voice on Discord.";
                own.ends = now + 2 * 3600 + 52 * 60;
                own.posted = own.ends - 3 * 3600;
                own.linked = true;
                own.rep = L::Rep{4, 0};
                own.voice = "https://discord.gg/Rx4vNt9K";
                L::State mine;
                mine.read = true;
                mine.linked = true;
                mine.handle = "Ravaxx";
                mine.discord = ".ravaxx";
                mine.since = now - 3 * 86400;
                mine.rep = L::Rep{4, 0};
                gui.ownLinkForShot(mine);
                gui.communityForShot(0, {own, named[0], named[1], named[2]}, now);
                gui.ownCrewForShot(own);
                pump();
                shoot(gui.windowHandle(), "main_page_community_voice_own.png");
                own.linked = false;
                own.rep = L::Rep{};
                own.voice.clear();
                gui.ownLinkForShot(L::State{});
                gui.communityForShot(0, {own, named[0], named[1], named[2]}, now);
                gui.ownCrewForShot(own);
                pump();
                shoot(gui.windowHandle(), "main_page_community_voice_unlinked.png");
                gui.ownCrewForShot(C::Crew{});
                std::vector<C::Crew> longer = named;
                longer[0].discord = "quantainium.hauler_keeger.belt01";
                longer[0].name = "Quantainium haul, two turrets go";
                gui.communityForShot(0, longer, now);
                pump();
                shoot(gui.windowHandle(), "main_page_community_voice_long.png");
                const std::wstring said =
                    L"MOLE run in the Keeger Belt, need 2 turret operators. EU evening, voice on Discord.";
                const auto turnedDown = [&](const char* code) {
                    C::Answer answer;
                    answer.what = "post";
                    answer.status = 400;
                    answer.code = code;
                    answer.outcome = C::outcome(answer.status, answer.code);
                    return answer;
                };
                gui.communityForShot(0, named, now);
                gui.crewNameForShot(L"Keeger Belt run");
                gui.crewFormForShot(true, L".ravaxx", said, 3);
                pump();
                shoot(gui.windowHandle(), "main_page_community_form_name.png");
                gui.crewNameForShot(L"Ke");
                gui.crewFormForShot(true, L".ravaxx", said, 2);
                pump();
                shoot(gui.windowHandle(), "main_page_community_form_name_short.png");
                gui.crewNameForShot(L"Keeger.gg run");
                gui.crewFormForShot(true, L".ravaxx", said, 2);
                pump();
                shoot(gui.windowHandle(), "main_page_community_form_name_link.png");
                gui.crewNameForShot(L"Keeger Belt run");
                gui.crewFormForShot(true, L".ravaxx", said, 2, 2, turnedDown("name"));
                pump();
                shoot(gui.windowHandle(), "main_page_community_form_name_refused.png");
                // (a link the service saw beside a character beyond ASCII)
                gui.crewNameForShot(L"\u00B7keeger.gg run");
                gui.crewFormForShot(true, L".ravaxx", said, 2, 2, turnedDown("link"));
                pump();
                shoot(gui.windowHandle(), "main_page_community_form_name_link_refused.png");
                gui.crewFormForShot(false, L"", L"", 1);
                gui.crewNameForShot(L"");
            }
            gui.communityForShot(1, crews, now);
            gui.feedbackForShot(L"", L"", 1, 0, 0);
            pump();
            shoot(gui.windowHandle(), "main_page_community_feedback.png");
            gui.communityForShot(0, {}, now);
            gui.railPickForShot(SCMiner::MinerGUI::RailItem::Scan);
            pump();
        }
        // The Feedback page, as the rail opens it: empty, the debug folder
        // ticked as at every start; a message of three lines and a name
        // typed; the same with the tick off; the debug folder going up; sent,
        // the name still there; sent and the debug folder not, the service
        // having refused it; and one the service could not be reached for.
        // The page's state is set and nothing is sent or picked: the run
        // gives the window no way to send.
        {
            namespace F = SCMiner::Feedback;
            const std::wstring message = L"The rock panel reads nothing from the MOLE's pilot seat.\n"
                                         L"Since 4.10.3, the turrets are fine.\nSnapshot taken with Ctrl+Alt+S.";
            const std::int64_t mb = 1024 * 1024;
            gui.railPickForShot(SCMiner::MinerGUI::RailItem::Community);
            gui.communityForShot(1, {}, 0);
            gui.feedbackForShot(L"", L"", 1, 0, 0);
            pump();
            shoot(gui.windowHandle(), "main_page_feedback.png");
            gui.feedbackForShot(message, L"Stonecutter", 2, 0, 0);
            pump();
            shoot(gui.windowHandle(), "main_page_feedback_typed.png");
            gui.feedbackForShot(message, L"Stonecutter", 2, 0, 0);
            gui.feedbackDebugForShot(false, F::DebugOutcome::None, 0, 0, 0);
            pump();
            shoot(gui.windowHandle(), "main_page_feedback_untick.png");
            gui.feedbackForShot(message, L"Stonecutter", 1, 1, 0);
            gui.feedbackDebugForShot(true, F::DebugOutcome::None, 0, 12 * mb + mb / 3, 28 * mb + mb / 2);
            pump();
            shoot(gui.windowHandle(), "main_page_feedback_upload.png");
            gui.feedbackForShot(L"", L"Stonecutter", 1, 2, 201);
            gui.feedbackDebugForShot(true, F::DebugOutcome::Sent, 201, 0, 0);
            pump();
            shoot(gui.windowHandle(), "main_page_feedback_sent.png");
            gui.feedbackForShot(L"", L"Stonecutter", 1, 2, 201);
            gui.feedbackDebugForShot(true, F::DebugOutcome::Refused, 0, 0, 0);
            pump();
            shoot(gui.windowHandle(), "main_page_feedback_sent_nodebug.png");
            gui.feedbackForShot(message, L"Stonecutter", 1, 2, 0);
            pump();
            shoot(gui.windowHandle(), "main_page_feedback_failed.png");
            gui.feedbackForShot(L"", L"", 1, 0, 0);
            gui.communityForShot(0, {}, 0);
            gui.railPickForShot(SCMiner::MinerGUI::RailItem::Scan);
            pump();
        }
        // The foot while Bedrock reads a terminal by itself, as at Levski's
        // cargo office on 29 October 2026: no row held still yet; 4 of the
        // 14 wares the log listed for its BUY list; 24 rows of LOCAL MARKET
        // VALUE, which the log does not list; the BUY list whole; and the
        // picture left to check once the player has gone
        if (!rows.empty()) {
            auto listOf = [&](int id, int side, size_t count) {
                auto shot = shotOf(id);
                shot->automatic = true;
                shot->side = side;
                shot->rows.clear();
                for (size_t i = 0; i < count; i++) shot->rows.push_back(rows[i % rows.size()]);
                return shot;
            };
            auto readingOf = [&](const std::vector<std::shared_ptr<D::Shot>>& shots, const std::vector<int>& lengths,
                                 int reading) {
                SCMiner::MinerGUI::DatarunnerState state = stateOf(shots, false);
                state.lengths = lengths;
                state.reading = reading >= 0;
                state.readingShot = (std::max)(reading, 0);
                return state;
            };
            const auto buy = listOf(11, 1, 4);
            const auto sell = listOf(12, 2, 24);
            const auto whole = listOf(13, 1, 14);
            gui.setDatarunner(readingOf({}, {}, 0));
            pump();
            shoot(gui.windowHandle(), "main_datarunner_reading.png");
            gui.setDatarunner(readingOf({buy}, {14}, buy->id));
            pump();
            shoot(gui.windowHandle(), "main_datarunner_reading_rows.png");
            gui.setDatarunner(readingOf({buy, sell}, {14, 0}, sell->id));
            pump();
            shoot(gui.windowHandle(), "main_datarunner_reading_sell.png");
            gui.setDatarunner(readingOf({whole}, {14}, whole->id));
            pump();
            shoot(gui.windowHandle(), "main_datarunner_reading_all.png");
            gui.setDatarunner(readingOf({buy}, {14}, -1));
            pump();
            shoot(gui.windowHandle(), "main_datarunner_left.png");
            gui.setDatarunner(SCMiner::MinerGUI::DatarunnerState());
            pump();
        }
    }
}

}  // namespace SCMiner::dev_detail

#endif  // BEDROCK_DEV_TOOLS || !_WIN32
