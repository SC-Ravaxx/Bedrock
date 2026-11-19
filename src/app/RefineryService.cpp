// The refinery: the REFINEMENT CENTER read off the screen, shared with the
// service, its orders kept and handed to UEX.
#include "AppInternal.h"

namespace SCMiner {

// The REFINEMENT CENTER, read off the screen (see Application.h). Not tied
// to live mode: the player at a refinery has put the ship away, and the
// terminal is the one thing on screen worth reading then.
void Application::lookForRefinery() {
    if (!gui_ || !textLines_.ready()) return;
    if (refineryJob_.valid()) {
        if (refineryJob_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        RefineryScreen read;
        try {
            read = refineryJob_.get();
        } catch (const std::exception& e) {
            std::cerr << "[refinery] reading failed: " << e.what() << std::endl;
        }
        takeRefineryScreen(read, refineryJobStation_, refineryJobTaken_);
    }
    // Where a terminal can be used at all: at a station the log names - or
    // on foot anywhere, since the log may name only the system (logged in at
    // Levski, it says "Nyx" and no place). In a seat no terminal is in reach,
    // and the scan has the picture to itself.
    const std::string station = refineryStationAt(gameState_.place(), gameState_.system());
    if (station.empty() && gameState_.inSeat()) return;
    const auto now = std::chrono::steady_clock::now();
    // ...and not while mining: a rock's panel on screen in the last half
    // minute says the player is at a rock, not at a terminal
    if (now - lastRockPanel_ < std::chrono::seconds(30)) return;
    // Twice a second while the terminal is up: a quote stands on it for a
    // second or two before CONFIRM takes it away
    if (now - lastRefineryLook_ < std::chrono::milliseconds(refineryUp_ ? 500 : 1000)) return;
    lastRefineryLook_ = now;
    auto viewport = ScreenCapture::gameViewport();
    if (!viewport) return;
    CaptureRegion whole;
    whole.x = viewport->x;
    whole.y = viewport->y;
    whole.width = viewport->width;
    whole.height = viewport->height;
    whole.autoDetect = false;
    const cv::Mat frame = screenCapture_.captureRegion(whole);
    if (frame.empty()) return;
    std::vector<RefineryBar> bars = findRefineryBars(frame);
    refineryUp_ = !bars.empty();
    // "WORK ORDER DELIVERED" is looked for while an order is done: over the
    // panels, or - the last one collected - over an empty list, for half a
    // minute after the last panels
    const long long taken = (long long)std::time(nullptr);
    const bool notice = refineryOrders_.anyDone(taken);
    const bool atTerminal = now - refineryLastPanels_ < std::chrono::seconds(30);
    // ...twice a second then too: over an empty list it stands two or three
    // seconds, and two looks have to see it
    if (notice && atTerminal) refineryUp_ = true;
    if (bars.empty() && !(notice && atTerminal)) {
        // away from the terminal: the next reading has nothing to agree with
        refineryOrders_.take(station, RefineryScreen(), taken);
        return;
    }
    refineryJobStation_ = station;
    refineryJobTaken_ = taken;
    try {
        refineryJob_ = std::async(std::launch::async, [this, picture = frame.clone(), bars, notice]() {
            return readRefineryScreen(picture, bars, textLines_, notice);
        });
    } catch (const std::system_error&) {
        // no thread to be had: the next look tries again
    }
}

// What two readings in a row agree on goes into the book (RefineryOrderBook::take)
void Application::takeRefineryScreen(const RefineryScreen& read, const std::string& placed, long long taken) {
    // The station the terminal names itself, else the one the log has the
    // player at; neither, and there is nowhere to put an order
    // ...and with no panel up to name it, the station of the last panels
    std::string station = refineryStationNamed(read.stationText, gameState_.system());
    if (station.empty() && !refineryLastStation_.empty() &&
        std::chrono::steady_clock::now() - refineryLastPanels_ < std::chrono::seconds(30)) {
        station = refineryLastStation_;
    }
    if (station.empty()) station = placed;
    if (!station.empty() && !read.panels.empty()) {
        refineryLastStation_ = station;
        refineryLastPanels_ = std::chrono::steady_clock::now();
    }
    if (station.empty()) {
        refineryOrders_.take("", RefineryScreen(), taken);
        return;
    }
    shareRefineryScreen(read, station, taken);
    const size_t had = refineryOrders_.orders().size();
    const bool changed = refineryOrders_.take(station, read, taken);
    keepRefineryNotes(refineryOrders_.takeNotes());
    if (!changed) return;
    refineryOrders_.save(AppPaths::file(REFINERY_ORDERS_FILE));
    if (refineryOrders_.orders().size() < had) {
        std::cout << "\n[refinery] " << station << ": " << (had - refineryOrders_.orders().size())
                  << " work order(s) collected" << std::endl;
    }
    if (refineryOrders_.orders().size() > had) {
        const RefineryOrder& added = refineryOrders_.orders().back();
        std::cout << "\n[refinery] " << station << ": work order " << added.number << ",";
        for (const RefineryOrder::Part& p : added.parts) {
            std::cout << " " << p.material << " " << p.quality << " -> " << p.yield << " cSCU";
        }
        std::cout << ", done in " << (added.due - taken) << " s" << std::endl;
    }
    pushRefineryOrders();
}

// ---- refinery workloads (RefineryShare) ---------------------------------

std::vector<std::string> Application::installHeader() const {
    if (installId_.empty()) return {};
    return {"X-Bedrock-Install: " + installId_};
}

std::string Application::refineryServiceUrl() {
    if (const char* dev = DEV_ENV("SCMINER_REFINERY_URL")) return dev;
#ifdef BEDROCK_REFINERY_URL
    return BEDROCK_REFINERY_URL;
#else
    return "";
#endif
}

void Application::setRefineryShare(bool on) {
    refineryShare_ = on;
    if (!on) shareQueue_.clear();
    saveRegionConfig();
    if (gui_) gui_->setRefineryShare(refineryShare_, !refineryServiceUrl().empty());
}

// What a reading of the terminal says of its station's workload, and of an
// order being set up: like the orders themselves, taken only where two
// readings in a row agree - one misread figure never stands - and then shown
// and, where the player shares, sent
void Application::shareRefineryScreen(const RefineryScreen& read, const std::string& station, long long taken) {
    if (read.capacity >= 0 || read.workload >= 0) {
        const WorkloadReading now{read.capacity, read.workload, taken};
        const auto last = workloadLast_.find(station);
        const bool agrees = last != workloadLast_.end() && last->second.capacity == now.capacity &&
                            last->second.workload == now.workload && taken - last->second.at <= 120;
        workloadLast_[station] = now;
        if (agrees) {
            workloadMine_[station] = now;
            pushRefineryWorkloads();
            WorkloadReading& sent = workloadSent_[station];
            if (RefineryShare::worthSending(now.capacity, now.workload, taken, sent.capacity, sent.workload, sent.at)) {
                RefineryShare::Reading r;
                r.station = station;
                r.observed = taken;
                r.capacity = now.capacity;
                r.workload = now.workload;
                if (queueRefineryShare(r)) sent = now;
            }
        }
    }
    for (const RefineryPanel& panel : read.panels) {
        if (panel.kind != RefineryBar::Band::Setup || !panel.whole()) continue;
        RefineryShare::Reading r;
        r.station = station;
        r.observed = taken;
        r.capacity = read.capacity;
        r.workload = read.workload;
        for (const RefiningMethod& m : REFINING_METHODS) {
            if (panel.method == m.name) r.method = m.key;
        }
        r.cost = panel.cost;
        r.seconds = panel.seconds;
        std::string key = station + "|" + std::to_string(panel.order) + "|" + r.method + "|" +
                          std::to_string(std::llround(panel.cost)) + "|" + std::to_string(panel.seconds);
        for (const RefineryRow& row : panel.rows) {
            if (row.inert || row.material.empty() || row.quantity <= 0 || row.yield < 0) continue;
            r.items.push_back({row.material, row.quantity, row.quality, row.yield});
            key += "|" + row.material + ":" + std::to_string(row.quantity) + ":" + std::to_string(row.yield);
        }
        if (r.method.empty() || r.items.empty()) continue;
        const bool agrees = key == quoteLast_;
        quoteLast_ = key;
        if (!agrees || quotesSent_.count(key)) continue;
        if (queueRefineryShare(r)) quotesSent_.insert(key);
    }
}

bool Application::queueRefineryShare(const RefineryShare::Reading& reading) {
    if (!refineryShare_ || refineryServiceUrl().empty()) return false;
    if (library_.channel().rfind("LIVE", 0) != 0) return false;   // the PTU's refineries are not LIVE's
    shareQueue_.push_back(RefineryShare::body(reading, BEDROCK_VERSION, library_.liveGameVersion(), "LIVE"));
    while (shareQueue_.size() > 200) shareQueue_.pop_front();
    return true;
}

// The reports, one at a time off the UI thread - again a minute later where
// the service could not be reached or was busy - and, while the Refinery
// window is open, every five minutes what the service knows of each station
void Application::serviceRefineryShare() {
    const std::string base = refineryServiceUrl();
    if (base.empty()) return;
    const auto now = std::chrono::steady_clock::now();
    if (shareJob_.valid() && shareJob_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        const int status = shareJob_.get();
        if (status == 0 || status >= 500) {
            if (refineryShare_) shareQueue_.push_front(shareSending_);
            shareRetryAt_ = now + std::chrono::minutes(1);
        } else if (status == 429) {
            // enough of this station - or from this install, or of readings
            // that did not fit - for now: a fresher reading comes along, so
            // this one goes, and the rest wait
            shareRetryAt_ = now + std::chrono::minutes(10);
        } else if (status >= 400) {
            std::cout << "\nRefinery workloads: the service turned a report down (" << status << ")" << std::endl;
        }
        shareSending_.clear();
    }
    if (!shareJob_.valid() && refineryShare_ && !shareQueue_.empty() && now >= shareRetryAt_) {
        shareSending_ = shareQueue_.front();
        shareQueue_.pop_front();
        std::vector<std::string> headers = installHeader();
        headers.push_back("Content-Type: application/json");
        shareJob_ = std::async(std::launch::async, [url = base + "/v1/refinery/observations", body = shareSending_,
                                                    headers]() {
            HttpAnswer answer;
            httpsPost(url, headers, body, answer, 64 * 1024);
            return answer.status;
        });
    }
    if (stationsJob_.valid() && stationsJob_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        auto answer = stationsJob_.get();
        if (answer.first.empty()) {
            stationsShared_ = std::move(answer.second);
            pushRefineryWorkloads();
        } else {
            std::cout << "\nRefinery workloads: " << answer.first << std::endl;
        }
    }
    const bool asked = stationsAsked_.time_since_epoch().count() != 0;
    if (!stationsJob_.valid() && gui_ && gui_->refineryShown() &&
        (!asked || now - stationsAsked_ >= std::chrono::minutes(5))) {
        stationsAsked_ = now;
        stationsJob_ = std::async(std::launch::async, [url = base + "/v1/refinery/stations", headers = installHeader()]() {
            std::string body, why;
            std::map<std::string, RefineryShare::StationState> states;
            if (httpsGet(url, headers, body, why, 1024 * 1024)) RefineryShare::readStations(body, states, why);
            return std::make_pair(why, states);
        });
    }
}

// The window's figures: each station's newest - the player's own reading or
// the service's
void Application::pushRefineryWorkloads() {
    if (!gui_) return;
    std::map<std::string, MinerGUI::RefineryWorkload> out;
    for (const auto& [name, s] : stationsShared_) {
        out[name] = {s.capacity, s.workload, s.observed, s.sources, false};
    }
    for (const auto& [name, w] : workloadMine_) {
        const auto it = out.find(name);
        if (it == out.end() || w.at >= it->second.observed) out[name] = {w.capacity, w.workload, w.at, 1, true};
    }
    gui_->setRefineryWorkloads(std::move(out));
}

// Each work order read whole - method, bill, time, what went in and what
// comes out - goes to the UEX report once; reportRefineryJob decides whether
// the player reports at all (opted in, agreed before the order was placed).
// Only once the player has left the terminal: a long list has been scrolled
// through by then, and the order has all its parts.
void Application::handRefineryOrdersToUex() {
    const auto now = std::chrono::steady_clock::now();
    if (now - refineryHandCheck_ < std::chrono::seconds(5)) return;
    refineryHandCheck_ = now;
    if (refineryUp_ || now - refineryLastPanels_ < std::chrono::seconds(10)) return;
    bool handed = false;
    for (size_t i = 0; i < refineryOrders_.orders().size(); i++) {
        const RefineryOrder& order = refineryOrders_.orders()[i];
        if (order.handed > 0 || !order.complete()) continue;
        UexRefineryJob job;
        job.station = order.station;
        job.number = order.number;
        job.method = order.method;
        job.cost = order.cost;
        job.seconds = order.seconds;
        job.placed = order.placed;
        for (const RefineryOrder::Part& p : order.parts) job.items.push_back({p.material, p.quantity, p.yield});
        reportRefineryJob(job);
        handed |= refineryOrders_.markHanded(i, (long long)std::time(nullptr));
        keepRefineryNotes({"work order " + std::to_string(order.number) + " at " + order.station + " goes to UEX" +
                           (uexReportSince_ > 0 ? "" : " - but reporting is off")});
    }
    if (handed) refineryOrders_.save(AppPaths::file(REFINERY_ORDERS_FILE));
}

void Application::keepRefineryNotes(const std::vector<std::string>& lines) {
    if (lines.empty()) return;
    std::error_code ec;
    const std::filesystem::path folder = AppPaths::data() / "debug";
    std::filesystem::create_directories(folder, ec);
    const std::filesystem::path file = folder / "refinery_jobs.txt";
    // past 256 KB, the newer half kept
    const auto size = std::filesystem::file_size(file, ec);
    if (!ec && size > 256 * 1024) {
        std::ifstream in(file, std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        in.close();
        const size_t from = text.find('\n', text.size() / 2);
        std::ofstream(file, std::ios::binary | std::ios::trunc)
            << (from == std::string::npos ? std::string() : text.substr(from + 1));
    }
    std::ofstream out(file, std::ios::app);
    const std::string when = timeStamp("%Y-%m-%d %H:%M:%S");
    for (const std::string& line : lines) out << when << "  " << line << "\n";
}

void Application::pushRefineryOrders() {
    if (gui_) gui_->setRefineryOrders(refineryOrders_.sorted());
}

}  // namespace SCMiner
