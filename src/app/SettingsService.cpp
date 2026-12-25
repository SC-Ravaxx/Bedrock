// The Settings window's boxes that reach outside Bedrock: Game Telemetry in
// the game's own settings files (GameTelemetry) and a passphrase of the
// player's own for it, Bedrock opened with the RSI Launcher (LauncherStart),
// and the language for the next start.
#include "AppInternal.h"
#include "Lang.h"
#include "LauncherStart.h"
#include "LabelSetting.h"
#include "WholeFile.h"

#include <algorithm>

namespace SCMiner {

void Application::setupSettings() {
    if (!gui_) return;
    // an entry left from a folder Bedrock has been moved out of points here
    // again, and the waiter runs where it should
    LauncherStart::keep();
    gui_->setLauncherStart(LauncherStart::isOn(), LauncherStart::available(), std::string());
    gui_->setLauncherStartCallback([this](bool on) { setLauncherStart(on); });
    gui_->setGameTelemetryCallback([this](bool on) { setGameTelemetryWanted(on); });
    pushGameTelemetry();
    // ...and the passphrase of the player's own its field keeps, for when
    // the game's will not do (serviceTelemetryPassphrase)
    telemetryTyped_ = WholeFile::readSealed(AppPaths::data() / GameTelemetry::TYPED_FILE);
    gui_->setTelemetryPassphrase(telemetryTyped_);
    gui_->setTelemetryPassphraseCallback([this](const std::string& passphrase) { setTelemetryPassphrase(passphrase); });
    // the General page's languages: a choice is written to region_config.txt
    // and read at the next start (the fonts and the windows' titles are set
    // as Bedrock starts); the language in use stays until then
    {
        const std::vector<std::string> codes = Lang::available();
        std::vector<std::wstring> by;
        for (const std::string& code : codes) by.push_back(Lang::translatorOf(code));
        gui_->setLanguages(codes, Lang::configured(), by);
    }
    gui_->setLanguageCallback([this](const std::string& code) {
        languagePicked(*gui_, langSchedule_, code, [this](const std::string& chosen) { rememberLanguage(chosen); });
    });
    // ...and the Overlay page's box for the label under the game's marker
    setupMarkerLabelTick();
}

void Application::rememberLanguage(const std::string& code) {
    Lang::remember(code);
    saveRegionConfig();
    std::cout << "\nLanguage for the next start: " << (code.empty() ? "English" : code) << std::endl;
}

void Application::setLauncherStart(bool on) {
    std::string why;
    const bool done = LauncherStart::setOn(on, why);
    std::cout << "\nStart with the RSI Launcher: " << (on ? "on" : "off") << (done ? std::string() : " - " + why)
              << std::endl;
    if (gui_) gui_->setLauncherStart(LauncherStart::isOn(), LauncherStart::available(), done ? std::string() : why);
}

// The box ticked or not: every channel whose game has the option is to be
// so. Written at once where the game is closed; else when it closes.
void Application::setGameTelemetryWanted(bool on) {
    telemetryWanted_ = on ? 1 : 0;
    telemetryNote_.clear();
    lastTelemetryLook_ = {};
    std::cout << "\nGame Telemetry: " << (on ? "on" : "off") << " asked for" << std::endl;
    pushGameTelemetry();
    serviceGameTelemetry();
}

void Application::pushGameTelemetry() {
    if (gui_) {
        gui_->setGameTelemetry(telemetryChannels_, telemetryLooked_, telemetryWanted_, telemetryGameRunning_,
                               telemetryNote_);
    }
}

// A passphrase typed into the Star Citizen page, or the one there taken out:
// kept sealed beside the player's data and in play from the next call that
// needs it. The console says that, never what it is.
void Application::setTelemetryPassphrase(const std::string& passphrase) {
    telemetryTyped_ = passphrase;
    const std::filesystem::path file = AppPaths::data() / GameTelemetry::TYPED_FILE;
    bool kept = true;
    if (passphrase.empty()) {
        std::error_code ec;
        std::filesystem::remove(file, ec);
        kept = !ec;
    } else {
        kept = WholeFile::writeSealed(file, passphrase);
    }
    std::cout << "\nGame Telemetry: "
              << (passphrase.empty() ? "no passphrase of the player's own"
                                     : "a passphrase of the player's own, for when the game turns its own down")
              << (kept ? "" : " - not written") << std::endl;
    lastPassphraseLook_ = {};
}

// A look at the channels while the Star Citizen page is open - every few
// seconds, the game's exe read once - and, while a change waits, every two:
// once the game is closed it is written. Off the UI thread, one at a time.
void Application::serviceGameTelemetry() {
    if (telemetryJob_.busy()) {
        if (!telemetryJob_.ready()) return;
        // (an exception in the job: the channels as last looked, nothing written, and why)
        std::string why;
        const std::optional<TelemetryLook> came = telemetryJob_.take("[telemetry] look", &why);
        TelemetryLook done = came.value_or(TelemetryLook{telemetryChannels_, why, false});
        telemetryChannels_ = std::move(done.channels);
        telemetryLooked_ = true;
        if (done.wrote) {
            std::cout << "\nGame Telemetry: " << (telemetryWanted_ == 1 ? "on" : "off")
                      << " in the game's settings (a backup first)" << std::endl;
            telemetryWanted_ = -1;
        } else if (!done.note.empty()) {
            std::cout << "\nGame Telemetry: not changed - " << done.note << std::endl;
            telemetryWanted_ = -1;
            telemetryNote_ = done.note;
        }
        pushGameTelemetry();
    }
    if (library_.gameLog().empty()) return;
    // the running game's server not started, as its log says: the Star
    // Citizen page says so beside the log's channel
    const int refused = telemetryGameRunning_ ? telemetryStartup_.refusedPort() : 0;
    if (refused != telemetryRefusedShown_ && gui_) {
        telemetryRefusedShown_ = refused;
        gui_->setGameTelemetryRefused(library_.gameLog().parent_path().filename().string(), refused);
    }
    // (the Wallet page and the tour's first page say too whether the option
    // is on)
    const bool shown = gui_ && (gui_->gamePageShown() || gui_->walletPageShown() || gui_->tourTelemetryShown());
    if (telemetryWanted_ < 0 && !shown) return;
    const auto now = std::chrono::steady_clock::now();
    if (telemetryLooked_ && now - lastTelemetryLook_ < std::chrono::seconds(telemetryWanted_ >= 0 ? 2 : 5)) return;
    lastTelemetryLook_ = now;
    // the main loop's answer, two seconds old at most; the job looks again
    // itself before it writes
    const bool running = gameProcessUp();
    if (running != telemetryGameRunning_) {
        telemetryGameRunning_ = running;
        pushGameTelemetry();
    }
    const int wanted = running ? -1 : telemetryWanted_;
    const std::filesystem::path folder = library_.gameLog().parent_path();
    const std::filesystem::path backups = GameFiles::where().root;
    GameTelemetry::Cache* cache = &telemetryCache_;
    telemetryJob_.start([folder, backups, wanted, cache]() {
        TelemetryLook out;
        out.channels = GameTelemetry::look(folder, *cache);
        if (wanted < 0) return out;
        const std::vector<GameFiles::Channel> all = GameFiles::channels(folder);
        bool again = false;
        for (GameTelemetry::Channel& c : out.channels) {
            if (!c.hasOption || c.on == (wanted == 1)) continue;
            const auto at =
                std::find_if(all.begin(), all.end(), [&](const GameFiles::Channel& g) { return g.name == c.name; });
            if (at == all.end()) continue;
            // (the game started since the look: it waits for it again)
            const bool running = GameFiles::gameRunning();
            std::string why;
            if (GameTelemetry::apply(*at, wanted == 1, backups, running, why)) {
                c.on = wanted == 1;
            } else if (running) {
                again = true;
            } else if (out.note.empty()) {
                out.note = englishNote(TR_NOOP("{0}: {1}"), {c.name, why});
            }
        }
        out.wrote = !again && out.note.empty();
        return out;
    });
}

// ---- the label under the game's signal marker: Settings > Overlay's box ----

namespace LabelSetting {

std::string configLine(bool on) {
    return std::string("marker_label=") + (on ? "1" : "0");
}

bool readConfigLine(const std::string& line, bool& on) {
    const std::string key = "marker_label=";
    if (line.compare(0, key.size(), key) != 0) return false;
    try {
        on = std::stoi(line.substr(key.size())) != 0;
    } catch (const std::exception&) {
    }
    return true;
}

}  // namespace LabelSetting

void Application::setupMarkerLabelTick() {
    if (!gui_) return;
    gui_->setMarkerLabelTick(markerLabelOn_);
    gui_->setMarkerLabelCallback([this](bool on) { setMarkerLabelOn(on); });
}

// The box ticked or not, kept in region_config.txt at once. Off takes the
// label down now, not at the main loop's next round, and keeps it down; on,
// the next accepted reading puts it up (MarkerLabelWindow::allow).
void Application::setMarkerLabelOn(bool on) {
    markerLabelOn_ = on;
    saveRegionConfig();
    if (gui_) gui_->setMarkerLabelTick(markerLabelOn_);
    tendMarkerLabel();
}

}  // namespace SCMiner
