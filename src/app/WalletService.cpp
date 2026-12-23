// The Wallet page's figures: Game Telemetry's stream read on a thread of its
// own (TelemetryFeed.h) - with the passphrase the game keeps in its settings
// -, the aUEC balance it tells kept in sessions in its channel's wallet file
// (Wallet.h), and what the page is to say while there is none.
#include "AppInternal.h"
#include "AppPaths.h"
#include "GameFiles.h"
#include "GameLogPlaces.h"
#include "SaleCheck.h"
#include "WalletKinds.h"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <fstream>
#include <future>

namespace SCMiner {

// Which ship each entitlement is (WalletLog.h): kept in ships.txt, one
// "<entitlement> <class>" a line; the channel's older logs read for it once,
// on a thread of its own, and "# logbackups read" written then
void Application::serviceWalletShips() {
    const std::filesystem::path file = AppPaths::data() / "ships.txt";
    if (!walletShipsLoaded_) {
        walletShipsLoaded_ = true;
        std::ifstream in(file, std::ios::binary);
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line == "# logbackups read") walletShipsScanned_ = true;
            const size_t space = line.find(' ');
            if (line.empty() || line[0] == '#' || space == std::string::npos) continue;
            walletLog_.ships().learn(line.substr(0, space), line.substr(space + 1));
        }
        walletShipsSaved_ = walletLog_.shipsLearned();
        if (!walletLog_.ships().ships().empty()) walletLog_.learned();
    }
    if (!walletShipsScanned_ && !walletShipScan_.busy() && !library_.gameLog().empty()) {
        std::vector<std::filesystem::path> logs;
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator(library_.gameLog().parent_path() / "logbackups", ec)) {
            if (entry.path().extension() == ".log") logs.push_back(entry.path());
        }
        std::sort(logs.begin(), logs.end(), [](const std::filesystem::path& a, const std::filesystem::path& b) {
            std::error_code e;
            return std::filesystem::last_write_time(a, e) < std::filesystem::last_write_time(b, e);
        });
        const auto stop = walletShipStop_;
        walletShipScan_.start([logs, stop]() { return shipsIn(logs, stop.get()); });
    }
    bool learned = walletLog_.shipsLearned() != walletShipsSaved_;
    if (walletShipScan_.ready()) {
        // (what the live log taught stays: it is the newer)
        const std::map<std::string, std::string> live = walletLog_.ships().ships();
        // (an exception in the job: as older logs that name no ship)
        for (const auto& [entitlement, cls] :
             walletShipScan_.take("[wallet] older logs").value_or(std::vector<std::pair<std::string, std::string>>())) {
            if (!live.count(entitlement)) learned |= walletLog_.ships().learn(entitlement, cls);
        }
        walletShipsScanned_ = !walletShipStop_->load();
        learned = true;
        walletLog_.learned();
    }
    if (!learned) return;
    walletShipsSaved_ = walletLog_.shipsLearned();
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (walletShipsScanned_) out << "# logbackups read\n";
    for (const auto& [entitlement, cls] : walletLog_.ships().ships()) out << entitlement << ' ' << cls << '\n';
}

// Game Telemetry's passphrase (5.0 PTU 13359551 on): the game takes no call
// without it, makes one once the option is on and keeps it in the channel's
// settings file. Read there - the channel whose log Bedrock reads - as often
// as the stream is tried while it does not come: the player can have a new
// one made, and the game drops its apps then. Where the game turns it down,
// or Bedrock finds none, the one the player typed into the Settings goes
// (GameTelemetry::passphraseToSend).
void Application::serviceTelemetryPassphrase(const Telemetry::Feed::State& state) {
    if (state.turnedDown && !telemetryTurnedDownSaid_) {
        std::cout << "\nGame Telemetry: the game turns the call down - no passphrase, or an old one" << std::endl;
    }
    telemetryTurnedDownSaid_ = state.turnedDown;
    // ...and the Star Citizen page says so beside the log's channel
    const std::string turnedDown =
        state.turnedDown && !library_.gameLog().empty() ? library_.gameLog().parent_path().filename().string()
                                                        : std::string();
    if (gui_ && turnedDown != telemetryTurnedDownShown_) {
        telemetryTurnedDownShown_ = turnedDown;
        gui_->setGameTelemetryTurnedDown(turnedDown);
    }
    const auto now = std::chrono::steady_clock::now();
    if (state.connected || now - lastPassphraseLook_ < std::chrono::milliseconds(Telemetry::AGAIN_MS)) return;
    lastPassphraseLook_ = now;
    std::string game;
    if (!library_.gameLog().empty()) {
        GameFiles::Channel channel;
        channel.folder = library_.gameLog().parent_path();
        game = GameTelemetry::passphrase(channel);
    }
    telemetryFeed_->setPassphrase(
        GameTelemetry::passphraseToSend(game, telemetryTyped_, state.turnedDown, state.turnedDownWith));
}

