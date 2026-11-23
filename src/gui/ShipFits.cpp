// The player's ship fits: picking, adding, removing and naming fits and
// their heads, the loadout file, and the ship and loadout seen on the HUD.
// The Edit ship card that shows them is LoadoutCard.cpp.
#include "GuiInternal.h"

namespace SCMiner {

// What a new fit of a kind starts with: the head it comes with where no other
// ship takes that one (the Golem's Pitman) or where nothing reads the head off
// its HUD (the Hyun's Arbor MH1), or the strongest one that fits, on every
// hardpoint
static std::vector<MiningLoadout> startingHeads(const MiningShip& ship) {
    MiningLoadout start;
    if (ship.ownLaser) {
        start.laser = laserById(ship.ownLaser);
    } else if (ship.stockLaser && laserById(ship.stockLaser)) {
        start.laser = laserById(ship.stockLaser);
    } else {
        for (int i = 0; i < MINING_LASER_COUNT; i++) {
            const MiningLaser& l = MINING_LASERS[i];
            if (!laserFits(l, ship)) continue;
            if (!start.laser || l.fracture > start.laser->fracture) start.laser = &l;
        }
    }
    return std::vector<MiningLoadout>((size_t)(ship.heads > 0 ? ship.heads : 1), start);
}

int MinerGUI::fitLosingHull(std::vector<ShipFit>& fits, const std::string& hull) {
    if (hull.empty()) return -1;
    for (int i = 0; i < (int)fits.size(); i++) {
        auto& hulls = fits[i].hulls;
        const auto at = std::find(hulls.begin(), hulls.end(), hull);
        if (at == hulls.end()) continue;
        hulls.erase(at);
        fits[i].lost = true;
        return i;
    }
    return -1;
}

int MinerGUI::takeReplacement(std::vector<ShipFit>& fits, const MiningShip* kind, const std::string& hull) {
    if (!kind || hull.empty()) return -1;
    int waiting = -1, lost = 0;
    for (int i = 0; i < (int)fits.size(); i++) {
        const auto& hulls = fits[i].hulls;
        if (std::find(hulls.begin(), hulls.end(), hull) != hulls.end()) return -1;   // a hull already known
        if (fits[i].ship == kind && fits[i].lost) {
            waiting = i;
            lost++;
        }
    }
    if (lost != 1) return -1;
    auto& hulls = fits[waiting].hulls;
    hulls.push_back(hull);
    if ((int)hulls.size() > MAX_HULLS) hulls.erase(hulls.begin());
    fits[waiting].lost = false;
    return waiting;
}

std::string MinerGUI::uniqueFitName(const std::vector<ShipFit>& fits, const std::string& wanted, int except) {
    auto taken = [&](const std::string& name) {
        for (int i = 0; i < (int)fits.size(); i++) {
            if (i != except && _stricmp(fits[i].name.c_str(), name.c_str()) == 0) return true;
        }
        return false;
    };
    if (!taken(wanted)) return wanted;
    for (int n = 2;; n++) {
        const std::string numbered = wanted + " " + std::to_string(n);
        if (!taken(numbered)) return numbered;
    }
}

// The chosen fit's heads are live in heads_; the fit gets them back before
// anything else is picked, saved or taken away
void MinerGUI::storeFit() {
    storeHead();
    if (fit_ >= 0 && fit_ < (int)fits_.size()) fits_[fit_].heads = heads_;
}

void MinerGUI::pickFit(int index, bool byHand) {
    if (index < 0 || index >= (int)fits_.size()) return;
    storeFit();
    fit_ = index;
    ShipFit& fit = fits_[index];
    ship_ = fit.ship;
    for (ShipFit& other : fits_) {
        if (other.ship == fit.ship) other.last = false;
    }
    fit.last = true;
    if (fit.heads.empty()) fit.heads = startingHeads(*fit.ship);
    fitHeads(*fit.ship, fit.heads);
    heads_ = fit.heads;
    fitByHand_ = byHand;
    nameEditing_ = false;
    removeArmed_ = false;
    // the card shows the first head, and nothing of the last fit's is put
    // back into it on the way
    headShown_ = -1;
    useHead(0);
    setFiringAll();
    // the Gear page's list at its top again, nothing unfolded
    gearScroll_ = 0.0f;
    gearOpen_.clear();
    // Picked by hand while sitting in a hull the log has named: that hull
    // is this fit's from now on
    if (byHand) rememberHull();
    saveLoadout();
    keepOverlayHeight();
}

void MinerGUI::pickShipKind(const MiningShip& kind, bool byHand) {
    int pick = -1;
    for (int i = 0; i < (int)fits_.size(); i++) {
        if (fits_[i].ship != &kind) continue;
        if (pick < 0 || fits_[i].last) pick = i;
    }
    if (pick < 0) pick = addFit(kind);
    pickFit(pick, byHand);
}

int MinerGUI::addFit(const MiningShip& kind) {
    if ((int)fits_.size() >= MAX_FITS) return -1;
    ShipFit fit;
    fit.ship = &kind;
    fit.name = uniqueFitName(fits_, kind.name);
    fit.heads = startingHeads(kind);
    fits_.push_back(fit);
    return (int)fits_.size() - 1;
}

void MinerGUI::removeFit(int index) {
    if (index < 0 || index >= (int)fits_.size()) return;
    storeFit();
    const MiningShip* kind = fits_[index].ship;
    fits_.erase(fits_.begin() + index);
    if (index != fit_) {
        // one that is not chosen: the chosen one stays, one place up if it
        // stood after it
        if (fit_ > index) fit_--;
        saveLoadout();
        return;
    }
    fit_ = -1;
    ship_ = nullptr;
    nameEditing_ = false;
    removeArmed_ = false;
    // Another of its kind, flown last, if there is one; else the first
    int next = -1;
    for (int i = 0; i < (int)fits_.size(); i++) {
        if (fits_[i].ship == kind && (next < 0 || fits_[i].last)) next = i;
    }
    if (next < 0 && !fits_.empty()) next = 0;
    if (next >= 0) {
        pickFit(next, false);
        return;
    }
    // none left: the window is as a new install has it, "pick your ship"
    heads_.assign(1, MiningLoadout());
    headShown_ = 0;
    loadout_ = heads_[0];
    setFiringAll();
    saveLoadout();
}

// One hull, one fit: taken from any other that had it. Only while seated
// in it, and only in a fit of its kind.
void MinerGUI::rememberHull() {
    if (hull_.empty() || !shipInSeat_ || fit_ < 0 || fit_ >= (int)fits_.size()) return;
    if (!hullKind_ || fits_[fit_].ship != hullKind_) return;
    for (ShipFit& other : fits_) {
        other.hulls.erase(std::remove(other.hulls.begin(), other.hulls.end(), hull_), other.hulls.end());
    }
    std::vector<std::string>& hulls = fits_[fit_].hulls;
    hulls.push_back(hull_);
    if ((int)hulls.size() > MAX_HULLS) hulls.erase(hulls.begin());
}

std::wstring MinerGUI::fitTitle() const {
    if (fit_ < 0 || fit_ >= (int)fits_.size()) return ship_ ? toW(ship_->name) : std::wstring();
    return toW(fits_[fit_].name);
}

// The title typed over from here: the name it has stands in the field
// marked, as a field's text is when it is entered - a letter types over it
// whole, Enter keeps it
void MinerGUI::startNameEditing() {
    nameEditing_ = true;
    nameEntry_ = fitTitle();
    nameSelected_ = !nameEntry_.empty();
    craftedEditing_ = false;
}

// The title typed over: kept on Enter, a click elsewhere or another fit;
// dropped on Esc. Nothing typed keeps the name it had, and a name another
// fit has gets a number.
void MinerGUI::endNameEditing(bool keep) {
    if (!nameEditing_) return;
    nameEditing_ = false;
    nameSelected_ = false;
    if (!keep || fit_ < 0 || fit_ >= (int)fits_.size()) return;
    std::wstring typed = nameEntry_;
    while (!typed.empty() && typed.back() == L' ') typed.pop_back();
    while (!typed.empty() && typed.front() == L' ') typed.erase(typed.begin());
    if (typed.empty()) return;
    fits_[fit_].name = uniqueFitName(fits_, fromW(typed), fit_);
    saveLoadout();
}

void MinerGUI::fitHeads(const MiningShip& ship, std::vector<MiningLoadout>& heads) {
    heads.resize((size_t)(ship.heads > 0 ? ship.heads : 1));
    for (MiningLoadout& h : heads) {
        if (h.laser && !laserFits(*h.laser, ship)) h.laser = nullptr;
        if (!h.laser && ship.ownLaser) h.laser = laserById(ship.ownLaser);
        if (h.laser && (int)h.modules.size() > h.laser->slots) {
            h.modules.resize(h.laser->slots);
        }
    }
}

// The card edits one head at a time, so it has to be put back before another
// is picked up. Doing it in one place is the difference between three heads
// and three ways to lose one.
void MinerGUI::storeHead() {
    if (headShown_ >= 0 && headShown_ < (int)heads_.size()) heads_[headShown_] = loadout_;
}

void MinerGUI::useHead(int index) {
    if (index < 0 || index >= (int)heads_.size()) return;
    storeHead();
    headShown_ = index;
    laserPickerOpen_ = false;
    modulePicker_ = -1;
    moduleFilter_.clear();
    loadout_ = heads_[index];
    craftedEntry_.clear();
    if (loadout_.craftedPower != 0.0f) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.2f", loadout_.craftedPower);
        craftedEntry_ = buf;
    }
    craftedEditing_ = false;
}

