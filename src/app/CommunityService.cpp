// The Community page's crews and Bedrock's service (Crews.h): the list, the
// player's own crew - posted, kept alive, extended, removed - and a report
// of someone else's; the Discord link (DiscordLink.h): a code sent, a
// handle's link and rep asked. Each request off the UI thread, to the
// community address; what came of it is handed to the window by
// serviceCommunity, on the loop's round.
#include "AppInternal.h"

#include "Crews.h"
#include "DiscordLink.h"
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
    const std::string base = communityServiceUrl();
    if (base.empty() || crewListJob_.valid()) return;
    try {
        crewListJob_ = std::async(std::launch::async, [url = base + "/v1/crews", headers = communityHeaders()]() {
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

// What goes along with a post now: the ship and the place the header shows,
// the PC's time zone and the game's channel
Crews::Crew Application::crewAlong() const {
    return Crews::along(shipModel_, crewPlace_, Crews::utcOffsetMinutes(std::time(nullptr)),
                        RockScans::channelKind(library_.channel()));
}

// Post clicked: the player's crew - its name `title` - with the handle off the
// game and what goes along. The Discord name is kept for the next time.
void Application::postCrew(const std::string& discord, const std::string& title, const std::string& text) {
    if (!gui_) return;
    const std::string name = Crews::discordName(discord);
    if (Crews::discordFits(name) && name != crewDiscord_) {
        crewDiscord_ = name;
        saveRegionConfig();
    }
    const Crews::Crew along = crewAlong();
    const std::string handle = gameHandle_.handle();
    const std::string body =
        Crews::body(handle, discord, title, text, along.ship, along.place, along.tz, along.channel, BEDROCK_VERSION);
    if (body.empty() || communityServiceUrl().empty()) {
        // (the page sends nothing that does not fit; were it to, this is
        // what the service would say)
        Crews::Answer refused;
        refused.what = "post";
        refused.outcome = Crews::Outcome::Refused;
        gui_->crewAnswered(refused);
        return;
    }
    // what it lists once it went: the answer adds its id and end
    CrewRequest post{"post", "", body, Crews::listedAs(handle, discord, title, text, along, Crews::Posted{})};
    crewQueue_.push_back(std::move(post));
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
    const std::string base = communityServiceUrl();
    if (base.empty()) return;
    const bool post = request.what == "post";
    const std::string path = post ? std::string("/v1/crews") : Crews::path(request.id, request.what.c_str());
    if (path.empty()) return;
    std::vector<std::string> headers = communityHeaders();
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
        Crews::Answer lost;
        lost.what = request.what;
        lost.id = request.id;
        if (gui_) gui_->crewAnswered(lost);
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
        Crews::Answer answer;
        answer.what = request.what;
        answer.status = reply.status;
        answer.code = Crews::codeOf(reply.body);
        answer.outcome = Crews::outcome(reply.status, answer.code);
        answer.id = request.id;
        const auto drop = [&] {
            if (request.id != crewId_) return;
            crewId_.clear();
            crewToken_.clear();
        };
        if (request.what == "post") {
            const Crews::Posted posted = Crews::posted(reply.body);
            if (answer.outcome == Crews::Outcome::Done && posted.read) {
                // listed - in place of one listed before, which the service
                // ended: its key kept in memory, a sign of life in five minutes
                crewId_ = answer.id = posted.id;
                crewToken_ = posted.token;
                answer.ends = posted.ends;
                answer.crew = Crews::listedAs(request.crew.handle, request.crew.discord, request.crew.name,
                                              request.crew.text, request.crew, posted);
                crewAliveAt_ = now + std::chrono::seconds(Crews::ALIVE_SECONDS);
            } else if (answer.outcome == Crews::Outcome::Done) {
                answer.outcome = Crews::Outcome::NoConnection;   // an answer not of the service's form
            }
        } else if (request.what == "alive" || request.what == "extend") {
            if (answer.outcome == Crews::Outcome::Done) answer.ends = Crews::endsOf(reply.body);
            else if (answer.outcome == Crews::Outcome::Gone || answer.outcome == Crews::Outcome::NotYours) drop();
        } else if (request.what == "remove") {
            // gone, or not this token's: removed all the same
            if (answer.outcome == Crews::Outcome::Done || answer.outcome == Crews::Outcome::Gone ||
                answer.outcome == Crews::Outcome::NotYours) {
                drop();
            }
        }
        gui_->crewAnswered(answer);
    }
    // what goes along with a post, for the form to show it as it would go
    gui_->setCrewAlong(crewAlong());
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
    serviceLink();
}

// Bedrock closing: the player's crew taken off the list and out of
// #crew-finder, three seconds at most - where the service does not answer
// by then, its sign of life stops and it ends on its own within a quarter
// of an hour
void Application::removeCrewAtClose() {
    const std::string base = communityServiceUrl();
    const std::string path = Crews::path(crewId_, "remove");
    if (base.empty() || path.empty() || crewToken_.empty()) return;
    std::vector<std::string> headers = communityHeaders();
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

// ---- the community address --------------------------------------------------

std::string Application::communityServiceUrl() {
    const char* dev = DEV_ENV("SCMINER_COMMUNITY_URL");
#ifdef BEDROCK_COMMUNITY_URL
    const std::string built = BEDROCK_COMMUNITY_URL;
#else
    const std::string built;
#endif
    return Crews::communityAddress(dev, built, refineryServiceUrl());
}

std::vector<std::string> Application::communityHeaders() const {
    return Crews::headers(installHeader(), Crews::TEST_BUILD);
}

// ---- the Discord link (DiscordLink.h) -----------------------------------------

// Link clicked: the code typed, with the handle off the game - never one
// typed. One at a time: the form sends none while one is on its way.
void Application::sendLinkCode(const std::string& typedCode) {
    if (!gui_ || linkJob_.valid()) return;
    const std::string base = communityServiceUrl();
    const std::string body = DiscordLink::body(typedCode, gameHandle_.handle(), BEDROCK_VERSION);
    if (base.empty() || body.empty()) {
        // (the form sends nothing that cannot go; were it to, this is what
        // the service would say)
        DiscordLink::Sent refused;
        refused.outcome = DiscordLink::Outcome::Refused;
        gui_->linkAnswered(refused);
        return;
    }
    try {
        linkJob_ = std::async(std::launch::async,
                              [url = base + DiscordLink::LINK_PATH, headers = communityHeaders(), body]() {
                                  auto [status, answer] = crewPost(url, headers, body);
                                  return CrewReply{status, std::move(answer)};
                              });
    } catch (const std::system_error&) {
        gui_->linkAnswered(DiscordLink::Sent{});   // no thread to be had: it did not go
    }
}

// A handle's link and rep - the player's own when the page opens and right
// after a link, a crew's when its rep is clicked: queued, asked one at a
// time, a handle waiting already not twice
void Application::askLink(const std::string& handle) {
    if (communityServiceUrl().empty() || DiscordLink::statePath(handle).empty()) return;
    for (const std::string& waiting : linkAsks_) {
        if (DiscordLink::sameHandle(waiting, handle)) return;
    }
    linkAsks_.push_back(handle);
}

void Application::serviceLink() {
    if (!gui_) return;
    if (linkJob_.valid() && linkJob_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        const CrewReply reply = linkJob_.get();
        const DiscordLink::Sent sent = DiscordLink::sent(reply.status, reply.body);
        gui_->linkAnswered(sent);
        // linked: the player's link and rep as the service has them now
        if (sent.outcome == DiscordLink::Outcome::Linked) askLink(gameHandle_.handle());
    }
    if (linkAskJob_.valid() && linkAskJob_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        const CrewReply reply = linkAskJob_.get();
        const DiscordLink::State state = reply.status == 200 ? DiscordLink::state(reply.body) : DiscordLink::State{};
        const std::string handle = linkAsking_;
        linkAsking_.clear();
        gui_->linkStateAnswered(handle, state);
    }
    if (linkAskJob_.valid() || linkAsks_.empty()) return;
    const std::string handle = linkAsks_.front();
    linkAsks_.pop_front();
    const std::string base = communityServiceUrl();
    try {
        linkAskJob_ = std::async(std::launch::async,
                                 [url = base + DiscordLink::statePath(handle), headers = communityHeaders()]() {
                                     CrewReply reply;
                                     std::string why;
                                     if (httpsGet(url, headers, reply.body, why, 64 * 1024)) reply.status = 200;
                                     return reply;
                                 });
        linkAsking_ = handle;
    } catch (const std::system_error&) {
        gui_->linkStateAnswered(handle, DiscordLink::State{});   // no thread to be had: no answer
    }
}

}  // namespace SCMiner
