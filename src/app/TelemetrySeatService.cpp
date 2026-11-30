// Where Game Telemetry puts the player, taken for the scan (TelemetrySeat.h):
// in the pilot's seat and the ship at once - the log says the ship late,
// often not before a target is picked -, the MOLE turret's head by its
// seat, and a slower scan while the player is on foot. Without the stream
// the log's word stands as before.
#include "AppInternal.h"
#include "TelemetrySeat.h"

namespace SCMiner {

void Application::takeTelemetrySeat(const Telemetry::Feed::State& state) {
    const Telemetry::Seat seat = Telemetry::seatOf(state.last, state.connected);
    const std::string said = !seat.known ? std::string("unknown")
                             : seat.onFoot ? std::string("on foot")
                                           : (seat.pilot ? "pilot of " : "aboard ") + seat.ship +
                                                 (seat.turret >= 0 ? ", turret " + std::to_string(seat.turret + 1) : "");
    const bool changed = said != telemetrySeatSaid_;
    if (changed) {
        telemetrySeatSaid_ = said;
        std::cout << "\n[telemetry] seat: " << said << std::endl;
    }
    telemetrySeat_ = seat;
    // ...and the ship it names goes where the log's does: the scan log, the
    // header, the window's fit, the loadout's seat (applyShip's own checks
    // say each change once)
    if (changed) applyShip();
    if (!gui_) return;
    // the turret's head: three heads, and the seat one of the MOLE's turrets
    const int head = seat.known && seat.turret >= 0 && gui_->headCount() == 3 ? seat.turret : -1;
    if (head != gui_->turretSeat()) {
        gui_->setTurretSeat(head);
        if (head >= 0) {
            std::cout << "\n[turret] the seat says head " << head + 1 << std::endl;
            // the HUD's line, read as before, checks it (takeTurretLaser)
            lastTurretRead_ = {};
        }
    }
}

bool Application::seated() const {
    if (telemetrySeat_.known) return telemetrySeat_.pilot;
    // a log the running game does not write: its last seat is no one's
    return logWrittenSince_.empty() && gameState_.inSeat();
}

std::string Application::seatShip() const {
    return telemetrySeat_.known && !telemetrySeat_.ship.empty() ? telemetrySeat_.ship : gameState_.ship();
}

std::string Application::seatKey() const {
    return shipModel_ + "|" + gameState_.hull() + "|" + (seated() ? "in" : "out") + "|" +
           std::to_string(gameState_.boardings());
}

bool Application::onFoot() const { return telemetrySeat_.known && telemetrySeat_.onFoot; }

}  // namespace SCMiner
