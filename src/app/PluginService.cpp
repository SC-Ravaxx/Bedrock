// Plugins (PluginHost): set up, fed, their views pushed to the window, their
// actions and fetches served.
#include "AppInternal.h"
#include "Lang.h"

#include <utility>

namespace SCMiner {

// ---------------------------------------------------------------------------
// Plugins (PluginHost.h): found in the data folder and started once the
// window is up, fed the live log through the library's reading of it and
// the older logs a while every round, and put in from the server's list
// when the player asks for one in the Plugins window. The list comes along
// with the update check as well, for the sidebar to count updates.
// ---------------------------------------------------------------------------
void Application::setUpPlugins() {
    const std::filesystem::path data = AppPaths::data();
#ifdef BEDROCK_DEV_TOOLS
    const bool acceptUnsigned = true;    // a developer runs his own as he writes them
#else
    const bool acceptUnsigned = false;
#endif
    plugins_ = std::make_unique<Plugins::Host>(data / "plugins", data / "plugin_data", BEDROCK_VERSION,
                                               Plugins::trustedKeys(), acceptUnsigned);
    if (!library_.gameLog().empty()) plugins_->setGameFolder(library_.gameLog().parent_path());
    plugins_->load();
    library_.setLiveSink([this](std::string_view line) {
        if (plugins_) plugins_->liveLine(line);
        // (and what moved the aUEC, for the Wallet: WalletService.cpp; and
        // whether Game Telemetry's server came up)
        walletLog_.line(line);
        telemetryStartup_.line(line);
    });
    pluginIndexUrl_ = Plugins::indexUrlBeside(updateUrl_.empty() ? std::string(BEDROCK_UPDATE_URL) : updateUrl_);
#ifdef BEDROCK_DEV_TOOLS
    // ...or a list of a developer's own, an address or a file
    if (const char* own = std::getenv("SCMINER_PLUGIN_INDEX")) pluginIndexUrl_ = own;
#endif
    for (const auto& info : plugins_->found()) {
        const Plugins::Plugin* p = plugins_->plugin(info.id);
        std::cout << "[plugins] " << info.id << " " << info.version << ": "
                  << (p && p->running() ? std::string("running") : info.problem.empty() && p ? p->error() : info.problem)
                  << std::endl;
    }
    // the server's list first asked for once the window is up a while
    pluginListDue_ = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    if (!gui_) return;
    gui_->setPluginCallbacks(
        [this](const std::string& id, Plugins::UiState& state) { return pluginView(id, state); },
        [this](const std::string& id, const std::string& action) { pluginAction(id, action); });
    pushPlugins();
}

MinerGUI::PluginView Application::pluginView(const std::string& id, Plugins::UiState& state) {
    MinerGUI::PluginView view;
    Plugins::Plugin* p = plugins_ ? plugins_->plugin(id) : nullptr;
    if (!p) return view;
    // the plugin stopped: why, and the way to start it again (the list of
    // plugins hears of it with the next round - see servicePlugins)
    if (state.clicked == "bedrock:restart") {
        state.clicked.clear();
        plugins_->restart(id);
        p = plugins_->plugin(id);   // a new one
        if (!p) return view;
    }
    if (p->running()) view.items = plugins_->draw(id, state);
    // ...and what a click in it put on the clipboard
    const std::string copied = p->takeCopy();
    if (!copied.empty() && gui_) gui_->copyText(copied);
    view.title = p->title();
    view.subtitle = p->subtitle();
    if (!p->running()) {
        using Plugins::UiItem;
        UiItem why;
        why.kind = UiItem::Kind::Text;
        why.tone = UiItem::Tone::Bad;
        why.text = p->info().problem.empty() ? englishNote(TR_NOOP("STOPPED - {0}"), {p->error()}) : p->info().problem;
        view.items = {why};
        if (p->info().problem.empty()) {
            UiItem again;
            again.kind = UiItem::Kind::Buttons;
            again.optionIds = {"bedrock:restart"};
            again.options = {TR_NOOP("Start again")};
            again.kinds = {"primary"};
            view.items.push_back(again);
        }
    }
    return view;
}

void Application::pushPlugins() {
    if (!plugins_ || !gui_) return;
    std::vector<MinerGUI::PluginEntry> list;
    for (const auto& info : plugins_->found()) {
        MinerGUI::PluginEntry e;
        e.id = info.id;
        e.name = info.name;
        e.version = info.version;
        e.description = info.description;
        e.installed = true;
        e.problem = info.problem;
        e.shown = !pluginsHidden_.count(info.id);
        e.icon = info.icon;
        const Plugins::Plugin* p = plugins_->plugin(info.id);
        e.running = p && p->running();
        if (p && !e.running && info.problem.empty()) e.error = p->error();
        int done = 0, all = 0;
        if (plugins_->readingHistory(info.id, &done, &all)) {
            e.historyDone = done;
            e.historyAll = all;
        }
        list.push_back(e);
    }
    for (const auto& offer : pluginOffers_) {
        auto at = std::find_if(list.begin(), list.end(), [&](const MinerGUI::PluginEntry& e) { return e.id == offer.id; });
        if (at == list.end()) {
            MinerGUI::PluginEntry e;
            e.id = offer.id;
            e.name = offer.name;
            list.push_back(e);
            at = list.end() - 1;
        }
        at->offered = offer.version;
        at->offeredNeeds = offer.needs;
        at->offeredText = offer.description;
    }
    for (auto& e : list) e.busy = e.id == pluginBusy_ || e.id == pluginInstallNext_;
    gui_->setPlugins(std::move(list), pluginNote_.empty() ? pluginListNote_ : pluginNote_);
}

void Application::fetchForPlugins(const std::string& id, const std::string& url) {
    pluginBusy_ = id;
    // A package goes with the install's number (none with stats=0), so that
    // the server counts plugin downloads by install; the list goes without.
    std::vector<std::string> headers = id.empty() ? std::vector<std::string>() : installHeader();
    const bool going = pluginJob_.start([id, url, headers]() {
        PluginFetch f;
        f.id = id;
        if (url.rfind("https://", 0) == 0) {
            f.ok = httpsGet(url, headers, f.body, f.why);
            return f;
        }
#ifdef BEDROCK_DEV_TOOLS
        // a developer's list on his own disk, and the plugins beside it
        std::ifstream in(std::filesystem::path(url), std::ios::binary);
        f.body.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        f.ok = !f.body.empty();
        if (!f.ok) f.why = "the file cannot be read";
#else
        f.why = "no https address";
#endif
        return f;
    });
    if (!going) pluginBusy_.clear();   // no thread to be had: nothing on its way
}

void Application::pluginAction(const std::string& id, const std::string& action) {
    if (!plugins_) return;
    if (action == "refresh") {
        if (pluginIndexUrl_.empty()) {
            pluginListNote_ = TR_NOOP("No plugin server in this build");
        } else if (!pluginJob_.busy()) {
            pluginNote_.clear();
            pluginListNote_ = TR_NOOP("Checking for plugins...");
            fetchForPlugins("", pluginIndexUrl_);
        } else if (pluginBusy_.empty()) {
            // the list asked for behind the window is on its way: the
            // player's now, what fails of it shown
            pluginListQuiet_ = false;
            pluginNote_.clear();
            pluginListNote_ = TR_NOOP("Checking for plugins...");
        }
    } else if (action == "install") {
        if (pluginJob_.busy()) {
            // a fetch on its way - the list behind the window, most likely:
            // this one follows it (servicePlugins)
            pluginInstallNext_ = id;
        } else {
            const auto offer = std::find_if(pluginOffers_.begin(), pluginOffers_.end(),
                                            [&](const Plugins::Offer& o) { return o.id == id; });
            const std::string url =
                offer == pluginOffers_.end() ? std::string() : Plugins::packageUrl(pluginIndexUrl_, offer->url);
            if (!url.empty()) {
                std::cout << "[plugins] fetching " << id << " " << offer->version << std::endl;
                fetchForPlugins(id, url);
            }
        }
    } else if (action == "remove") {
        std::string why;
        if (plugins_->remove(id, why)) {
            std::cout << "[plugins] " << id << " removed" << std::endl;
        } else {
            pluginNote_ = englishNote(TR_NOOP("Could not remove it - {0}"), {why});
        }
    } else if (action == "restart") {
        plugins_->restart(id);
    } else if (action == "show" || action == "hide") {
        // on the rail or not; it runs either way
        if (action == "show") pluginsHidden_.erase(id);
        else pluginsHidden_.insert(id);
        saveRegionConfig();
    }
    pushPlugins();
}

void Application::servicePlugins() {
    if (!plugins_) return;
    if (!library_.gameLog().empty()) plugins_->setGameFolder(library_.gameLog().parent_path());
    plugins_->tick(8);
    const auto now = std::chrono::steady_clock::now();
    // a plugin's window drawn anew when the plugin heard something - four
    // times a second at most: while the older logs are read, it hears
    // something every round
    if (gui_ && now - pluginDrawnAt_ > std::chrono::milliseconds(250)) {
        pluginDrawnAt_ = now;
        for (const auto& info : plugins_->found()) {
            if (plugins_->takeChanged(info.id)) gui_->pluginChanged(info.id);
        }
    }
    if (gui_) {
        std::string id, note;
        while (plugins_->takeNote(id, note)) gui_->setPluginNote(id, note);
    }
    // The list anew when what it shows moved: how far the older logs are,
    // and which plugins run - once a second at most
    {
        unsigned long long look = 0;
        for (const auto& info : plugins_->found()) {
            int done = 0, all = 0;
            plugins_->readingHistory(info.id, &done, &all);
            const Plugins::Plugin* p = plugins_->plugin(info.id);
            look = look * 31u + (unsigned long long)done * 7u + (unsigned long long)all + (p && p->running() ? 1u : 0u);
        }
        if (look != pluginPushedLook_ && now - pluginPushedAt_ > std::chrono::seconds(1)) {
            pluginPushedLook_ = look;
            pluginPushedAt_ = now;
            pushPlugins();
        }
    }
    // The server's list behind the window as well, while a plugin is put in,
    // so that the sidebar counts updates before Plugins is opened: with the
    // update check's setting (update=0 stops both) and hour
    if (updateCheck_ && !pluginIndexUrl_.empty() && !pluginJob_.busy() && now >= pluginListDue_ &&
        !plugins_->found().empty()) {
        pluginListQuiet_ = true;
        fetchForPlugins("", pluginIndexUrl_);
    }
    // ...and what the server sent
    if (pluginJob_.ready()) {
        // (an exception in the job: a fetch that failed, and why)
        std::string why;
        const std::optional<PluginFetch> came = pluginJob_.take("[plugins] fetch", &why);
        const PluginFetch f = came.value_or(PluginFetch{pluginBusy_, false, std::string(), why});
        pluginBusy_.clear();
        if (f.id.empty()) {
            std::string why = f.why;
            std::vector<Plugins::Offer> offers;
            if (f.ok && Plugins::readIndex(f.body, offers, why)) {
                pluginOffers_ = offers;
                pluginListNote_.clear();
                // a list read, asked for or not, is the hour's
                pluginListDue_ = now + std::chrono::minutes(UPDATE_RECHECK_MINUTES);
                std::cout << "[plugins] the server offers " << offers.size() << std::endl;
            } else {
                // Not asked for again behind the window: a list that failed
                // is the player's to retry, as the update check is (Check
                // again). What fails behind the window is not shown.
                pluginListDue_ = std::chrono::steady_clock::time_point::max();
                if (!pluginListQuiet_) pluginListNote_ = englishNote(TR_NOOP("Plugin list not available - {0}"), {why});
                std::cout << "[plugins] list: " << why << std::endl;
            }
            pluginListQuiet_ = false;
        } else {
            std::string id, why = f.why;
            if (f.ok && Plugins::unpack(f.body, plugins_->root(), plugins_->keys(), plugins_->acceptsUnsigned(), id, why)) {
                plugins_->load();
                plugins_->restart(id);
                pluginNote_.clear();
                std::cout << "[plugins] " << id << " installed" << std::endl;
            } else {
                pluginNote_ = englishNote(TR_NOOP("Not installed - {0}"), {why});
                std::cout << "[plugins] " << f.id << ": " << why << std::endl;
            }
        }
        pushPlugins();
        // an Install clicked while that was on its way
        if (!pluginInstallNext_.empty()) pluginAction(std::exchange(pluginInstallNext_, std::string()), "install");
    }
}

}  // namespace SCMiner
