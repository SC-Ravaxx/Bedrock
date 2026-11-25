// Plugins (PluginHost): set up, fed, their views pushed to the window, their
// actions and fetches served.
#include "AppInternal.h"

namespace SCMiner {

// ---------------------------------------------------------------------------
// Plugins (PluginHost.h): found in the data folder and started once the
// window is up, fed the live log through the library's reading of it and
// the older logs a while every round, and put in from the server's list
// when the player asks for one in the Plugins window.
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
        why.text = p->info().problem.empty() ? "STOPPED - " + p->error() : p->info().problem;
        view.items = {why};
        if (p->info().problem.empty()) {
            UiItem again;
            again.kind = UiItem::Kind::Buttons;
            again.optionIds = {"bedrock:restart"};
            again.options = {"Start again"};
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
    for (auto& e : list) e.busy = (e.id == pluginBusy_);
    gui_->setPlugins(std::move(list), pluginServerNote_);
}

void Application::fetchForPlugins(const std::string& id, const std::string& url) {
    pluginBusy_ = id;
    // A package goes with the install's number (none with stats=0), so that
    // the server counts plugin downloads by install; the list goes without.
    std::vector<std::string> headers = id.empty() ? std::vector<std::string>() : installHeader();
    pluginJob_ = std::async(std::launch::async, [id, url, headers]() {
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
}

void Application::pluginAction(const std::string& id, const std::string& action) {
    if (!plugins_) return;
    if (action == "refresh") {
        if (pluginJob_.valid()) {
            pluginListQuiet_ = false;   // (the list asked for behind the window: now by the player)
            return;
        }
        if (pluginIndexUrl_.empty()) {
            pluginServerNote_ = "No plugin server in this build";
            pushPlugins();
            return;
        }
        pluginServerNote_ = "Checking for plugins...";
        fetchForPlugins("", pluginIndexUrl_);
    } else if (action == "install") {
        if (pluginJob_.valid()) return;
        const auto offer = std::find_if(pluginOffers_.begin(), pluginOffers_.end(),
                                        [&](const Plugins::Offer& o) { return o.id == id; });
        if (offer == pluginOffers_.end()) return;
        const std::string url = Plugins::packageUrl(pluginIndexUrl_, offer->url);
        if (url.empty()) return;
        std::cout << "[plugins] fetching " << id << " " << offer->version << std::endl;
        fetchForPlugins(id, url);
    } else if (action == "remove") {
        std::string why;
        if (plugins_->remove(id, why)) {
            std::cout << "[plugins] " << id << " removed" << std::endl;
        } else {
            pluginServerNote_ = "Could not remove it - " + why;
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
    // The server's list behind the window as well, while a plugin is put in:
    // with the update check - at the start and once an hour, update=0 stops
    // both -, so that the rail shows an update before the list is opened
    if (updateCheck_ && !pluginIndexUrl_.empty() && !pluginJob_.valid() && now >= pluginListDue_ &&
        !plugins_->found().empty()) {
        pluginListDue_ = now + std::chrono::minutes(UPDATE_RECHECK_MINUTES);
        pluginListQuiet_ = true;
        fetchForPlugins("", pluginIndexUrl_);
    }
    // ...and what the server sent
    if (pluginJob_.valid() && pluginJob_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        const PluginFetch f = pluginJob_.get();
        pluginBusy_.clear();
        if (f.id.empty()) {
            std::string why = f.why;
            std::vector<Plugins::Offer> offers;
            if (f.ok && Plugins::readIndex(f.body, offers, why)) {
                pluginOffers_ = offers;
                pluginServerNote_.clear();
                std::cout << "[plugins] the server offers " << offers.size() << std::endl;
            } else {
                // (a list asked for behind the window fails unseen: the
                // player asked for nothing)
                if (!pluginListQuiet_) pluginServerNote_ = "Plugin list not available - " + why;
                std::cout << "[plugins] list: " << why << std::endl;
            }
            pluginListQuiet_ = false;
        } else {
            std::string id, why = f.why;
            if (f.ok && Plugins::unpack(f.body, plugins_->root(), plugins_->keys(), plugins_->acceptsUnsigned(), id, why)) {
                plugins_->load();
                plugins_->restart(id);
                pluginServerNote_.clear();
                std::cout << "[plugins] " << id << " installed" << std::endl;
            } else {
                pluginServerNote_ = "Not installed - " + why;
                std::cout << "[plugins] " << f.id << ": " << why << std::endl;
            }
        }
        pushPlugins();
    }
}

}  // namespace SCMiner
