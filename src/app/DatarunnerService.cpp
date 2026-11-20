// UEX Datarunner: the screenshots folder, the commodity terminal watched, its
// pages, sending them and UEX's answers.
#include "AppInternal.h"

namespace SCMiner {

// A picture of Bedrock's own for the player to open, as UEX gets it: in the
// data folder's debug\uex_pictures, kept 30 days like the ones sent; "" where
// it could not be written
static std::filesystem::path keepPicture(const std::vector<unsigned char>& jpeg, const std::filesystem::path& folder,
                                         const std::string& stem) {
    if (jpeg.empty()) return {};
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    for (const auto& entry : std::filesystem::directory_iterator(folder, ec)) {
        if (entry.is_regular_file(ec) && secondsSinceWritten(entry.path()) > Datarunner::OLDEST_SECONDS) {
            std::filesystem::remove(entry.path(), ec);
        }
    }
    const std::filesystem::path shown = folder / (stem + "_bedrock.jpg");
    std::ofstream out(shown, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(jpeg.data()), (std::streamsize)jpeg.size());
    return out.good() ? shown : std::filesystem::path();
}

// UEX Datarunner: the game's ScreenShots folder, looked at every half second
// while it is on (watchScreenshots, from the main loop). A picture written
// since it was turned on, and since Bedrock started, is read off the UI
// thread once the game has finished writing it - its size the same for half
// a second -, and one of a commodity terminal waits for the player on the
// main window. A picture of anything else is left alone, and the foot of the
// main window says so for a minute. Where the game saves its pictures black
// (seen with HDR on), the picture Bedrock took of the game the moment the
// game's came is read instead. UEX's lists and game versions are asked for
// while it is on (serviceDatarunner), and a picture is matched to them as
// soon as they are in.
//
// The folder, from the main loop: every half second, so that Bedrock's own
// picture of the game is taken as close to the player's Print Screen as it
// can be. True where what the window shows changed.
bool Application::watchScreenshots() {
    const auto now = std::chrono::steady_clock::now();
    bool changed = false;
    // a picture read
    if (datarunnerReadJob_.valid() && datarunnerReadJob_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        std::shared_ptr<Datarunner::Shot> shot = datarunnerReadJob_.get();
        if (shot && !shot->rows.empty() && datarunnerSince_ > 0) {
            shot->id = datarunnerNextId_++;
            std::cout << "\nUEX Datarunner: " << shot->file.filename().string() << " - " << shot->rows.size()
                      << " rows read" << (shot->own ? " off Bedrock's own picture (the game's is black)" : "")
                      << std::endl;
            datarunnerShots_.push_back(std::move(shot));
            datarunnerNote_.clear();
            changed = true;
        } else if (shot && datarunnerSince_ > 0) {
            // ...and one without a terminal on it says so for a minute,
            // rather than nothing happening at all
            std::time_t taken = (std::time_t)shot->taken;
            std::tm local = {};
#ifdef _WIN32
            localtime_s(&local, &taken);
#else
            localtime_r(&taken, &local);
#endif
            char clock[8] = "";
            std::strftime(clock, sizeof clock, "%H:%M", &local);
            datarunnerNote_ = std::string("Screenshot ") + clock + "  \xC2\xB7  " +
                              (shot->black ? "The picture is black, nothing to read" : "No commodity terminal found");
            datarunnerNoteAt_ = now;
            std::cout << "\nUEX Datarunner: " << shot->file.filename().string() << " - no commodity terminal"
                      << (shot->own ? " (the game's picture is black, Bedrock's own read)"
                                    : shot->black ? " (the picture is black, and Bedrock took none of its own)" : "")
                      << std::endl;
            changed = true;
        }
    }
    if (datarunnerSince_ <= 0 || uexKey_.empty()) return changed;   // off: serviceDatarunner lets it all go
    // the folder, every half second
    if (now - datarunnerLooked_ >= std::chrono::milliseconds(500)) {
        datarunnerLooked_ = now;
        const std::filesystem::path folder = Datarunner::screenshotsBeside(library_.gameLog());
        if (folder != datarunnerFolder_) {
            datarunnerFolder_ = folder;
            datarunnerKnown_.clear();
            datarunnerGrowing_.clear();
            datarunnerToRead_.clear();
            datarunnerFrom_ = (std::max)(datarunnerSince_, (long long)std::time(nullptr));
        }
        std::error_code ec;
        if (!folder.empty() && std::filesystem::is_directory(folder, ec)) {
            for (const auto& entry : std::filesystem::directory_iterator(folder, ec)) {
                if (!entry.is_regular_file(ec)) continue;
                std::string ext = entry.path().extension().string();
                for (char& c : ext) c = (char)std::tolower((unsigned char)c);
                if (ext != ".jpg" && ext != ".jpeg" && ext != ".png") continue;
                const std::string name = entry.path().filename().string();
                if (datarunnerKnown_.count(name)) continue;
                // one from before: never read
                const auto written = entry.last_write_time(ec);
                if (ec) continue;
#ifdef _WIN32
                const auto system = std::chrono::clock_cast<std::chrono::system_clock>(written);
#else
                const auto system = std::chrono::file_clock::to_sys(written);
#endif
                const long long at =
                    (long long)std::chrono::duration_cast<std::chrono::seconds>(system.time_since_epoch()).count();
                if (at < datarunnerFrom_) {
                    datarunnerKnown_.insert(name);
                    continue;
                }
                // a new one: read once its size has stood for half a second.
                // Star Citizen can save it black (seen with HDR on), so
                // Bedrock takes its own picture of the game the moment it
                // first sees it - read instead where the game's is black
                const std::uintmax_t size = entry.file_size(ec);
                if (ec || size == 0) continue;
                auto growing = datarunnerGrowing_.find(name);
                if (growing == datarunnerGrowing_.end()) {
                    DatarunnerGrowing fresh;
                    fresh.size = size;
                    fresh.since = now;
                    // ...unless a window lay over the game: it would be in
                    // that picture (Datarunner::viewOf)
                    if (!inScan_ && ScreenCapture::gameWindow()) {
                        Datarunner::View view = Datarunner::View::Unknown;
                        cv::Mat own = grabGamePicture(&view);
                        if (view == Datarunner::View::Clear) fresh.own = own;
                    }
                    datarunnerGrowing_[name] = std::move(fresh);
                    continue;
                }
                if (growing->second.size != size) {
                    growing->second.size = size;
                    growing->second.since = now;
                    continue;
                }
                if (now - growing->second.since < std::chrono::milliseconds(500)) continue;
                cv::Mat own = std::move(growing->second.own);
                datarunnerGrowing_.erase(growing);
                datarunnerKnown_.insert(name);
                if (datarunnerWaiting() + (int)datarunnerToRead_.size() >= Datarunner::KEPT) {
                    std::cout << "\nUEX Datarunner: " << name << " not read - " << Datarunner::KEPT
                              << " pictures are waiting" << std::endl;
                    continue;
                }
                datarunnerToRead_.push_back({entry.path(), std::move(own)});
            }
        }
    }
    // the next picture, read off the UI thread with a reader of its own
    if (!datarunnerReadJob_.valid() && !datarunnerToRead_.empty()) {
        if (!datarunnerLines_) {
            datarunnerLines_ = std::make_unique<TextLineReader>();
            if (!datarunnerLines_->loadEmbedded()) std::cout << "\nUEX Datarunner: the line reader did not load" << std::endl;
        }
        const std::filesystem::path file = datarunnerToRead_.front().first;
        const cv::Mat own = datarunnerToRead_.front().second;
        datarunnerToRead_.pop_front();
        TextLineReader* reader = datarunnerLines_.get();
        // where Bedrock's own picture is the one read, it is written for the
        // player to open, as UEX would get it
        const std::filesystem::path pictures = AppPaths::data() / "debug" / "uex_pictures";
        datarunnerReadJob_ = std::async(std::launch::async, [file, own, reader, pictures]() {
            auto shot = std::make_shared<Datarunner::Shot>(Datarunner::readPicture(file, *reader, own));
            if (shot->own && !shot->rows.empty()) shot->shown = keepPicture(shot->jpeg, pictures, file.stem().string());
            return shot;
        });
    }
    return changed;
}

// The Datarunner at a commodity terminal without Print Screen. The game's
// log has a line of the terminal's whenever it is opened, its list fills or
// a trade is made (TradeBook::terminalUsedMs). From such a line on, Bedrock
// looks at the game - on foot, the game in view, not at a rock, no scan
// running - and reads each look off the UI thread with a reader of its own:
// one after the other while a terminal is in sight, every two seconds while
// none is. The rows a look shows as the one before it did, the same on the
// same list (Datarunner::steadyRowsOf), make a picture for the player to
// check - those of them no picture of that shop's list from the last half
// hour has (Datarunner::newRowsOf), and no look offered before, whether it
// was sent, closed or thrown away. Scrolling down the list with a pause
// now and then gives a picture for each part. A list the player has sent
// or put away is read no more while he stays at the terminal. Twenty
// seconds without a terminal in sight end the looking until the log has a
// terminal's line again. Nothing goes without Send, unless the player has
// switched on sending without a click (serviceDatarunner). True where what
// the window shows changed.
bool Application::watchTerminal() {
    bool changed = false;
    const auto now = std::chrono::steady_clock::now();
    const bool on = datarunnerSince_ > 0 && !uexKey_.empty();
    // a look read
    if (terminalJob_.valid() && terminalJob_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        std::shared_ptr<Datarunner::Shot> look = terminalJob_.get();
        const bool sawTerminal = look && !look->rows.empty();
        if (sawTerminal) terminalSeen_ = now;
        // A window over the game where the look is cut to the terminal would
        // be in its picture - a dialog, Bedrock's own: such a look makes no
        // page at all; one nothing lay over may go without a click
        bool covered = false;
        if (sawTerminal) {
            std::vector<cv::Rect> wholes;
            for (const Datarunner::Row& row : look->rows) wholes.push_back(row.whole);
            const cv::Rect cut = Datarunner::terminalOf(look->look.size(), wholes) + look->onScreen;
            const Datarunner::View view = Datarunner::viewOf(look->overKnown, look->over, cut);
            look->clear = view == Datarunner::View::Clear;
            covered = view == Datarunner::View::Covered;
            if (covered) std::cout << "\nUEX Datarunner: a window lay over the terminal - the look makes no page" << std::endl;
        }
        // ...while fewer pictures wait for the player than are kept: pages
        // on their way to UEX by themselves do not count, and one that is on
        // UEX has left the list
        if (on && sawTerminal && !covered && terminalLastLook_ && datarunnerWaiting() < Datarunner::KEPT &&
            !Datarunner::listDone(terminalDone_, look->shop, look->side)) {
            // UEX's commodity for each row of the look: one read another way
            // in another look is the same
            if (uexDirectory_) {
                Datarunner::Shot named = *look;
                Datarunner::match(named, *uexDirectory_,
                                  library_.trades().terminalAt(look->taken * 1000 + 999, 30ll * 60 * 1000));
                for (size_t i = 0; i < look->rows.size() && i < named.rows.size(); i++) {
                    look->rows[i].commodity = named.rows[i].commodity;
                }
            }
            // ...and those UEX has a commodity for: a name misread is none
            const Datarunner::Shot steady =
                Datarunner::steadyRowsOf(uexDirectory_ ? Datarunner::namedRowsOf(*look) : *look, *terminalLastLook_);
            if (!steady.rows.empty()) {
                const long long nowMs =
                    std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
                const long long since = look->taken - 30 * 60;
                terminalOffered_.erase(std::remove_if(terminalOffered_.begin(), terminalOffered_.end(),
                                                      [since](const std::shared_ptr<Datarunner::Shot>& offered) {
                                                          return offered->taken < since;
                                                      }),
                                       terminalOffered_.end());
                std::vector<std::shared_ptr<Datarunner::Shot>> known = datarunnerShots_;
                known.insert(known.end(), terminalOffered_.begin(), terminalOffered_.end());
                // ...those whole on the look: a card the list's edge cuts
                // goes in a page where it stands whole
                auto fresh = std::make_shared<Datarunner::Shot>(
                    Datarunner::newRowsOf(Datarunner::wholeRowsOf(steady), known, since));
                // the list's open page: a steady look that brings it nothing
                // new counts towards its 15 s (Datarunner::pageFinal)
                const std::shared_ptr<Datarunner::Shot> into = terminalPicture(look->shop, look->side, since);
                if (fresh->rows.empty() && into) into->quietMs = nowMs;
                if (!fresh->rows.empty()) {
                    // ...remembered without its pictures
                    auto offered = std::make_shared<Datarunner::Shot>();
                    offered->shop = fresh->shop;
                    offered->side = fresh->side;
                    offered->taken = fresh->taken;
                    offered->rows = fresh->rows;
                    for (Datarunner::Row& row : offered->rows) row.snippet.release();
                    terminalOffered_.push_back(std::move(offered));
                    // Pages, one look each: the list's open page turns to
                    // this look where it shows all of the page's rows whole,
                    // and the new rows join it; else they start a page and a
                    // report of their own, its picture this look
                    const size_t more = fresh->rows.size();
                    if (Datarunner::takeLook(into.get(), *fresh, *look)) {
                        into->grewMs = into->quietMs = nowMs;
                        if (!into->shown.empty()) {
                            std::ofstream out(into->shown, std::ios::binary | std::ios::trunc);
                            out.write(reinterpret_cast<const char*>(into->jpeg.data()), (std::streamsize)into->jpeg.size());
                        }
                        std::cout << "\nUEX Datarunner: the terminal at " << (into->shop.empty() ? "?" : into->shop)
                                  << " - " << more << " rows more, " << into->rows.size() << " in all" << std::endl;
                    } else {
                        fresh->grewMs = fresh->quietMs = nowMs;
                        fresh->shown = keepPicture(fresh->jpeg, AppPaths::data() / "debug" / "uex_pictures",
                                                   "terminal_" + timeStamp("%Y%m%d_%H%M%S"));
                        fresh->id = datarunnerNextId_++;
                        std::cout << "\nUEX Datarunner: the terminal at " << (fresh->shop.empty() ? "?" : fresh->shop)
                                  << " - " << fresh->rows.size() << " new rows"
                                  << (into ? ", a page of their own: the look no longer shows all of the last one" : "")
                                  << std::endl;
                        datarunnerShots_.push_back(std::move(fresh));
                    }
                    datarunnerNote_.clear();
                    changed = true;
                }
            }
        }
        if (sawTerminal) {
            look->look.release();   // kept to compare with, not to send
            terminalLastLook_ = look;
            terminalSeenLook_ = look;
        } else {
            terminalLastLook_.reset();
        }
    }
    // what the foot says of the reading, pushed where it changed - by the
    // clock too: a look that missed the terminal ends it only later
    auto reading = [&]() {
        if (terminalReadingShot() != terminalReadingPushed_) changed = true;
        return changed;
    };
    if (!on) {
        terminalLooking_ = false;
        terminalLastLook_.reset();
        terminalSeenLook_.reset();
        terminalDone_.clear();
        return reading();
    }
    // a terminal's line in the log since the looking began last, and lately
    const long long used = library_.trades().terminalUsedMs();
    const long long nowMs = (long long)std::time(nullptr) * 1000;
    if (used > terminalStartedFor_ && nowMs - used < 2 * 60 * 1000) {
        terminalStartedFor_ = used;
        if (!terminalLooking_) {
            terminalLooking_ = true;
            terminalSeen_ = now;
            terminalLastLook_.reset();
            terminalSeenLook_.reset();
            terminalDone_.clear();
            datarunnerAuto_.newVisit();
        }
    }
    if (!terminalLooking_) return reading();
    // ...until no terminal has been in sight for twenty seconds
    if (now - terminalSeen_ > std::chrono::seconds(20)) {
        terminalLooking_ = false;
        terminalLastLook_.reset();
        terminalSeenLook_.reset();
        terminalDone_.clear();
        return reading();
    }
    // one look after the other while a terminal is in sight
    const auto gap = terminalLastLook_ ? std::chrono::milliseconds(300) : std::chrono::milliseconds(2000);
    if (terminalJob_.valid() || now - terminalLooked_ < gap) return reading();
    // on foot, the game in view, not at a rock, no scan running
    const HWND game = ScreenCapture::gameWindow();
    if (!game || gameCovered(game) || gameState_.inSeat() || inScan_ ||
        now - lastRockPanel_ < std::chrono::seconds(30)) {
        return reading();
    }
    const auto viewport = ScreenCapture::gameViewport();
    if (!viewport) return reading();
    CaptureRegion whole;
    whole.x = viewport->x;
    whole.y = viewport->y;
    whole.width = viewport->width;
    whole.height = viewport->height;
    whole.autoDetect = false;
    // what lies over the game the moment the look is taken (the picture is
    // the screen as shown): judged against the look's cut once it is read
    std::vector<Datarunner::OverWindow> over;
    const bool overKnown = Datarunner::windowsOver(game, over);
    const cv::Point onScreen(viewport->x, viewport->y);
    const cv::Mat frame = screenCapture_.captureRegion(whole);
    terminalLooked_ = now;
    if (frame.empty()) return reading();
    if (!terminalLines_) {
        terminalLines_ = std::make_unique<TextLineReader>();
        if (!terminalLines_->loadEmbedded()) std::cout << "\nUEX Datarunner: the line reader did not load" << std::endl;
    }
    TextLineReader* reader = terminalLines_.get();
    const long long taken = (long long)std::time(nullptr);
    const std::string channel = Datarunner::channelOf(Datarunner::screenshotsBeside(library_.gameLog()));
    const std::string shop = library_.trades().terminalUsedShop();
    terminalJob_ = std::async(std::launch::async, [frame, reader, taken, channel, shop, over, overKnown, onScreen]() {
        auto look = std::make_shared<Datarunner::Shot>(Datarunner::readPicture(frame, *reader));
        look->automatic = true;
        look->overKnown = overKnown;
        look->over = over;
        look->onScreen = onScreen;
        look->look = frame;      // the look itself, for the list's picture
        look->jpeg.clear();      // ...which is made of it where rows are new
        look->taken = taken;
        look->channel = channel;
        look->shop = shop;
        return look;
    });
    return reading();
}

// A terminal in use being read: one in sight within the last six seconds,
// its list not done with. A look that misses the terminal while the list
// moves puts the next one two seconds off: six seconds carry the reading
// over two such looks in a row (each read in up to 1.6 s), so the foot
// stays put while the player scrolls.
bool Application::terminalReading() const {
    return terminalLooking_ && terminalSeenLook_ &&
           std::chrono::steady_clock::now() - terminalSeen_ < std::chrono::seconds(6) &&
           !Datarunner::listDone(terminalDone_, terminalSeenLook_->shop, terminalSeenLook_->side);
}

int Application::terminalReadingShot() const {
    if (!terminalReading()) return -1;
    const auto picture =
        terminalPicture(terminalSeenLook_->shop, terminalSeenLook_->side, (long long)std::time(nullptr) - 30 * 60);
    return picture ? picture->id : 0;
}

std::shared_ptr<Datarunner::Shot> Application::terminalPicture(const std::string& shop, int side, long long since) const {
    std::shared_ptr<Datarunner::Shot> into;
    for (const auto& shot : datarunnerShots_) {
        if (shot->automatic && shot->shop == shop && shot->side == side &&
            shot->state == Datarunner::Shot::State::Check && shot->taken >= since && !shot->jpeg.empty()) {
            into = shot;
        }
    }
    return into;
}

void Application::serviceDatarunner() {
    const auto now = std::chrono::steady_clock::now();
    bool changed = false;
    // (the game's screenshots and the reading of them: watchScreenshots)
    if (!datarunnerNote_.empty() && now - datarunnerNoteAt_ > std::chrono::seconds(60)) {
        datarunnerNote_.clear();
        changed = true;
    }
    // UEX's game versions: which a picture is of
    if (uexVersionsJob_.valid() && uexVersionsJob_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        const auto versions = uexVersionsJob_.get();
        if (!versions.first.empty()) uexVersions_[0] = versions.first;
        if (!versions.second.empty()) uexVersions_[1] = versions.second;
        changed = true;
    }
    const bool on = datarunnerSince_ > 0 && !uexKey_.empty();
    if (!on) {
        datarunnerToRead_.clear();
        datarunnerGrowing_.clear();
        datarunnerGone_.clear();
        if (!datarunnerShots_.empty()) {
            // turned off: nothing more goes, the pictures waiting with it
            datarunnerShots_.clear();
            changed = true;
        }
        if (changed) pushDatarunner();
        return;
    }
    if (!uexVersionsJob_.valid() &&
        (!uexVersionsEver_ || now - uexVersionsAsked_ > std::chrono::hours(uexVersions_[0].empty() ? 0 : 6) +
                                                            std::chrono::minutes(UEX_RETRY_MINUTES))) {
        uexVersionsEver_ = true;
        uexVersionsAsked_ = now;
        const std::filesystem::path folder = AppPaths::data() / "uex";
        uexVersionsJob_ = std::async(std::launch::async, [folder]() {
            std::error_code ec;
            std::filesystem::create_directories(folder, ec);
            std::string why;
            const std::string body = uexListCached(folder / "game_versions.json", "game_versions", 6 * 3600, why);
            JsonValue answer;
            std::pair<std::string, std::string> versions;
            if (!body.empty() && parseJson(body, answer, why)) {
                if (const JsonValue* data = answer.find("data")) {
                    versions.first = data->textOr("live");
                    versions.second = data->textOr("ptu");
                }
            }
            return versions;
        });
    }
    // UEX's lists, and every picture matched to them and to the game's log
    askUexDirectory();
    if (uexDirectory_) {
        readUexReported();
        for (const auto& shot : datarunnerShots_) {
            if (shot->matched) continue;
            // the terminal the log saw fill last before the picture, within
            // half an hour; else where the player is
            const TradeBook::TerminalFill* fill =
                library_.trades().terminalAt(shot->taken * 1000 + 999, 30ll * 60 * 1000);
            TradeBook::TerminalFill here;
            if (!fill) {
                here.place = TradeBook::placeOf(gameState_);
                here.station = gameState_.station();
                if (!here.place.empty()) fill = &here;
            }
            Datarunner::match(*shot, *uexDirectory_, fill);
            shot->matched = true;
            changed = true;
        }
    }
    // Bedrock's own pages, final and sure, go without a click - the Send
    // click's own way - where the player has switched that on; the rest, and
    // every page while it is off, wait for him (Datarunner::sendFinalPages)
    if (uexDirectory_ && !datarunnerShots_.empty()) {
        const int gone = Datarunner::sendFinalPages(
            datarunnerShots_, datarunnerAuto_, datarunnerSent_, (long long)std::time(nullptr), !terminalLooking_,
            uexVersions_[0], uexVersions_[1], uexAccountFine(),
            [this](Datarunner::Shot& page) {
                sendDatarunner(page, true);
                return page.state == Datarunner::Shot::State::Sending;
            },
            datarunnerGone_);
        if (gone > 0) changed = true;
    }
    // what stands in the way of Send changes with the clock: five minutes
    // run out, a picture grows older than UEX takes
    if (!datarunnerShots_.empty() && now - datarunnerPushed_ > std::chrono::seconds(10)) changed = true;
    if (changed) pushDatarunner();
}

void Application::pushDatarunner() {
    datarunnerPushed_ = std::chrono::steady_clock::now();
    const int reading = terminalReadingShot();
    terminalReadingPushed_ = reading;
    if (!gui_) return;
    const long long now = (long long)std::time(nullptr);
    MinerGUI::DatarunnerState state;
    for (const auto& shot : datarunnerShots_) {
        state.shots.push_back(shot);
        std::string blocked;
        if (!shot->matched) blocked = "Waiting for UEX's lists - The picture is checked once they are in";
        else blocked = Datarunner::whyNotSend(*shot, datarunnerSent_, now);
        const std::string& version = shot->channel == "PTU" ? uexVersions_[1] : uexVersions_[0];
        if (blocked.empty() && version.empty()) blocked = "Game version not known yet - Waiting for UEX";
        state.blocked.push_back(blocked);
        std::vector<int> holds;
        for (const Datarunner::Row& row : shot->rows) holds.push_back((int)Datarunner::holdOf(*shot, row, datarunnerSent_, now));
        state.holds.push_back(holds);
        state.versions.push_back(version);
        state.lengths.push_back(
            Datarunner::listLength(*shot, library_.trades().terminalAt(shot->taken * 1000 + 999, 30ll * 60 * 1000)));
    }
    if (uexDirectory_) {
        state.commodities = std::make_shared<const std::vector<std::pair<std::string, int>>>(uexDirectory_->commodityNames());
        state.terminals = std::make_shared<const std::vector<std::pair<int, std::string>>>(uexDirectory_->commodityTerminals());
    }
    state.signUp = uexAccountTrouble_ == "datarunner";
    state.note = datarunnerNote_;
    state.reading = reading >= 0;
    state.readingShot = (std::max)(reading, 0);
    // ...and the rows of that list so far, in all its pages: a long list
    // fills more than one, and a page on UEX has left the list
    if (reading > 0 && terminalSeenLook_) {
        std::vector<std::shared_ptr<Datarunner::Shot>> pages = datarunnerShots_;
        pages.insert(pages.end(), datarunnerGone_.begin(), datarunnerGone_.end());
        state.readingRows = Datarunner::listRows(pages, terminalSeenLook_->shop, terminalSeenLook_->side, now - 30 * 60);
    }
    // ...none of it read while as many pictures wait for the player as are kept
    state.full = state.reading && datarunnerWaiting() >= Datarunner::KEPT;
    gui_->setDatarunner(state);
}

int Application::datarunnerWaiting() const {
    return Datarunner::waitingForPlayer(datarunnerShots_, datarunnerAuto_, datarunnerSent_, (long long)std::time(nullptr),
                                        !terminalLooking_, uexVersions_[0], uexVersions_[1], uexAccountFine(),
                                        datarunnerGone_);
}

// Send: one report, the rows as checked and the picture they were read off -
// by the player's click, or for a page of Bedrock's own that is final and
// sure without one (Datarunner::sendFinalPages): the same report, picture,
// answer and record either way
void Application::sendDatarunner(Datarunner::Shot& shot, bool automatic) {
    const bool open = shot.state != Datarunner::Shot::State::Sending && shot.state != Datarunner::Shot::State::Sent;
    const long long now = (long long)std::time(nullptr);
    readUexReported();
    const std::string& version = shot.channel == "PTU" ? uexVersions_[1] : uexVersions_[0];
    if (!open || !shot.matched || version.empty() || !Datarunner::whyNotSend(shot, datarunnerSent_, now).empty()) return;
    const bool production = DEV_ENV("SCMINER_UEX_DRYRUN") == nullptr;
    UexPending item;
    item.shot = shot.id;
    item.automatic = automatic;
    item.body = Datarunner::reportBody(shot, datarunnerSent_, now, version, production);
    for (const Datarunner::Row* sending : Datarunner::rowsToSend(shot, datarunnerSent_, now)) {
        Datarunner::Sent went;
        went.terminal = shot.terminal;
        went.side = shot.side;
        went.commodity = sending->commodity;
        went.taken = shot.taken;
        item.rows.push_back(went);
    }
    shot.state = Datarunner::Shot::State::Sending;
    shot.note.clear();
    shot.autoLast = automatic;
    // a list Bedrock read by itself, sent by a click: done with while the
    // player is at the terminal - unless a later page of it is still open.
    // A page that went by itself leaves the reading going.
    if (shot.automatic && !automatic && !Datarunner::laterPictureOpen(datarunnerShots_, shot)) {
        terminalDone_.push_back({shot.shop, shot.side});
    }
    std::cout << "\nUEX Datarunner: " << shot.file.filename().string() << " - sending " << item.rows.size()
              << " rows to UEX" << (automatic ? " without a click" : "") << (production ? "" : " (test report)")
              << std::endl;
    uexQueue_.push_back(std::move(item));
}

// What the player did on the Datarunner card (MinerGUI::DatarunnerCallback)
void Application::datarunnerAction(int action, int shotId, int rowIndex, int value) {
    auto it = std::find_if(datarunnerShots_.begin(), datarunnerShots_.end(),
                           [&](const std::shared_ptr<Datarunner::Shot>& s) { return s->id == shotId; });
    if (it == datarunnerShots_.end()) return;
    Datarunner::Shot& shot = **it;
    Datarunner::Row* row = rowIndex >= 0 && rowIndex < (int)shot.rows.size() ? &shot.rows[rowIndex] : nullptr;
    auto isOpen = [](const Datarunner::Shot& s) {
        return s.state != Datarunner::Shot::State::Sending && s.state != Datarunner::Shot::State::Sent;
    };
    const bool open = isOpen(shot);
    auto laterOpen = [&](const Datarunner::Shot& s) { return Datarunner::laterPictureOpen(datarunnerShots_, s); };
    // The card shows a visit to a terminal, its pictures as one report: Send,
    // Discard and the terminal are the visit's, the list its pictures' on
    // that list (Datarunner::visitOf)
    std::vector<std::shared_ptr<Datarunner::Shot>> visit;
    for (size_t i : Datarunner::visitOf(Datarunner::shotsOf(datarunnerShots_), (size_t)(it - datarunnerShots_.begin()))) {
        visit.push_back(datarunnerShots_[i]);
    }
    // a picture put away: done with its list while the player is at the
    // terminal, unless a later page of it is still open
    auto discard = [&](int id) {
        auto at = std::find_if(datarunnerShots_.begin(), datarunnerShots_.end(),
                               [&](const std::shared_ptr<Datarunner::Shot>& s) { return s->id == id; });
        if (at == datarunnerShots_.end() || (*at)->state == Datarunner::Shot::State::Sending) return;
        if ((*at)->automatic && !laterOpen(**at)) terminalDone_.push_back({(*at)->shop, (*at)->side});
        datarunnerShots_.erase(at);
    };
    switch (action) {
        case 1: {   // Send: every picture of the visit, each its own report;
                    // those with nothing left to send go with it
                    // (Datarunner::visitToSend)
            readUexReported();
            const std::vector<std::shared_ptr<Datarunner::Shot>> shots = datarunnerShots_;
            const Datarunner::VisitSend go = Datarunner::visitToSend(
                shots, shot.id, datarunnerSent_, (long long)std::time(nullptr), uexVersions_[0], uexVersions_[1]);
            for (int id : go.send) {
                for (const auto& one : shots) {
                    if (one->id == id) sendDatarunner(*one, false);
                }
            }
            for (int id : go.drop) discard(id);
            break;
        }
        case 2:     // Discard, or Close once sent: the visit, oldest first
            if (std::any_of(visit.begin(), visit.end(), [](const std::shared_ptr<Datarunner::Shot>& s) {
                    return s->state == Datarunner::Shot::State::Sending;
                })) {
                break;
            }
            for (const auto& one : visit) discard(one->id);
            break;
        case 3:     // a row taken out, or put back
            if (row && open) row->removed = !row->removed;
            break;
        case 4:     // a row's values to check, checked against the picture
            if (row && open) {
                for (Certainty* sure : {&row->nameSure, &row->levelSure, &row->stockSure, &row->priceSure}) {
                    if (*sure == Certainty::Check) *sure = Certainty::Sure;
                }
            }
            break;
        case 5:     // the level, picked from the game's words
            if (row && open && value >= 1 && value <= 7) {
                row->level = value;
                row->levelSure = Certainty::Sure;
            }
            break;
        case 6:     // the stock, typed
            if (row && open && value >= 0) {
                row->stock = value;
                row->stockSure = Certainty::Sure;
            }
            break;
        case 7:     // the price, typed - a SCU's: a cargo box's stays out
            if (row && open && value >= 0 && !row->perUnit) {
                row->price = value;
                row->priceSure = Certainty::Sure;
            }
            break;
        case 8:     // the commodity, picked from UEX's
            if (row && open && uexDirectory_) {
                for (const auto& [name, id] : uexDirectory_->commodityNames()) {
                    if (id != value) continue;
                    row->commodity = id;
                    row->name = name;
                    row->nameSure = Certainty::Sure;
                }
            }
            break;
        case 9:     // the terminal, picked: the visit's
            if (uexDirectory_ && !uexDirectory_->terminalName(value).empty()) {
                for (const auto& one : visit) {
                    if (isOpen(*one)) one->terminal = value;
                }
            }
            break;
        case 10:    // the list, BUY or SELL: the visit's pictures of this one's
            if (value == 1 || value == 2) {
                const int was = shot.side;
                for (const auto& one : visit) {
                    if (!isOpen(*one) || one->side != was) continue;
                    one->side = value;
                    one->sideSure = true;
                }
            }
            break;
        default:
            break;
    }
    pushDatarunner();
}

// What came of a picture's report: on UEX, all of it or the rows before a
// duplicate, or not at all - in UEX's words
void Application::datarunnerAnswered(const UexSent& sent) {
    const long long now = (long long)std::time(nullptr);
    auto it = std::find_if(datarunnerShots_.begin(), datarunnerShots_.end(),
                           [&](const std::shared_ptr<Datarunner::Shot>& s) { return s->id == sent.shot; });
    Datarunner::Shot* shot = it == datarunnerShots_.end() ? nullptr : it->get();
    // the rows UEX stored: all of them, or - turned down as a duplicate -
    // the ones before the entry it names. That entry is on UEX too, from
    // this player's report of the last five minutes, so it is held like a
    // row that went: a second Send carries only the rows after it, which
    // UEX did not get.
    std::vector<Datarunner::Sent> stored, onUex;
    if (sent.answered && sent.said.empty()) {
        stored = sent.rows;
    } else if (sent.answered && !sent.duplicate.empty()) {
        for (const Datarunner::Sent& row : sent.rows) {
            std::string name;
            if (uexDirectory_) {
                for (const auto& [written, id] : uexDirectory_->commodityNames()) {
                    if (id == row.commodity) name = written;
                }
            }
            if (sent.duplicate == std::to_string(row.commodity) || sent.duplicate == name) {
                onUex.push_back(row);
                break;
            }
            stored.push_back(row);
        }
    }
    onUex.insert(onUex.begin(), stored.begin(), stored.end());
    for (Datarunner::Sent row : onUex) {
        row.sent = now;
        datarunnerSent_.push_back(row);
        rememberUexReported(Datarunner::sentKey(row));
    }
    std::string line;
    if (sent.answered && sent.said.empty()) {
        line = "On UEX - " + std::to_string(stored.size()) + (stored.size() == 1 ? " row" : " rows");
    } else {
        line = sent.note.empty() ? std::string("Not sent") : sent.note;
        if (!stored.empty()) line += " - " + std::to_string(stored.size()) + " rows before it are on UEX";
    }
    std::cout << "\nUEX Datarunner: " << (shot ? shot->file.filename().string() : std::string("a picture")) << " - "
              << line << std::endl;
    // ...and the pages that go without a click: a page UEX said something of
    // waits for the player, one without an answer goes once more later,
    // PTU closed holds the PTU pages an hour (Datarunner::AutoSend)
    const Datarunner::Answer answer =
        Datarunner::answerOf(sent.answered, sent.httpStatus, sent.status, sent.said, sent.keyTrouble, sent.accountTrouble);
    if (shot) {
        datarunnerAuto_.answered(*shot, answer, now);
        if (answer == Datarunner::Answer::Taken) {
            // ...at the foot, by a click or without one: the rows of the
            // pictures that went together, added up while the line stands
            const bool adding = datarunnerNote_.rfind("Sent to UEX", 0) == 0;
            datarunnerNoteRows_ = (adding ? datarunnerNoteRows_ : 0) + (int)stored.size();
            datarunnerNote_ = "Sent to UEX  \xC2\xB7  " + std::to_string(datarunnerNoteRows_) +
                              (datarunnerNoteRows_ == 1 ? " row" : " rows");
            datarunnerNoteAt_ = std::chrono::steady_clock::now();
        }
    } else if (answer == Datarunner::Answer::PtuClosed) {
        Datarunner::Shot none;
        datarunnerAuto_.answered(none, answer, now);
    }
    if (shot) {
        // the ids of every report the picture went in: after a duplicate,
        // the rest goes in a second one
        shot->ids.insert(shot->ids.end(), sent.ids.begin(), sent.ids.end());
        shot->note = sent.answered && sent.said.empty() ? std::string() : (sent.note.empty() ? "Not sent" : sent.note);
        shot->state = sent.answered && sent.said.empty() ? Datarunner::Shot::State::Sent
                      : !stored.empty()                  ? Datarunner::Shot::State::Partly
                      : sent.answered                    ? Datarunner::Shot::State::Refused
                                                         : Datarunner::Shot::State::Failed;
        if (!stored.empty()) {
            // ...and beside it what went, with UEX's ids for the report: to
            // find it on UEX again
            const std::filesystem::path kept = keepSentPicture(*shot);
            if (!kept.empty() && !sent.ids.empty()) {
                const std::string& version = shot->channel == "PTU" ? uexVersions_[1] : uexVersions_[0];
                const std::string terminal = uexDirectory_ ? uexDirectory_->terminalName(shot->terminal) : std::string();
                std::ofstream note(std::filesystem::path(kept).replace_extension(".txt"), std::ios::binary);
                note << Datarunner::sentNote(*shot, stored, sent.ids, terminal, version, now, shot->autoLast);
            }
        }
        // A page that went by itself and is on UEX leaves the list at once -
        // its copy and note above stay -, so that pages done with never fill
        // it (`shot` goes with it: nothing below uses it)
        if (Datarunner::leaveIfOnUex(datarunnerShots_, datarunnerGone_, sent.shot, answer, datarunnerSent_, now)) {
            std::cout << "\nUEX Datarunner: the page is on UEX - off the list" << std::endl;
        }
    }
    pushDatarunner();
}

// The pictures that went to UEX, as they went, in the data folder's debug\uex_sent
// - for the player to look back at what was sent - for 30 days
std::filesystem::path Application::keepSentPicture(const Datarunner::Shot& shot) {
    if (shot.jpeg.empty()) return {};
    std::error_code ec;
    const std::filesystem::path folder = AppPaths::data() / "debug" / "uex_sent";
    std::filesystem::create_directories(folder, ec);
    const long long now = (long long)std::time(nullptr);
    for (const auto& entry : std::filesystem::directory_iterator(folder, ec)) {
        if (entry.is_regular_file(ec) && secondsSinceWritten(entry.path()) > Datarunner::OLDEST_SECONDS) {
            std::filesystem::remove(entry.path(), ec);
        }
    }
    const std::string name = std::to_string(now) + "_" + std::to_string(shot.terminal) + "_" + shot.file.stem().string() + ".jpg";
    std::ofstream out(folder / name, std::ios::binary);
    out.write((const char*)shot.jpeg.data(), (std::streamsize)shot.jpeg.size());
    return out ? folder / name : std::filesystem::path();
}

}  // namespace SCMiner