// The list of ships. Its rows are painted by the parent, so the action row -
// four real child windows - has to step aside or it draws straight through
// them.
void MinerGUI::setShipPickerOpen(bool open) {
    if (shipPickerOpen_ == open) return;
    if (open) closeOtherSheets(shipPickerOpen_);
    // (over the Gear page as well: its ship card has the same field)
    if (open && !gearPage_) toScanPage();
    shipPickerOpen_ = open;
    layoutControls();
    InvalidateRect(hwnd_, nullptr, TRUE);
}

void MinerGUI::closeOtherSheets(const bool& opening) {
    if (&opening != &datarunnerOpen_ && datarunnerOpen_) showDatarunner(false);
    if (&opening != &loadoutOpen_ && loadoutOpen_) showLoadout(false);
    if (&opening != &placePickerOpen_ && placePickerOpen_) setPlacePickerOpen(false);
    if (&opening != &shipPickerOpen_ && shipPickerOpen_) setShipPickerOpen(false);
    if (&opening != &lookingOpen_ && lookingOpen_) setLookingOpen(false);
    if (&opening != &keysOpen_ && keysOpen_) showKeys(false);
    if (&opening != &aboutOpen_ && aboutOpen_) showAbout(false);
    if (&opening != &backupOpen_ && backupOpen_) showBackup(false);
    if (&opening != &whatsNewOpen_ && whatsNewOpen_) showWhatsNew(false);
    // the first start's UEX offer steps aside for another card, and comes back after it
    if (uexWelcome_.step) {
        showUexWelcome(0);
        uexOfferPending_ = true;
    }
}