void Application::serviceWallet() {
    if (!gui_) return;
    const auto now = std::chrono::steady_clock::now();
    if (now - lastWalletLook_ < std::chrono::milliseconds(250)) return;
    lastWalletLook_ = now;
    const long long secondsNow = (long long)std::time(nullptr);
    bool changed = false;
    if (!telemetryFeed_) {
        telemetryFeed_ = std::make_unique<Telemetry::Feed>();
        serviceTelemetryPassphrase(Telemetry::Feed::State());   // (for its first call)
        telemetryFeed_->start();
        changed = true;
    }
    const Telemetry::Feed::State state = telemetryFeed_->look();
    serviceTelemetryPassphrase(state);
    takeTelemetrySeat(state);
    if (state.connected && state.connectedAt != walletStreamAt_) {
        // a stream come up: the game it is from - its process's start, and
        // its channel below - and a balance held anew
        walletStreamAt_ = state.connectedAt;
        walletGame_ = GameFiles::gameStarted();
        walletStreamFolder_.clear();
        walletSettle_ = Settle(WALLET_SETTLE_MS);
        walletTaken_ = false;
        std::cout << "\nGame Telemetry: the game's stream is up" << std::endl;
    }
    // The channel a balance is of: the running game's, not the log followed
    // (that turns to it up to 30 s later); no balance is taken before it is
    // known. Without a stream, the followed log's wallet is shown
    if (state.connected && walletStreamFolder_.empty()) {
        walletStreamFolder_ = GameLogPlaces::runningChannel(library_.gameLog(), GameLogPlaces::gameExes(),
                                                            GameLogPlaces::WRITTEN_SINCE_SLACK,
                                                            GameLogPlaces::gameLogs());
    }
    const bool channelKnown = state.connected && !walletStreamFolder_.empty();
    changed |= showWalletOf(channelKnown ? walletStreamFolder_ : library_.gameLog().parent_path());
    bool live = false;
    if (channelKnown && state.last.actor && state.last.uec > 0) {
        const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
        long long held = 0;
        if (walletSettle_.hold(state.last.uec, ms, held)) {
            // (at the moment it was first seen at that figure, not three seconds on)
            const long long firstSeen = secondsNow - (ms - walletSettle_.since()) / 1000;
            changed |= wallet_->seen(held, firstSeen, walletGame_);
            walletTaken_ = true;
        } else if (walletTaken_) {
            wallet_->still(secondsNow);   // (not before: the session would be the last game's)
        }
        // the page has a balance once one has held in this stream
        live = walletTaken_;
    }
    serviceWalletActivity(live, secondsNow);
    if (!state.connected && walletStreamAt_ != 0 && walletMode_ == (int)MinerGUI::WalletView::Live) {
        std::cout << "\nGame Telemetry: the game's stream is down" << std::endl;
        wallet_->flush();
    }

    // What made the session's changes, as soon as the log, the terminals'
    // deals or a refinery order's bill tells it: a change for three minutes
    // after it, and every change of the session for three minutes after
    // Bedrock started - the log is read from its start again then
    if (walletStartedAt_ == 0) walletStartedAt_ = secondsNow;
    serviceWalletShips();
    if (!wallet_->sessions().empty() && now - lastWalletLabel_ >= std::chrono::seconds(2)) {
        lastWalletLabel_ = now;
        // the game's texts of the log's channel, for the items' names - and the
        // labels that hold an item's class where its name belongs, named once
        // for these texts
        if (!library_.gameLog().empty()) walletLog_.setTexts(GameTexts::keptText(library_.gameLog().parent_path()));
        if (walletLog_.texts() != walletRenamedWith_ && walletLog_.namesKnown()) {
            walletRenamedWith_ = walletLog_.texts();
            changed |= renameLabels(*wallet_, walletLog_) > 0;
        }
        const bool starting = secondsNow - walletStartedAt_ < 180;
        // a ship learned since: the session's claims named again
        const bool shipsNew = walletLog_.shipsLearned() != walletShipsNamed_;
        walletShipsNamed_ = walletLog_.shipsLearned();
        const long long sessionFrom = wallet_->sessions().back().from;
        // The open session's sales that wait for their check against UEX's prices, in LIVE's wallet (SaleCheck.h):
        // found when the session is new here, then each one labelled below
        if (sessionFrom != walletSalesOf_) {
            walletSalesOf_ = sessionFrom;
            walletSalesWaiting_.clear();
            if (saleCheckFor(walletChannel_)) {
                walletSalesWaiting_ = salesUnchecked(*wallet_, library_.trades().trades());
            }
        }
        std::vector<std::pair<long long, long long>> open;   // when, how much
        for (const Wallet::Change& c : wallet_->sessions().back().changes) {
            if (labelWanted(c.what, c.at, secondsNow, starting, shipsNew)) open.emplace_back(c.at, c.delta);
        }
        if (!open.empty()) {
            const std::vector<Trade> trades = library_.trades().trades();
            std::vector<MoneyEvent> events = walletLog_.named();
            for (const Trade& t : trades) {
                if (t.refused) continue;
                MoneyEvent e = eventOf(t);
                if (e.ms >= (sessionFrom - 60) * 1000) events.push_back(std::move(e));
            }
            for (const RefineryOrder& o : refineryOrders_.orders()) {
                MoneyEvent e;
                if (eventOf(o, e)) events.push_back(std::move(e));
            }
            for (const auto& [at, delta] : open) {
                const std::string what = whatMade(at, delta, events);
                if (!what.empty()) changed |= wallet_->label(at, what);
                // ...a sale's price to be held against UEX's best in its system, in LIVE's wallet (SaleCheck.h)
                if (!what.empty() && saleCheckFor(walletChannel_) && saleBehind(at, delta, what, trades)) {
                    walletSalesWaiting_.push_back(at);
                }
            }
        }
        // ...each held against UEX's prices once young ones are there - a wait has serviceUex fetch them
        if (uexPrices_ && !walletSalesWaiting_.empty()) {
            changed |= checkSalesWaiting(*wallet_, walletSalesWaiting_, library_.trades().trades(), *uexPrices_,
                                         secondsNow - uexFetchedAt_);
        }
    }

    // With no balance: the game running or not, and Game Telemetry on in its
    // settings or not (as the Settings' look last found it)
    using V = MinerGUI::WalletView;
    V::Mode mode = V::Closed;
    if (live) {
        mode = V::Live;
    } else if (state.connected) {
        mode = V::Waiting;   // the stream up, the game still loading
    } else {
        if (gui_->walletPageShown() && now - lastWalletGameLook_ >= std::chrono::seconds(5)) {
            lastWalletGameLook_ = now;
            walletGameRunning_ = gameProcessUp();
        }
        bool offered = false, on = telemetryWanted_ == 1;
        for (const GameTelemetry::Channel& c : telemetryChannels_) {
            offered |= c.hasOption;
            on |= c.hasOption && c.on;
        }
        const bool off = telemetryLooked_ && offered && !on;
        // ...or on, and the game's server did not start, as its log says
        const bool refused = walletGameRunning_ && telemetryStartup_.refusedPort() > 0;
        mode = off ? V::Off : refused ? V::Refused : walletGameRunning_ ? V::Waiting : V::Closed;
    }
    // ...and for the plugins that read the player's money or seat
    if (plugins_ && plugins_->wantsPlayer()) {
        auto who = std::make_shared<Plugins::Player>();
        if (live && !wallet_->sessions().empty()) {
            const Wallet::Session& s = wallet_->sessions().back();
            who->walletKnown = true;
            who->balance = s.last();
            who->updated = (std::max)(s.to, s.from);
            who->sessionFrom = s.from;
            who->sessionStart = s.first;
            for (const Wallet::Change& c : s.changes) {
                who->changes.push_back({c.at, c.delta, c.balance, c.what, walletKindOf(c.what)});
            }
        }
        if (telemetrySeat_.known) {
            who->seatKnown = true;
            who->pilot = telemetrySeat_.pilot;
            who->onFoot = telemetrySeat_.onFoot;
            who->turret = telemetrySeat_.turret;
            who->shipClass = telemetrySeat_.ship;
            if (!who->shipClass.empty()) who->shipName = GameState::label(who->shipClass);
        }
        plugins_->setPlayer(std::move(who));
    }
    // (in view: again every 5 s while the balance comes in - the chart's end
    // - else once a minute, a card naming its day TODAY or YESTERDAY as of
    // then)
    if (changed || (int)mode != walletMode_ ||
        (gui_->walletPageShown() && now - lastWalletPush_ >= std::chrono::seconds(mode == V::Live ? 5 : 60))) {
        walletMode_ = (int)mode;
        lastWalletPush_ = now;
        V view;
        view.mode = mode;
        view.sessions = wallet_->sessions();
        view.now = secondsNow;
        view.port = telemetryStartup_.refusedPort();
        view.channel = walletChannel_;
        gui_->setWallet(std::move(view));
    }
}

bool Application::showWalletOf(const std::filesystem::path& folder) {
    if (wallet_ && folder == walletFolder_) return false;
    walletFolder_ = folder;
    bool split = false;
    if (!walletSplitTried_ && !folder.empty()) {
        walletSplitTried_ = true;
        const int moved = splitWalletByChannel(AppPaths::data(), folder);
        if (moved > 0) {
            std::cout << "\nWallet: " << moved << " session(s) of other channels moved to theirs" << std::endl;
        }
        split = moved > 0;
    }
    const std::string channel = GameFiles::channelOf(folder);
    const std::filesystem::path file = AppPaths::data() / AppPaths::channelFile(Wallet::FILE_NAME, channel);
    if (wallet_ && file == walletFile_ && !split) return false;
    if (wallet_) wallet_->flush();
    wallet_ = std::make_unique<Wallet>(file);
    wallet_->load();
    walletFile_ = file;
    walletChannel_ = AppPaths::fileChannel(channel);
    // (the labels named for the game's texts anew: renameLabels)
    walletRenamedWith_.clear();
    return true;
}

}  // namespace SCMiner
