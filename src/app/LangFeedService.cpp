// Language files from the server (LangFeed.h): looked at once the window is up
// a while, then with the update check's setting and hour; a newer file for the
// language chosen is taken for the next start. The same list is what Settings
// offers beside the files here, and a language picked from it is taken at once.
#include "AppInternal.h"
#include "Lang.h"
#include "LangFeed.h"
#include "WholeFile.h"

namespace SCMiner {

namespace LangFeed {

Fetch overWeb() {
    return [](const std::string& url, std::size_t cap, std::string& body, std::string& why) {
        if (url.rfind("https://", 0) == 0) return httpsGet(url, {}, body, why, static_cast<std::int64_t>(cap));
#ifdef BEDROCK_DEV_TOOLS
        // a developer's server folder on his own disk
        if (WholeFile::readUpTo(std::filesystem::path(url), cap, body)) return true;
        why = "the file cannot be read";
#else
        why = "no https address";
#endif
        return false;
    };
}

}  // namespace LangFeed

void Application::setUpLangFeed() {
    langFeedUrl_ = LangFeed::indexUrlBeside(updateUrl_.empty() ? std::string(BEDROCK_UPDATE_URL) : updateUrl_);
    // ...or a developer's own, an address or a file
    if (const char* own = DEV_ENV("SCMINER_LANG_INDEX")) langFeedUrl_ = own;
    // first looked at once the window is up a while
    langSchedule_.due = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    // the file the language in use came from, for Settings
    langAtStart_ = Lang::configured();
    langDateAtStart_ =
        LangFeed::fileFor(langAtStart_, AppPaths::data(), AppPaths::program(), LangFeed::trustedKeys()).date;
    if (gui_) gui_->setLanguageFile(langDateAtStart_, false);
}

void Application::serviceLangFeed() {
    const auto now = std::chrono::steady_clock::now();
    const std::string code = Lang::configured();
    if (!langFeedJob_.busy()) {
        const LangFeed::Ask ask =
            LangFeed::nextAsk(langSchedule_, now, std::chrono::minutes(UPDATE_RECHECK_MINUTES), langFeedUrl_,
                              updateCheck_, code, gui_ && gui_->languagesShown());
        if (ask != LangFeed::Ask::Nothing) {
            langFeedJob_.start([ask, schedule = langSchedule_, url = langFeedUrl_, code, data = AppPaths::data(),
                                program = AppPaths::program()] {
                return LangFeed::request(ask, schedule, url, code, data, program, LangFeed::trustedKeys(),
                                         LangFeed::overWeb());
            });
        }
    }
    if (!langFeedJob_.ready()) return;
    std::optional<LangFeed::Outcome> out = langFeedJob_.take("[language] look");
    if (!out) {
        // (a pick waiting fails with it rather than being started over and over)
        out.emplace();
        out->picked = langSchedule_.picked;
    }
    for (const std::string& line : out->lines) std::cout << line << std::endl;
    if (!gui_) return;
    languageAnswered(*gui_, langSchedule_, *out, [this](const std::string& chosen) { rememberLanguage(chosen); });
    if (out->inUseNextStart && out->code == langAtStart_) gui_->setLanguageFile(langDateAtStart_, true);
}

void Application::languagePicked(MinerGUI& gui, LangFeed::Schedule& schedule, const std::string& code,
                                 const LanguageChoice& choose) {
    const bool fetch = gui.languageOnServer(code);
    schedule.picked = fetch ? code : std::string();
    if (!fetch) choose(code);
}

void Application::languageAnswered(MinerGUI& gui, LangFeed::Schedule& schedule, const LangFeed::Outcome& out,
                                   const LanguageChoice& choose) {
    // (false for a pick the player has clicked away from since)
    const bool wanted = !out.picked.empty() && out.picked == schedule.picked;
    LangFeed::answered(schedule, out);
    if (out.listRead) {
        std::vector<std::string> codes;
        for (const LangFeed::Entry& entry : out.listed) codes.push_back(entry.code);
        gui.setServerLanguages(codes);
    }
    if (!out.taken.empty()) {
        if (wanted) choose(out.code);
        gui.languageArrived(out.code, out.translator, wanted || out.code == Lang::configured());
    } else if (wanted) {
        gui.languageFailed(out.picked, out.result);
    }
}

}  // namespace SCMiner