bool MinerGUI::editShipTakesKeys(bool cardOpen, bool craftedEditing, bool nameEditing, int moduleListSlot,
                                 bool laserListOpen) {
    return cardOpen && (craftedEditing || nameEditing || moduleListSlot >= 0 || laserListOpen);
}

void MinerGUI::showLoadout(bool open) {
    if (loadoutOpen_ == open) return;
    if (open) closeOtherSheets(loadoutOpen_);
    // (over the Gear page as well: its ship card has the same button)
    if (open && !gearPage_) toScanPage();
    endNameEditing(true);    // a title half typed is kept, as a click elsewhere keeps it
    removeArmed_ = false;
    loadoutOpen_ = open;
    laserPickerOpen_ = false;
    modulePicker_ = -1;
    moduleFilter_.clear();
    craftedEditing_ = false;
    layoutControls();   // the four buttons go under the card, and come back
    // The card's one text field is painted, not a real edit control, so it
    // lives off WM_CHAR - and those go wherever the focus is. A button left
    // with the focus (REFINERY, say) would take every digit typed into the
    // crafted-% field. The ore list takes the focus for the same reason.
    if (open) SetFocus(hwnd_);
    if (open && loadout_.craftedPower != 0.0f) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.2f", loadout_.craftedPower);
        craftedEntry_ = buf;
    } else if (open) {
        craftedEntry_.clear();
    }
    InvalidateRect(hwnd_, nullptr, TRUE);
}

