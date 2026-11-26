// What goes to Bedrock's service: rock scans (rock_scans.csv, the share) and
// the Feedback page's message.
#include "AppInternal.h"

namespace SCMiner {

// The rock the view took, for rock_scans.csv: where and from which ship -
// the place as rockPlace() decides it, a place of the ore tables or none
// (the header may say more: a station, a gateway), and a place set by hand
// when it is such a place
void Application::noteRockScan(const RockStats& look, int rows, float labelScale) {
    const std::string place = placeOverride_.empty() ? gameState_.rockPlace() : rockPlaceByHand(placeOverride_);
    const long long observed = (long long)std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    rockScans_.taken(shownRock_, look, observed, RockScans::shipKind(seatShip()), place, rows, labelScale);
    keepRockScans();
}

// Each rock gone off view, a line in debug/rock_scans.csv once its wait is
// over (Recorder): its figures, the list where the view read it, the place
// and the ship - in a release too, for what the player wants to work out
// from their own rocks
void Application::keepRockScans(bool all) {
    const long long now = (long long)std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    const std::vector<RockScans::Scan> done = all ? rockScans_.done() : rockScans_.done(now);
    if (done.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(dataPath("debug"), ec);
    const std::string path = dataPath("debug") + "/rock_scans.csv";
    // a file with other columns in it starts over
    if (std::filesystem::exists(path, ec)) {
        std::ifstream in(path);
        std::string first;
        std::getline(in, first);
        in.close();
        while (!first.empty() && (first.back() == '\r' || first.back() == '\n')) first.pop_back();
        if (first != RockScans::CSV_HEADER) std::filesystem::rename(path, dataPath("debug") + "/rock_scans.old.csv", ec);
    }
    const bool fresh = !std::filesystem::exists(path, ec);
    std::ofstream out(path, std::ios::app);
    if (!out.is_open()) return;
    if (fresh) out << RockScans::CSV_HEADER << std::endl;
    for (const RockScans::Scan& scan : done) {
        const std::time_t secs = (std::time_t)scan.observed;
        std::tm local{};
        localtime_s(&local, &secs);
        char when[40] = {};
        std::strftime(when, sizeof(when), "%Y-%m-%d %H:%M:%S", &local);
        out << RockScans::csvLine(scan, when) << std::endl;
        // ...and to the service, where the player shares
        if (rockShare_ && !refineryServiceUrl().empty() && RockScans::sendable(scan)) rockShareQueue_.push_back(scan);
    }
    while (rockShareQueue_.size() > 500) rockShareQueue_.pop_front();
}

void Application::tendRockScans() {
    const auto now = std::chrono::steady_clock::now();
    if (now - rockScansTended_ < std::chrono::seconds(1)) return;
    rockScansTended_ = now;
    if (ScreenCapture::gameViewport()) {
        rockGameUp_ = true;
        keepRockScans();
        return;
    }
    if (!rockScans_.holding() && !rockGameUp_) return;
    // The game put away: the rock on view waits as one off view does, and is
    // done half a minute on rather than when Bedrock closes
    rockScans_.gone();
    if (rockGameUp_ && !gameUp()) {
        // ...or closed: none of its rocks comes back on view, so each is done
        // now, and what waits for the service goes at once rather than with
        // the next report two minutes on - Bedrock may well be closed next
        rockGameUp_ = false;
        keepRockScans(true);
        if (!rockShareQueue_.empty()) rockShareNext_ = now;
        return;
    }
    keepRockScans();
}

void Application::setRockShare(bool on) {
    rockShare_ = on;
    if (!on) rockShareQueue_.clear();
    saveRegionConfig();
    if (gui_) gui_->setRockShare(rockShare_, !refineryServiceUrl().empty());
}

// The rocks, fifty at most to a report, off the UI thread: the first at
// once, then every two minutes while there are any, or as soon as fifty
// wait. Where the service could not be reached or was busy they wait two
// minutes, where it has had enough from this address ten; a report it
// turned down goes.
void Application::serviceRockShare() {
    const std::string base = refineryServiceUrl();
    if (base.empty()) return;
    const auto now = std::chrono::steady_clock::now();
    if (rockShareJob_.valid() && rockShareJob_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        const int status = rockShareJob_.get();
        if (status == 0 || status >= 500 || status == 429) {
            if (rockShare_) rockShareQueue_.insert(rockShareQueue_.begin(), rockShareSending_.begin(), rockShareSending_.end());
            rockShareRetry_ = now + std::chrono::minutes(status == 429 ? 10 : 2);
        } else if (status >= 400) {
            std::cout << "\nRock scans: the service turned a report down (" << status << ")" << std::endl;
        }
        rockShareSending_.clear();
    }
    if (rockShareJob_.valid() || !rockShare_ || rockShareQueue_.empty() || now < rockShareRetry_) return;
    if (now < rockShareNext_ && rockShareQueue_.size() < RockScans::ROCKS_PER_REPORT) return;
    while (!rockShareQueue_.empty() && rockShareSending_.size() < RockScans::ROCKS_PER_REPORT) {
        rockShareSending_.push_back(rockShareQueue_.front());
        rockShareQueue_.pop_front();
    }
    rockShareNext_ = now + std::chrono::minutes(2);
    const int game = !library_.channel().empty() && library_.live() ? library_.liveGameVersion() : 0;
    std::vector<std::string> headers = installHeader();
    headers.push_back("Content-Type: application/json");
    try {
        rockShareJob_ = std::async(std::launch::async, [url = base + "/v1/rocks/observations", headers,
                                                        body = RockScans::body(rockShareSending_, BEDROCK_VERSION, game,
                                                                               library_.channel(), rockSession_)]() {
            HttpAnswer answer;
            httpsPost(url, headers, body, answer, 64 * 1024);
            return answer.status;
        });
    } catch (const std::system_error&) {
        // no thread to be had: they go on the next round
        rockShareQueue_.insert(rockShareQueue_.begin(), rockShareSending_.begin(), rockShareSending_.end());
        rockShareSending_.clear();
    }
}

// ---- a message from the Feedback page (Feedback.h) -----------------------

// The game's version as a message carries it, and as the rock scans send
// theirs: LIVE's, where the log is LIVE's; 0 otherwise
int Application::feedbackGame() {
    return !library_.channel().empty() && library_.live() ? library_.liveGameVersion() : 0;
}

// Send clicked: the message to the service and, with the page's tick, the
// debug folder after it - picked, the user's name masked and zipped in
// memory, never written anywhere - all on one job off the UI thread
// (Feedback::send). One attempt; the page is told how far the zip is and
// what came of it all (serviceFeedback), and keeps the message where it did
// not go.
void Application::sendFeedback(const std::string& text, const std::string& name, bool debugFolder) {
    if (!gui_) return;
    if (feedbackJob_.valid()) return;   // (one at a time: the page sends none while one is on its way)
    const std::string base = refineryServiceUrl();
    if (base.empty()) {
        gui_->feedbackAnswered(Feedback::Result{});   // (no entry in the rail without the address)
        return;
    }
    if (Feedback::fault(text, name) != Feedback::Fault::None) {
        // (the page sends nothing that does not fit; were it to, this is
        // what the service would say)
        Feedback::Result tooLarge;
        tooLarge.status = 413;
        gui_->feedbackAnswered(tooLarge);
        return;
    }
    const std::filesystem::path folder = debugFolder ? AppPaths::data() / "debug" : std::filesystem::path();
    const int game = feedbackGame();
    const std::string channel = library_.channel();
    const std::vector<std::string> install = installHeader();
    const auto upload = std::make_shared<FeedbackUpload>();
    feedbackUpload_ = upload;
    try {
        feedbackJob_ = std::async(std::launch::async, [base, install, text, name, game, channel, folder, upload]() {
            // the debug folder as it goes; no folder, or nothing in it: no zip
            std::string zip;
            if (!folder.empty()) {
                const std::vector<DebugZip::Entry> picked =
                    DebugZip::pick(folder, DebugZip::masksHere(), Feedback::DEBUG_MOST);
                if (!picked.empty()) zip = DebugZip::zip(picked);
            }
            const std::string body = Feedback::body(text, name, BEDROCK_VERSION, game, channel, Feedback::platform(),
                                                    (std::int64_t)zip.size());
            const Feedback::Post post = [&](const std::string& path, const std::vector<std::string>& headers,
                                            const std::string& payload, const Feedback::Progress& progress,
                                            std::string& said) {
                std::vector<std::string> all = install;
                all.insert(all.end(), headers.begin(), headers.end());
                HttpAnswer answer;
                httpsPost(base + path, all, payload, answer, 64 * 1024, progress);
                said = answer.body;
                return answer.status;
            };
            return Feedback::send(body, zip, post, [upload](std::int64_t sent, std::int64_t total) {
                upload->total = total;
                upload->sent = sent;
            });
        });
    } catch (const std::system_error&) {
        gui_->feedbackAnswered(Feedback::Result{});   // no thread to be had: it did not go
    }
}

void Application::serviceFeedback() {
    if (!gui_) return;
    // what the page says goes along with a message, told when it changes:
    // the log names the game's version some time after the start
    const int game = feedbackGame();
    const bool install = !installId_.empty();
    if (game != feedbackGameTold_ || install != feedbackInstallTold_) {
        feedbackGameTold_ = game;
        feedbackInstallTold_ = install;
        gui_->setFeedback(!refineryServiceUrl().empty(), game, install);
    }
    if (!feedbackJob_.valid()) return;
    if (feedbackJob_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        gui_->feedbackAnswered(feedbackJob_.get());
    } else if (feedbackUpload_) {
        // how far the zip is: the page draws itself again where its MB change
        gui_->feedbackProgress(feedbackUpload_->sent.load(), feedbackUpload_->total.load());
    }
}

}  // namespace SCMiner
