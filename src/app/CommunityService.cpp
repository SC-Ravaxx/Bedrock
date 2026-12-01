// The Community page's crews and Bedrock's service (Crews.h): the list, the
// player's own crew - posted, kept alive, extended, removed - and a report
// of someone else's. Each request off the UI thread; what came of it is
// handed to the window by serviceCommunity, on the loop's round.
#include "AppInternal.h"

#include "Crews.h"
#include "Https.h"

namespace SCMiner {

namespace {

// One POST to a crew's route, its body JSON: the status (0 where no answer
// came) and the answer whatever the status
std::pair<int, std::string> crewPost(const std::string& url, std::vector<std::string> headers,
                                     const std::string& body) {
    headers.push_back("Content-Type: application/json");
    HttpAnswer answer;
    httpsPost(url, headers, body, answer, 64 * 1024);
    return {answer.status, answer.body};
}

}  // namespace

// The list, when the page opens and every minute while its Crews tab shows
// (the page asks): one ask at a time, none without the service's address
void Application::askCrews() {
    const std::string base = refineryServiceUrl();
    if (base.empty() || crewListJob_.valid()) return;
    try {
        crewListJob_ = std::async(std::launch::async, [url = base + "/v1/crews", headers = installHeader()]() {
            CrewReply reply;
            std::string why;
            // (a list of 100 crews is some 60 KB)
            if (httpsGet(url, headers, reply.body, why, 512 * 1024)) reply.status = 200;
            return reply;
        });
    } catch (const std::system_error&) {
        // no thread to be had: the next ask
    }
}

// Post clicked: the player's crew with the handle off the game, the ship and
// the place the header shows, the PC's time zone and the game's channel. The
// Discord name is kept for the next time.
void Application::postCrew(const std::string& discord, const std::string& text) {
    if (!gui_) return;
    const std::string name = Crews::discordName(discord);
    if (Crews::discordFits(name) && name != crewDiscord_) {
        crewDiscord_ = name;
        saveRegionConfig();
    }
    const std::string body = Crews::body(gameHandle_.handle(), discord, text, shipModel_, crewPlace_,
                                         Crews::utcOffsetMinutes(std::time(nullptr)),
                                         RockScans::channelKind(library_.channel()), BEDROCK_VERSION);
    if (body.empty() || refineryServiceUrl().empty()) {
        // (the page sends nothing that does not fit; were it to, this is
        // what the service would say)
        gui_->crewAnswered("post", Crews::Outcome::Refused, "", 0);
        return;
    }
    crewQueue_.push_back(CrewRequest{"post", "", body});
}

// Extend or Remove on the player's own crew
void Application::ownCrew(const std::string& what) {
    if (crewId_.empty() || (what != "extend" && what != "remove")) return;
    crewQueue_.push_back(CrewRequest{what, crewId_, ""});
}

// Report on someone else's
void Application::reportCrew(const std::string& id) {
    if (!Crews::idFits(id) || id == crewId_) return;
    crewQueue_.push_back(CrewRequest{"report", id, ""});
}

void Application::startCrewRequest(const CrewRequest& request) {
    const std::string base = refineryServiceUrl();
    if (base.empty()) return;
    const bool post = request.what == "post";
    const std::string path = post ? std::string("/v1/crews") : Crews::path(request.id, request.what.c_str());
    if (path.empty()) return;
    std::vector<std::string> headers = installHeader();
    // the player's own crew: its key along
    if (request.what == "alive" || request.what == "extend" || request.what == "remove") {
        if (request.id != crewId_ || crewToken_.empty()) return;
        headers.push_back(Crews::tokenHeader(crewToken_));
    }
    try {
        crewJob_ = std::async(std::launch::async, [url = base + path, headers, body = post ? request.body : std::string("{}")]() {
            auto [status, answer] = crewPost(url, headers, body);
            return CrewReply{status, std::move(answer)};
        });
        crewJobNow_ = request;
    } catch (const std::system_error&) {
        // no thread to be had: it did not go
        if (gui_) gui_->crewAnswered(request.what, Crews::Outcome::NoConnection, request.id, 0);
    }
}

void Application::serviceCommunity() {
    if (!gui_) return;
    const auto now = std::chrono::steady_clock::now();
    if (crewListJob_.valid() && crewListJob_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        const CrewReply reply = crewListJob_.get();
        const Crews::List list = reply.status == 200 ? Crews::list(reply.body) : Crews::List{};
        gui_->crewsAnswered(list, list.read ? Crews::Outcome::Done : Crews::Outcome::NoConnection);
    }
    if (crewJob_.valid() && crewJob_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        const CrewReply reply = crewJob_.get();
        const CrewRequest request = crewJobNow_;
        crewJobNow_ = CrewRequest{};
        Crews::Outcome outcome = Crews::outcome(reply.status, Crews::codeOf(reply.body));
        std::string id = request.id;
        long long ends = 0;
        const auto drop = [&] {
            if (request.id != crewId_) return;
            crewId_.clear();
            crewToken_.clear();
        };
        if (request.what == "post") {
            const Crews::Posted posted = Crews::posted(reply.body);
            if (outcome == Crews::Outcome::Done && posted.read) {
                // listed: its key kept in memory, a sign of life in five minutes
                crewId_ = id = posted.id;
                crewToken_ = posted.token;
                ends = posted.ends;
                crewAliveAt_ = now + std::chrono::seconds(Crews::ALIVE_SECONDS);
            } else if (outcome == Crews::Outcome::Done) {
                outcome = Crews::Outcome::NoConnection;   // an answer not of the service's form
            }
        } else if (request.what == "alive" || request.what == "extend") {
            if (outcome == Crews::Outcome::Done) ends = Crews::endsOf(reply.body);
            else if (outcome == Crews::Outcome::Gone || outcome == Crews::Outcome::NotYours) drop();
        } else if (request.what == "remove") {
            // gone, or not this token's: removed all the same
            if (outcome == Crews::Outcome::Done || outcome == Crews::Outcome::Gone ||
                outcome == Crews::Outcome::NotYours) {
                drop();
            }
        }
        gui_->crewAnswered(request.what, outcome, id, ends);
    }
    // the player's crew alive, every five minutes while it is listed
    if (!crewId_.empty() && now >= crewAliveAt_) {
        crewAliveAt_ = now + std::chrono::seconds(Crews::ALIVE_SECONDS);
        crewQueue_.push_back(CrewRequest{"alive", crewId_, ""});
    }
    while (!crewJob_.valid() && !crewQueue_.empty()) {
        const CrewRequest next = crewQueue_.front();
        crewQueue_.pop_front();
        startCrewRequest(next);
    }
}

// Bedrock closing: the player's crew taken off the list and out of
// #crew-finder, three seconds at most - where the service does not answer
// by then, its sign of life stops and it ends on its own within a quarter
// of an hour
void Application::removeCrewAtClose() {
    const std::string base = refineryServiceUrl();
    const std::string path = Crews::path(crewId_, "remove");
    if (base.empty() || path.empty() || crewToken_.empty()) return;
    std::vector<std::string> headers = installHeader();
    headers.push_back(Crews::tokenHeader(crewToken_));
    crewId_.clear();
    crewToken_.clear();
    const auto done = std::make_shared<std::promise<void>>();
    std::future<void> finished = done->get_future();
    try {
        // a thread of its own, let go: an answer that does not come does
        // not keep Bedrock open
        std::thread([url = base + path, headers, done]() {
            crewPost(url, headers, "{}");
            done->set_value();
        }).detach();
    } catch (const std::system_error&) {
        return;
    }
    finished.wait_for(std::chrono::milliseconds(Crews::CLOSE_MS));
}

}  // namespace SCMiner