// The loadout, in a file a person can read and fix. The ids are the ones the
// game files use, so a line stays meaningful next to the tables even when
// nobody remembers what a "thcn_helix_s1" is.
MinerGUI::LoadoutFile MinerGUI::readLoadoutFile(std::istream& in) {
    LoadoutFile file;
    std::vector<MiningLoadout> unsorted;   // heads before any section: the one-ship file of before
    ShipFit* into = nullptr;               // the section being read, null for a ship this build does not know
    bool inSection = false;
    std::string line;
    while (std::getline(in, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        if (line.front() == '[' && line.back() == ']') {
            inSection = true;
            const MiningShip* kind = shipById(line.substr(1, line.size() - 2).c_str());
            into = nullptr;
            if (kind && (int)file.fits.size() < MAX_FITS) {
                file.fits.push_back(ShipFit());
                file.fits.back().ship = kind;
                into = &file.fits.back();
            }
            continue;
        }
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq);
        const std::string value = line.substr(eq + 1);
        std::vector<MiningLoadout>* heads = into ? &into->heads : (inSection ? nullptr : &unsorted);
        if (!inSection && key == "ship") file.ship = shipById(value.c_str());
        else if (!inSection && key == "fit") file.fit = value;
        else if (!inSection && key == "gadget") file.gadget = gadgetById(value.c_str());
        else if (into && key == "name") into->name = value;
        else if (into && key == "last") into->last = value == "1";
        else if (into && key == "lost") into->lost = value == "1";
        else if (into && key == "hull") {
            if (!value.empty() && (int)into->hulls.size() < MAX_HULLS) into->hulls.push_back(value);
        } else if (into && key == "crafted_kept") {
            // "<laser> <per cent>"
            const size_t space = value.find(' ');
            if (space == std::string::npos) continue;
            const MiningLaser* kept = laserById(value.substr(0, space).c_str());
            const float power = (float)std::atof(value.c_str() + space + 1);
            if (kept && power != 0.0f && (int)into->crafted.size() < MAX_CRAFTED_KEPT) {
                into->crafted.push_back({kept, power});
            }
        } else if (!heads) continue;
        else if (key == "head" || key == "laser") {
            // "laser=" is what the one-head version of this file used
            heads->push_back(MiningLoadout());
            heads->back().laser = laserById(value.c_str());
        } else if (key == "crafted") {
            if (!heads->empty()) heads->back().craftedPower = (float)std::atof(value.c_str());
        } else if (key == "module") {
            // (none: a slot left empty before a fitted one)
            if (!heads->empty()) {
                if (value == "none") heads->back().modules.push_back(nullptr);
                else if (const MiningModule* m = moduleById(value.c_str())) heads->back().modules.push_back(m);
            }
        }
    }
    // the file of before: its heads are its ship's
    if (file.ship && !unsorted.empty()) {
        bool listed = false;
        for (const ShipFit& f : file.fits) listed = listed || f.ship == file.ship;
        if (!listed) {
            ShipFit f;
            f.ship = file.ship;
            f.heads = unsorted;
            file.fits.push_back(f);
        }
    }
    // A name for every fit - the ship's own where the file gives none, as
    // every file before names did - and no two the same, the first keeping it
    for (ShipFit& f : file.fits) {
        while (!f.name.empty() && f.name.front() == ' ') f.name.erase(f.name.begin());
        if (f.name.empty()) f.name = f.ship->name;
    }
    for (size_t i = 1; i < file.fits.size(); i++) {
        const std::vector<ShipFit> before(file.fits.begin(), file.fits.begin() + (std::ptrdiff_t)i);
        file.fits[i].name = uniqueFitName(before, file.fits[i].name);
    }
    // What the file says has to be something the ship could actually fly. A
    // head that does not fit, more heads than hardpoints, more modules than
    // slots: each is a hand-edit or a leftover from an older file, and each is
    // trimmed rather than refused - the rest of the loadout is still good.
    for (ShipFit& f : file.fits) {
        if (!f.heads.empty()) fitHeads(*f.ship, f.heads);
        // (an empty slot is kept before a fitted one only)
        for (MiningLoadout& h : f.heads) {
            while (!h.modules.empty() && !h.modules.back()) h.modules.pop_back();
        }
    }
    return file;
}

