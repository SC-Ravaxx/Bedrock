// Language files from the server (LangFeed.h): looked at once the window is up
// a while, then with the update check's setting and hour; a newer file for the
// language chosen is taken for the next start.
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
    langFeedDue_ = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    // the file the language in use came from, for Settings
    langAtStart_ = Lang::configured();
    langDateAtStart_ =
        LangFeed::fileFor(langAtStart_, AppPaths::data(), AppPaths::program(), LangFeed::trustedKeys()).date;
    if (gui_) gui_->setLanguageFile(langDateAtStart_, false);
}

void Application::serviceLangFeed() {
    const auto now = std::chrono::steady_clock::now();
    const std::string code = Lang::configured();
    if (!langFeedJob_.busy() && now >= langFeedDue_ && LangFeed::asks(langFeedUrl_, updateCheck_, code)) {
        langFeedDue_ = now + std::chrono::minutes(UPDATE_RECHECK_MINUTES);
        langFeedJob_.start([url = langFeedUrl_, code, data = AppPaths::data(), program = AppPaths::program()] {
            return LangFeed::look(url, code, data, program, LangFeed::trustedKeys(), LangFeed::overWeb());
        });
    }
    if (!langFeedJob_.ready()) return;
    const std::optional<LangFeed::Outcome> out = langFeedJob_.take("[language] look");
    if (!out) return;
    for (const std::string& line : out->lines) std::cout << line << std::endl;
    if (gui_ && out->inUseNextStart && out->code == langAtStart_) gui_->setLanguageFile(langDateAtStart_, true);
}

}  // namespace SCMiner
