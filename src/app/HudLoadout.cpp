// The loadout off the HUD: the one-seat ship's fitted heads and modules, the
// turret's laser, and what the rock view takes of them.
#include "AppInternal.h"

namespace SCMiner {

// The loadout a one-seat ship's mining HUD shows: the laser at the bottom
// left, the modules over it (LoadoutReader). The log names the very hull
// only when a target is picked in it or its seat is left - a quantum jump
// too short to be logged names none, so two Prospectors may be told apart
// only a jump later - while the HUD says it as soon as the mining mode is
// on. The MOLE's pilot never sees its heads, so its fit stays the log's
// and the player's.
void Application::readLoadoutOnHud(const cv::Mat& frame, const ScanPanel& panel) {
    if (!gui_ || !textLines_.ready()) return;
    // Whose HUD: the Prospector's or the Golem's, by the scan panel's label
    // column - and with no panel up, by the ship the log has the player
    // sitting in (hudShipOf); a 5.0 panel, the same for every ship, counts
    // as none. The HUD lists the loadout in mining mode with
    // no rock on it at all; read only beside a panel, the switch would come a
    // rock or two late, as a reading starts on one look, is taken on a later
    // one, and the switch wants two.
    // The label column of a panel read for sure; one only tried, only where
    // the log has no seat to say it - a tried one takes a Golem's sand for a
    // Prospector's L now and then, the seat's key flips between the two, and
    // every flip throws the readings so far away.
    const char glyph = panel.labels.x >= 0 ? panel.labelGlyph : seated() ? 0 : panel.tryGlyph;
    const char* kindId = hudShipOf(glyph, seatShip(), seated());
    const MiningShip* kind = nullptr;
    for (int i = 0; i < MINING_SHIP_COUNT && kindId; i++) {
        if (std::strcmp(MINING_SHIPS[i].id, kindId) == 0) kind = &MINING_SHIPS[i];
    }
    // another seat, another hull named: read afresh
    if (kind) {
        const std::string seat = g_ship + "|" + gameState_.hull() + "|" + (seated() ? "in" : "out") + "|" +
                                 std::to_string(gameState_.boardings()) + "|" + kindId;
        if (seat != loadoutSeat_) {
            loadoutSeat_ = seat;
            loadoutSeen_.clear();
            loadoutSaid_.clear();
            loadoutAgreeing_ = 0;
            loadoutUnsure_ = 0;
            loadoutDisagreeing_ = 0;
            loadoutNoHud_ = false;
            loadoutSettled_ = false;
            lastLoadoutRead_ = {};
        }
    }
    // A reading is a line of the second reader for the laser, one for each
    // line of the module list and one for each figure of the table's Head
    // column - some fifteen of them at 50 ms each, 750 to 900 ms in all. The
    // window would stand still for that, so it is read off the window's
    // thread, on a copy of the picture, and taken here once it is in - for
    // the seat it was read in only, and whatever this look found, so a panel
    // gone in the meantime does not hold it back until the next rock.
    if (loadoutJob_.valid()) {
        if (loadoutJob_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        // an exception in the job comes out here, and with nothing to catch
        // it the app would end: a reading lost is all it is
        SeenLoadout seen;
        try {
            seen = loadoutJob_.get();
        } catch (const std::exception& e) {
            std::cerr << "[loadout] reading failed: " << e.what() << std::endl;
        }
        if (loadoutJobSeat_ == loadoutSeat_ && loadoutJobKind_) takeSeenLoadout(seen, *loadoutJobKind_);
    }
    if (!kind) {
        readTurretOnHud(frame);
        return;
    }
    // Every four seconds until the readings agree - the next one on this very
    // look, as soon as one has come in whole - then every three minutes,
    // which a reading that was wrong those times running gets put right by:
    // a ship's modules do not change while it is flown, and to change them
    // the player gets up, which the log says (loadoutLookAgain) - mostly:
    // so a new rock has it read again as well (loadoutCheckForRock). Six
    // unsure ones in a row - a HUD over ground too busy to read it against,
    // or one this does not know - and it is every fifteen seconds: a reading
    // keeps several of the computer's cores busy. So it is after four whole
    // readings running that each said something else than the one before -
    // otherwise a HUD read two ways turn about has the next reading start on
    // the very next look, for good.
    // No HUD in the picture at all - the mining mode off - is looked for
    // again every two seconds: the table is not there, and finding that out
    // is a matter of some 80 ms, both tables' shapes looked for (40 with the
    // old one alone; on 22 snapshots of 4.10.3, 37-47 against 71-101 ms).
    const auto now = std::chrono::steady_clock::now();
    // The reading a new rock asked for (loadoutCheckForRock) comes once the
    // rock's list is on view, or six seconds on where none comes in. Both go
    // through the one second reader, one line at a time, and started side by
    // side at the same rock the list - which is what the player is looking
    // at - comes the better part of a second later.
    if (loadoutRockCheck_ && (contentsFor_ > 0 || contentsTries_ >= 8 ||
                              now - loadoutRockCheckSince_ >= std::chrono::seconds(6))) {
        loadoutRockCheck_ = false;
        lastLoadoutRead_ = {};
    }
    const int every = loadoutSettled_ ? 180
                      : loadoutNoHud_ ? 2
                      : loadoutUnsure_ >= 6 || loadoutDisagreeing_ >= 4 ? 15
                                                                       : 4;
    if (now - lastLoadoutRead_ < std::chrono::seconds(every)) return;
    // (a turret's reading still under way reads the same lines)
    if (turretJob_.valid() && turretJob_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    lastLoadoutRead_ = now;
    loadoutJobSeat_ = loadoutSeat_;
    loadoutJobKind_ = kind;
    try {
        // (the game's generation as this thread knows it: the job runs on
        // another)
        loadoutJob_ = std::async(std::launch::async,
                                 [this, picture = frame.clone(), generation = panelGeneration()]() {
                                     SeenLoadout seen;
                                     readSeenLoadout(picture, textLines_, seen, generation);
                                     return seen;
                                 });
    } catch (const std::system_error&) {
        // no thread to be had: the reading waits for the next look
    }
}

void Application::loadoutLookAgain() {
    loadoutRockCheck_ = false;
    loadoutSettled_ = false;
    loadoutDisagreeing_ = 0;
    lastLoadoutRead_ = {};
}

void Application::readTurretOnHud(const cv::Mat& frame) {
    if (turretJob_.valid()) {
        if (turretJob_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        const MiningLaser* laser = nullptr;
        try {
            laser = turretJob_.get();
        } catch (const std::exception& e) {
            std::cerr << "[turret] reading failed: " << e.what() << std::endl;
        }
        takeTurretLaser(laser);
    }
    // Only a fit with more than one head has turrets to tell apart, and in
    // the pilot's seat the player flies none of them
    if (gui_->headCount() < 2 || seated()) {
        if (!turretSaid_.empty()) {
            gui_->setTurretLaser(nullptr);
            std::cout << "\n[turret] out of the turret" << std::endl;
        }
        turretSaid_.clear();
        turretSeen_.clear();
        turretAgreeing_ = 0;
        turretMissing_ = 0;
        return;
    }
    // (a one-seat ship's reading still under way reads the same lines)
    if (loadoutJob_.valid()) return;
    const auto now = std::chrono::steady_clock::now();
    const int every = turretSaid_.empty() && turretMissing_ < 3 ? 4 : 10;
    if (now - lastTurretRead_ < std::chrono::seconds(every)) return;
    lastTurretRead_ = now;
    try {
        // (the game's generation as this thread knows it: the job runs on
        // another)
        turretJob_ = std::async(std::launch::async,
                                [this, picture = frame.clone(), generation = panelGeneration()]() {
                                    return readTurretLaser(picture, textLines_, nullptr, generation);
                                });
    } catch (const std::system_error&) {
        // no thread to be had: the reading waits for the next look
    }
}

void Application::takeTurretLaser(const MiningLaser* laser) {
    if (!laser) {
        if (++turretMissing_ >= TURRET_GONE_READINGS && !turretSaid_.empty()) {
            gui_->setTurretLaser(nullptr);
            turretSaid_.clear();
            turretSeen_.clear();
            turretAgreeing_ = 0;
            std::cout << "\n[turret] no turret's HUD in view for a minute" << std::endl;
        }
        return;
    }
    turretMissing_ = 0;
    const std::string id = laser->id;
    turretAgreeing_ = id == turretSeen_ ? turretAgreeing_ + 1 : 1;
    turretSeen_ = id;
    if (turretAgreeing_ < 2) {
        lastTurretRead_ = {};   // the next reading at once
        return;
    }
    if (id == turretSaid_) return;
    turretSaid_ = id;
    const int head = gui_->setTurretLaser(laser);
    // (with the seat known, the head is the seat's; the HUD's line checks it)
    std::cout << "\n[turret] the HUD shows " << laser->name
              << (gui_->turretSeat() >= 0
                      ? " - the seat says head " + std::to_string(gui_->turretSeat() + 1) +
                            (gui_->headCarries(gui_->turretSeat(), laser) ? "" : ", whose laser in the fit is another")
                      : head >= 0 ? " - head " + std::to_string(head + 1) : std::string(" - no head of the fit has it"))
              << std::endl;
}

// A new rock on view. A settled loadout is read again only every three
// minutes, and a change of ship the log does not report (two Prospectors,
// one boarded after the other) would leave the overlay judging the rock for
// the wrong lasers that long. So the first look at each new rock reads the
// loadout again when the last reading is half a minute old - one reading a
// rock at the most.
void Application::loadoutCheckForRock(float mass) {
    const bool newRock = shownMass_ <= 0 || std::fabs(mass - shownMass_) > shownMass_ * 0.25f;
    if (!newRock || !loadoutSettled_) return;
    const auto now = std::chrono::steady_clock::now();
    if (now - lastLoadoutRead_ >= std::chrono::seconds(LOADOUT_ROCK_CHECK_S)) {
        // ...but after the rock's list: see readLoadoutOnHud
        loadoutRockCheck_ = true;
        loadoutRockCheckSince_ = now;
    }
}

void Application::takeSeenLoadout(const SeenLoadout& seen, const MiningShip& kind) {
    if (!seen.complete()) {
        // No table in the picture: no mining HUD up, which is no HUD too
        // busy to read, and does not slow the readings down
        loadoutNoHud_ = !seen.tableFound;
        if (seen.tableFound) loadoutUnsure_++;
        return;
    }
    loadoutNoHud_ = false;
    loadoutUnsure_ = 0;
    std::vector<std::string> ids;
    for (const MiningModule* m : seen.modules) ids.push_back(m->id);
    std::sort(ids.begin(), ids.end());
    std::string key = seen.laser->id;
    for (const std::string& id : ids) key += "+" + id;
    const bool disagrees = !loadoutSeen_.empty() && key != loadoutSeen_;
    loadoutDisagreeing_ = disagrees ? loadoutDisagreeing_ + 1 : 0;
    loadoutAgreeing_ = key == loadoutSeen_ ? loadoutAgreeing_ + 1 : 1;
    loadoutSeen_ = key;
    if (loadoutAgreeing_ < 2) {
        // the next reading at once - unless they keep contradicting each other
        if (loadoutDisagreeing_ < 4) lastLoadoutRead_ = {};
        return;
    }
    if (key == loadoutSaid_) return;   // said already
    // Two readings alike pick the ship on the list that carries this. Where
    // none does, the ship flown takes it for its own - a module was swapped -
    // but what is kept for a ship is changed only on a reading seen three
    // times running, the third on the very next look.
    bool changed = false;
    const std::string fit =
        gui_->setSeenLoadout(kind, *seen.laser, seen.modules, loadoutAgreeing_ >= OWN_READINGS, &changed);
    if (fit.empty() && loadoutAgreeing_ < OWN_READINGS) {
        lastLoadoutRead_ = {};
        return;
    }
    loadoutSettled_ = true;
    loadoutSaid_ = key;
    std::string names = seen.laser->name;
    for (const MiningModule* m : seen.modules) names += std::string(", ") + m->name;
    std::cout << "\n[loadout] the HUD shows " << names
              << (fit.empty() ? std::string(" - no ship in the list has that, and none could take it")
                              : " - ship '" + fit + "'" + (changed ? ", which has it from now on" : ""))
              << std::endl;
}

void Application::clearRockView() {
    if (contentsFor_ > 0) logRockList("off", contentsFor_, 0, nullptr, contentsTries_, "the rock went off view");
    rockScans_.gone();
    keepRockScans();
    gui_->clearRock();
    contentsFor_ = 0;
    contentsWanted_ = 0;
    contentsTries_ = 0;
}

}  // namespace SCMiner