void MinerGUI::writeLoadoutFile(std::ostream& out, const LoadoutFile& file) {
    out << "# Bedrock: what your ships carry. Delete the file to start over.\n";
    out << "# Each [ship] below is one of yours: name= is what you call it,\n";
    out << "# hull= the game's id of a hull it was flown in - sitting down in that\n";
    out << "# hull picks it again - and last=1 marks the one of its kind flown\n";
    out << "# last; lost=1, that its hull was destroyed with you in it, and the\n";
    out << "# next new hull of its kind is taken for the claimed one. A MOLE has\n";
    out << "# three heads, each with its own modules, so each\n";
    out << "# head= line starts a new one. crafted is the per cent a crafted laser\n";
    out << "# prints on itself - 0 for a stock one. The ids are the game's own, so\n";
    out << "# they still mean something in a year. fit= is the one chosen last.\n";
    out << "# A Prospector's or a Golem's head and modules are set from the ship's\n";
    out << "# own mining HUD while it is flown; crafted_kept= is the per cent of a\n";
    out << "# crafted laser the ship carried before, back when that laser is.\n";
    out << "# module=none is a slot left empty before a fitted module.\n";
    if (file.ship) out << "ship=" << file.ship->id << "\n";
    if (!file.fit.empty()) out << "fit=" << file.fit << "\n";
    if (file.gadget) out << "gadget=" << file.gadget->id << "\n";
    for (const ShipFit& f : file.fits) {
        if (!f.ship) continue;
        out << "[" << f.ship->id << "]\n";
        out << "name=" << f.name << "\n";
        if (f.last) out << "last=1\n";
        if (f.lost) out << "lost=1\n";
        for (const std::string& h : f.hulls) out << "hull=" << h << "\n";
        for (const MiningLoadout& h : f.heads) {
            out << "head=" << (h.laser ? h.laser->id : "") << "\n";
            out << "crafted=" << h.craftedPower << "\n";
            // A slot emptied before a fitted one is none, so the module
            // after it keeps its slot. A Bedrock of before knows no module
            // by that name and reads the rest packed, as it always did.
            size_t upTo = h.modules.size();
            while (upTo > 0 && !h.modules[upTo - 1]) upTo--;
            for (size_t k = 0; k < upTo; k++) {
                out << "module=" << (h.modules[k] ? h.modules[k]->id : "none") << "\n";
            }
        }
        for (const auto& kept : f.crafted) {
            if (kept.first) out << "crafted_kept=" << kept.first->id << " " << kept.second << "\n";
        }
    }
}

void MinerGUI::saveLoadout() {
    storeFit();
    LoadoutFile file;
    file.ship = ship_;
    if (fit_ >= 0 && fit_ < (int)fits_.size()) file.fit = fits_[fit_].name;
    // (not the one the log saw go on a rock: that is this rock's, not a setting)
    file.gadget = placed_.gadget && fittedGadget_ == placed_.gadget ? nullptr : fittedGadget_;
    file.fits = fits_;
    std::ofstream out(AppPaths::file(LOADOUT_FILE), std::ios::trunc);
    if (!out.is_open()) return;
    writeLoadoutFile(out, file);
}

void MinerGUI::loadLoadout() {
    std::ifstream in(AppPaths::file(LOADOUT_FILE));
    if (!in.is_open()) return;
    LoadoutFile file = readLoadoutFile(in);
    loadout_ = MiningLoadout();
    fittedGadget_ = file.gadget;
    fits_ = file.fits;
    fit_ = -1;
    ship_ = nullptr;
    heads_.clear();
    // The fit chosen last, by its name; a file of before names only its
    // kind, and then it is that kind's
    for (int i = 0; i < (int)fits_.size() && !file.fit.empty(); i++) {
        if (fits_[i].name == file.fit) fit_ = i;
    }
    for (int i = 0; i < (int)fits_.size() && fit_ < 0 && file.ship; i++) {
        if (fits_[i].ship == file.ship) fit_ = i;
    }
    if (fit_ >= 0) {
        ShipFit& chosen = fits_[fit_];
        ship_ = chosen.ship;
        if (chosen.heads.empty()) chosen.heads = startingHeads(*chosen.ship);
        heads_ = chosen.heads;
    }
    if (heads_.empty()) heads_.push_back(MiningLoadout());
    setFiringAll();
    headShown_ = 0;
    loadout_ = heads_[0];
}

void MinerGUI::setShip(const std::string& label, bool inSeat, const std::string& hull) {
    const std::wstring text = toW(label);
    if (text == shipLabel_ && inSeat == shipInSeat_ && hull == hull_) return;
    shipLabel_ = text;
    shipInSeat_ = inSeat;
    hull_ = hull;
    // The mining ship this is, by the model the log gives
    hullKind_ = nullptr;
    for (int i = 0; i < MINING_SHIP_COUNT && !label.empty(); i++) {
        const std::string name = MINING_SHIPS[i].name;
        const size_t space = name.find(' ');
        const std::string model = space == std::string::npos ? name : name.substr(space + 1);
        if (_stricmp(model.c_str(), label.c_str()) == 0) hullKind_ = &MINING_SHIPS[i];
    }
    // A hull no fit knows, where one fit of its kind lost its own with the
    // player in it: the claim that replaced it, and that fit's from now on -
    // whether the id comes with a target picked or with the seat left, since
    // the player jumps somewhere or steps out sooner or later. Two such fits
    // of one kind is the player's to sort out.
    if (hullKind_ && !hull.empty()) {
        const int replaced = takeReplacement(fits_, hullKind_, hull);
        if (replaced >= 0) {
            if (replaced != fit_) pickFit(replaced, false);
            fitByHand_ = true;   // its own hull now: as sure as a pick by hand
            saveLoadout();
        }
    }
    // Sat down in a mining ship the loadout is not set to: that ship's fit,
    // as it was left. Only when something here changes - the card may be
    // planning another ship's fit in the meantime, and a log read every few
    // seconds must not keep taking it away.
    if (inSeat && hullKind_) {
        // The very hull, when a fit has flown it: that tells two Prospectors apart
        int known = -1;
        for (int i = 0; i < (int)fits_.size() && !hull.empty(); i++) {
            const auto& hulls = fits_[i].hulls;
            if (fits_[i].ship == hullKind_ && std::find(hulls.begin(), hulls.end(), hull) != hulls.end()) known = i;
        }
        if (known >= 0) {
            if (known != fit_) pickFit(known, false);
            fitByHand_ = true;   // found by its hull: as sure as a pick by hand
        } else if (fit_ < 0 || fits_[fit_].ship != hullKind_) {
            pickShipKind(*hullKind_, false);
        }
        // A hull no fit has flown yet goes to the chosen one - when it is
        // sure that is the one: picked by hand, or the only one of its
        // kind. A fit picked by kind alone is a guess, and a guess taught
        // to a hull would pick itself from then on.
        if (known < 0 && !hull.empty() && fit_ >= 0 && fits_[fit_].ship == hullKind_) {
            int ofKind = 0;
            for (const ShipFit& f : fits_) ofKind += f.ship == hullKind_ ? 1 : 0;
            if (fitByHand_ || ofKind == 1) {
                rememberHull();
                saveLoadout();
            }
        }
    }
    InvalidateRect(hwnd_, nullptr, TRUE);
}

void MinerGUI::shipSeenOnHud(const MiningShip& kind) {
    if (fit_ >= 0 && fit_ < (int)fits_.size() && fits_[(size_t)fit_].ship == &kind) return;
    pickShipKind(kind, false);
    InvalidateRect(hwnd_, nullptr, TRUE);
}

// Whether a fit of `kind` has this laser and these modules, in any order,
// on its first head
static bool fitHasSeen(const MinerGUI::ShipFit& f, const MiningShip* kind, const MiningLaser* laser,
                       const std::vector<const MiningModule*>& modules) {
    if (!kind || !laser || f.ship != kind || f.heads.empty() || f.heads[0].laser != laser) return false;
    std::vector<const MiningModule*> seen, fitted;
    for (const MiningModule* m : modules) {
        if (m) seen.push_back(m);
    }
    for (const MiningModule* m : f.heads[0].modules) {
        if (m) fitted.push_back(m);
    }
    std::sort(seen.begin(), seen.end());
    std::sort(fitted.begin(), fitted.end());
    return fitted == seen;
}

int MinerGUI::fitForSeen(const std::vector<ShipFit>& fits, int current, const MiningShip* kind,
                         const MiningLaser* laser, const std::vector<const MiningModule*>& modules) {
    int found = -1;
    for (int i = 0; i < (int)fits.size(); i++) {
        if (!fitHasSeen(fits[i], kind, laser, modules)) continue;
        if (i == current) return i;
        if (found < 0 || fits[i].last) found = i;
    }
    return found;
}

int MinerGUI::fitsWithSeen(const std::vector<ShipFit>& fits, const MiningShip* kind, const MiningLaser* laser,
                           const std::vector<const MiningModule*>& modules) {
    int n = 0;
    for (const ShipFit& f : fits) n += fitHasSeen(f, kind, laser, modules) ? 1 : 0;
    return n;
}

int MinerGUI::fitOfHull(const std::vector<ShipFit>& fits, const MiningShip* kind, const std::string& hull) {
    for (int i = 0; i < (int)fits.size() && kind && !hull.empty(); i++) {
        const auto& hulls = fits[i].hulls;
        if (fits[i].ship == kind && std::find(hulls.begin(), hulls.end(), hull) != hulls.end()) return i;
    }
    return -1;
}

int MinerGUI::fitToAdapt(const std::vector<ShipFit>& fits, int current, const MiningShip* kind,
                         const std::string& hull, const MiningLaser* laser,
                         const std::vector<const MiningModule*>& modules) {
    (void)current;
    (void)modules;
    if (!kind || !laser) return -1;
    // the very hull, where the log has named it and a fit has flown it
    if (const int byHull = fitOfHull(fits, kind, hull); byHull >= 0) return byHull;
    // ...else the one fit of its kind there is - a hull it has not flown
    // yet goes to it too (setShip)
    int ofKind = 0, only = -1;
    for (int i = 0; i < (int)fits.size(); i++) {
        if (fits[i].ship != kind) continue;
        ofKind++;
        only = i;
    }
    if (ofKind == 1) return only;
    // None of the kind, or a hull none of them has flown: a ship of its own.
    // Several, and no hull named: nothing says which of them it is, and a
    // wrong pick would overwrite the other ship's modules.
    if (ofKind == 0 || !hull.empty()) return -1;
    return FIT_UNSURE;
}

bool MinerGUI::kindCarries(const MiningShip& kind, const MiningLaser& laser,
                           const std::vector<const MiningModule*>& modules) {
    if (kind.heads != 1 || !laserFits(laser, kind)) return false;
    int fitted = 0;
    for (const MiningModule* m : modules) fitted += m ? 1 : 0;
    return fitted <= laser.slots;
}

void MinerGUI::putLaser(std::vector<std::pair<const MiningLaser*, float>>& kept, MiningLoadout& head,
                        const MiningLaser* laser) {
    if (head.laser == laser) return;
    // The bonus a crafted laser prints on itself is that item's, typed in by
    // hand, and not the next laser's: aside with the one that leaves - one
    // figure a laser, the newest last - and back with one that returns. Two
    // hulls flown as one ship keep a figure each that way. Both the HUD and
    // the card's own laser pick go through here.
    if (head.laser && head.craftedPower != 0.0f) {
        const MiningLaser* leaving = head.laser;
        kept.erase(std::remove_if(kept.begin(), kept.end(), [&](const auto& k) { return k.first == leaving; }),
                   kept.end());
        kept.push_back({leaving, head.craftedPower});
        if ((int)kept.size() > MAX_CRAFTED_KEPT) kept.erase(kept.begin());
    }
    head.craftedPower = 0.0f;
    for (auto k = kept.begin(); k != kept.end(); ++k) {
        if (k->first != laser) continue;
        head.craftedPower = k->second;
        kept.erase(k);
        break;
    }
    head.laser = laser;
}

bool MinerGUI::fitTakes(ShipFit& fit, const MiningLaser& laser, const std::vector<const MiningModule*>& modules) {
    if (!fit.ship || !kindCarries(*fit.ship, laser, modules)) return false;
    if (fit.heads.empty()) fit.heads.assign(1, MiningLoadout());
    MiningLoadout& head = fit.heads[0];
    const bool sameLaser = head.laser == &laser;
    const std::vector<const MiningModule*> before = head.modules;
    putLaser(fit.crafted, head, &laser);
    head.modules.clear();
    for (const MiningModule* m : modules) {
        if (m) head.modules.push_back(m);
    }
    // An active module the fit has and the HUD does not show stays on - on
    // the same laser, while the head has a slot for it. One that is not
    // firing changes nothing in the Head column, so a list that lost it in
    // the rock behind still passes that check. A list as long as the head
    // has slots is the whole of it; one taken off for real comes off on the
    // card.
    if (sameLaser) {
        for (const MiningModule* m : before) {
            if (!m || !m->active || (int)head.modules.size() >= laser.slots) continue;
            const auto had = std::count(before.begin(), before.end(), m);
            const auto has = std::count(head.modules.begin(), head.modules.end(), m);
            if (has < had) head.modules.push_back(m);
        }
    }
    return true;
}

std::string MinerGUI::setSeenLoadout(const MiningShip& kind, const MiningLaser& laser,
                                     const std::vector<const MiningModule*>& modules, bool own, bool* changed) {
    if (changed) *changed = false;
    storeFit();
    // The ship flown, where the log names its hull and a fit has flown it:
    // that fit, whatever another one carries - what its HUD shows is what it
    // has now. Else the fit that has what the HUD shows; it is that ship for
    // sure only when it is the one fit that has it, for two alike are told
    // apart by nothing on the HUD, and a hull taught to the wrong one would
    // pick it from then on.
    const std::string hull = hullKind_ == &kind && shipInSeat_ ? hull_ : std::string();
    const int byHull = fitOfHull(fits_, &kind, hull);
    int match = byHull >= 0 ? (fitHasSeen(fits_[(size_t)byHull], &kind, &laser, modules) ? byHull : -1)
                            : fitForSeen(fits_, fit_, &kind, &laser, modules);
    bool sure = byHull >= 0 || (match >= 0 && fitsWithSeen(fits_, &kind, &laser, modules) == 1);
    bool taken = false;
    if (match < 0 && own && kindCarries(kind, laser, modules)) {
        // No ship in the list carries this: the one flown does from now on.
        // Which that is, the hull says where the log has named it, or it is
        // the one ship of its kind there is; a ship of this kind that has
        // not been flown yet is put on the list. Of several, with no hull
        // named yet, none: it waits for the log to name it.
        match = fitToAdapt(fits_, fit_, &kind, hull, &laser, modules);
        if (match == FIT_UNSURE) return std::string();
        if (match < 0) match = addFit(kind);
        if (match < 0) return std::string();
        const std::vector<MiningLoadout> was = fits_[(size_t)match].heads;
        if (!fitTakes(fits_[(size_t)match], laser, modules)) return std::string();
        // ...and where it keeps what it had (an active module not shown),
        // nothing has changed
        const auto& now = fits_[(size_t)match].heads;
        taken = was.size() != now.size() || was[0].laser != now[0].laser || was[0].modules != now[0].modules ||
                was[0].craftedPower != now[0].craftedPower;
        sure = true;
    }
    if (match < 0) return std::string();
    if (match != fit_) {
        pickFit(match, false);
    } else if (taken) {
        // the chosen fit's heads are live in heads_, and the card's in
        // loadout_: both from the fit again
        heads_ = fits_[(size_t)fit_].heads;
        headShown_ = -1;
        useHead(0);
    }
    // What the ship shows, where it says which fit for sure, is as sure as a
    // pick by hand: the hull the log names is this fit's, and a hull it
    // names later is taught to it too
    if (sure) {
        fitByHand_ = true;
        if (hullKind_ == &kind) rememberHull();
    }
    if (taken || (sure && hullKind_ == &kind)) saveLoadout();
    if (hwnd_) InvalidateRect(hwnd_, nullptr, TRUE);
    if (changed) *changed = taken;
    return fits_[(size_t)match].name;
}

void MinerGUI::shipLost(const std::string& hull) {
    if (fitLosingHull(fits_, hull) < 0) return;
    saveLoadout();
    if (hwnd_) InvalidateRect(hwnd_, nullptr, TRUE);
}

}  // namespace SCMiner
