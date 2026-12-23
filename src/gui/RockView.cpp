// The rock view, standing in for the signature view while the game's scan
// panel is up: the rock and what Application hands over for it, the verdict,
// the rock card, its output, head suggestions, gadget words and advice.
#include "GuiInternal.h"
#include "Lang.h"

namespace SCMiner {

namespace {

// The widest of a text's parts ("a  \u00B7  b"): less room than that and
// fitLines has to break inside a part
float widestPart(Gdiplus::Graphics& g, const std::wstring& t, const Gdiplus::Font& f,
                 const std::wstring& sep = L"  \u00B7  ") {
    float widest = 0;
    for (size_t from = 0;;) {
        const size_t at = t.find(sep, from);
        widest = (std::max)(widest, lineWidth(g, t.substr(from, at == std::wstring::npos ? std::wstring::npos : at - from), f));
        if (at == std::wstring::npos) break;
        from = at + sep.size();
    }
    return widest;
}

}  // namespace

// The scan panel is on screen and says this. Nothing is dismissed and nothing
// is clicked: the window follows what the game is showing, because a player
// who has just scanned a rock is asking about that rock and not about the
// signature that led them to it.
void MinerGUI::updateRock(const RockStats& read) {
    // A rock's panel read off the screen is as much proof the capture works as
    // a signature: the borderless notice retires, and the window's rock view
    // shows the list under the card - also in a session that goes straight to
    // the rocks and never reads a signature.
    if (read.mass > 0 && !everRead_) {
        everRead_ = true;
        layoutControls();
    }
    if (read.mass > 0) routeCardDone_ = true;   // (and so does a rock's)
    // A gadget the log saw go on a rock: where this is that rock, the panel
    // prints its figures with the gadget, and they are taken back to the
    // rock's own (see GadgetOnRock). One no rock was read for in ten minutes
    // says nothing of whichever rock comes now.
    const auto now = std::chrono::steady_clock::now();
    if (placed_.gadget && placed_.mass <= 0 && now - placedSince_ > std::chrono::minutes(10)) {
        if (fittedGadget_ == placed_.gadget) fittedGadget_ = nullptr;
        placed_ = GadgetOnRock();
    }
    const MiningGadget* const onRock = placed_.gadget;
    const bool wasOnView = placed_.onView;
    const RockStats rock = placed_.take(read);
    if (onRock) {
        // ...as it comes into view, not on every read: that would put it back
        // over a gadget picked by hand, and no other could be weighed while that
        // rock is in view.
        if (placed_.onView && !wasOnView) fittedGadget_ = onRock;
        else if (!placed_.onView && fittedGadget_ == onRock) fittedGadget_ = nullptr;
        if (placed_.onView != wasOnView) InvalidateRect(hwnd_, nullptr, FALSE);
    }
    rockReadAt_ = now;
    // The panel is read on every scan, so a rock held steady would otherwise
    // redraw the window several times a second for nothing. Only the figures
    // that are actually shown count as a change - the distance included, since
    // it moves the fracture power and the bar with it.
    const bool changed = !rockInView_
        || std::abs(rock.mass - rock_.mass) > 0.5f
        || std::abs(rock.resistance - rock_.resistance) > 0.1f
        || std::abs(rock.instability - rock_.instability) > 0.01f
        || std::abs(rock.distance - rock_.distance) > 0.2f
        || rock.resistanceAdjusted != rock_.resistanceAdjusted
        || rock.ore != rock_.ore;

    rock_ = rock;
    if (!rockInView_) {
        rockInView_ = true;
        placeOreRowsButton();
    }
    if (changed) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::setGadgetPlaced(const MiningGadget* gadget, const std::string& rockClass, long long ageSeconds) {
    if (placed_.gadget && fittedGadget_ == placed_.gadget) fittedGadget_ = nullptr;
    placed_ = GadgetOnRock();
    if (gadget) {
        placed_.gadget = gadget;
        // "MineableRock_AsteroidLegendary_Savrilium", "MineableRock_Asteroid
        // Uncommon_Torite_RCD_Large", "MineableRock_FPS_Hadanite": the third
        // word is the ore, in all 110 rock classes of 4.10
        if (rockClass.rfind("MineableRock_", 0) == 0) {
            const size_t kind = rockClass.find('_', 13);
            if (kind != std::string::npos) {
                const size_t end = rockClass.find('_', kind + 1);
                placed_.oreWord = rockClass.substr(kind + 1, end == std::string::npos ? std::string::npos : end - kind - 1);
            }
        }
        placedSince_ = std::chrono::steady_clock::now() - std::chrono::seconds(ageSeconds > 0 ? ageSeconds : 0);
        // The rock on the panel before it went on is the one it went on - a
        // player scans a rock, gets out and sticks the gadget on that one.
        // Its figures are the rock's own still, and the gadget is put on
        // them here until the panel is read again. A rock read AFTER it went
        // on (a crew mate placed it while the panel was up) may show either;
        // the next reading settles it.
        const bool before = rock_.mass > 0 && rockReadAt_ != std::chrono::steady_clock::time_point{} &&
                            rockReadAt_ <= placedSince_ && placedSince_ - rockReadAt_ < std::chrono::minutes(10);
        if (before && placed_.oreFits(rock_.ore)) {
            placed_.mass = rock_.mass;
            placed_.onView = true;
            fittedGadget_ = gadget;
        }
    }
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

// One of the six, clicked: on, or off again. The one the log saw go on comes
// off for good - the player knows their rock better than a log line does.
void MinerGUI::pickGadget(const MiningGadget* gadget) {
    if (placed_.gadget && placed_.onView && gadget == placed_.gadget) {
        placed_ = GadgetOnRock();
        fittedGadget_ = nullptr;
        return;
    }
    fittedGadget_ = (fittedGadget_ == gadget) ? nullptr : gadget;
}

void MinerGUI::clearRock() {
    rockContents_ = RockContents();
    if (!rockInView_) return;
    rockInView_ = false;
    placeOreRowsButton();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::setRockContents(const RockContents& contents) {
    bool same = contents.parts.size() == rockContents_.parts.size();
    for (size_t i = 0; same && i < contents.parts.size(); i++) {
        const RockPartRead& a = contents.parts[i];
        const RockPartRead& b = rockContents_.parts[i];
        same = a.ore == b.ore && a.inert == b.inert && a.percent == b.percent && a.quality == b.quality;
    }
    rockContents_ = contents;
    placeOreRowsButton();
    if (!same && hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::setRockShare(bool on, bool available) {
    rockShareOn_ = on;
    rockShareAvailable_ = available;
    if (settings_) InvalidateRect(settings_, nullptr, FALSE);
}

float MinerGUI::rockStripHeight() const {
    if (rockContents_.parts.empty() || !everRead_) return 0.0f;
    // a third line, the SCU of every part, once the panel has said the rock's;
    // and under it what a player on UEX pays for a part of 900 or more
    return (rock_.scu > 0 ? scaleF(57) : scaleF(43)) + (rockMarketLine().empty() ? 0.0f : scaleF(16));
}

// What a part comes to, at x, y: the figure bold and white, "SCU" small and
// grey on it, their feet on one line (the overlay draws it the same way)
static void drawAmount(Gdiplus::Graphics& g, const std::wstring& amount, const Gdiplus::Font& figureFont,
                       const Gdiplus::Font& unitFont, float x, float y, float room) {
    Gdiplus::StringFormat noWrap;
    noWrap.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::SolidBrush figureBrush(COL_TEXT), unitBrush(COL_TEXT_DIM);
    Gdiplus::RectF figureW;
    g.MeasureString(amount.c_str(), -1, &figureFont, Gdiplus::PointF(0, 0), &figureW);
    const float lift = fontAscent(figureFont) - fontAscent(unitFont);
    g.DrawString(amount.c_str(), -1, &figureFont, Gdiplus::RectF(x, y, room, figureW.Height), &noWrap, &figureBrush);
    const float ux = x + figureW.Width - figureFont.GetSize() * 0.2f;   // GDI+ pads what it measures
    if (ux < x + room) {
        g.DrawString(tr(L"SCU"), -1, &unitFont, Gdiplus::RectF(ux, y + lift, x + room - ux, figureW.Height), &noWrap,
                     &unitBrush);
    }
}

// ...and the last band, 1000, blinks in the legendary colour: on the beat
// that blinks the looked-for parts, steady while the scan is off and
// nothing beats
Gdiplus::Color MinerGUI::qualityColor(int quality) {
    const Gdiplus::Color colour = getRarityColor(qualityRarity(quality));
    if (quality >= QUALITY_BAND_EDGES[7] && liveModeActive_ && !pulseOn_) {
        return Gdiplus::Color(90, colour.GetR(), colour.GetG(), colour.GetB());
    }
    return colour;
}

// ---------------------------------------------------------------------------
// The rock view. It stands in for the signature view while the game's scan
// panel is up, because the two answer different questions and never both at
// once: a signature asks "is this worth stopping for", a scanned rock asks
// "can I break it". The bands are laid out the same way so the switch does not
// feel like a different program.
//
// It is laid out in the order the questions come at the seat: what the rock
// is; whether what the ship flies breaks it, and at what laser power; which
// head does it alone; what would break it when nothing on board does; and
// whether a gadget is needed. One verdict - rockVerdict() - is worked out and
// drawn here and in the compact overlay, so the two never disagree.
// ---------------------------------------------------------------------------

namespace {

// "Helix II  ·  3× Rieger-C3  ·  crafted +28.84 %": a head and what is on it
std::wstring fitWords(const MiningLoadout& fit, bool withCraft) {
    if (!fit.laser) return L"";
    std::wstring out = laserShortName(*fit.laser) + moduleWords(fit.modules);
    if (withCraft && fit.craftedPower != 0.0f) {
        wchar_t craft[40];
        printInto(craft, 40, tr(L"  ·  crafted %+.2f %%"), fit.craftedPower);
        out += craft;
    }
    return out;
}

// "61 %", or "57–65 %" when the rock's instability moves the point
std::wstring powerWords(float hold, float sway) {
    wchar_t text[48];
    if (sway > 0.0f) {
        std::swprintf(text, 48, L"%.0f–%.0f %%", (std::max)(0.0f, hold - sway), hold + sway);
    } else {
        std::swprintf(text, 48, L"%.0f %%", hold);
    }
    return text;
}

// "52 % laser power will hold charge steady": what the hold point is - the
// laser power at which what goes into the rock and what it gives back
// balance, so the charge stands about still there and rises above it. At
// the edge of what the laser does, it says that full power is what raises
// the charge.
std::wstring holdWords(float hold, float sway, const std::wstring& fired, bool roomToClimb) {
    std::wstring out = powerWords(hold, sway) + tr(L" laser power will hold charge steady");
    if (!fired.empty()) out += tr(L" using ") + fired;
    if (!roomToClimb) out += tr(L" - Full laser power sufficient to raise charge");
    return out;
}

// ...the same for heads that hold it only together, each at that power
std::wstring eachHeadWords(float hold, float sway, const std::wstring& fired) {
    std::wstring out = powerWords(hold, sway) + tr(L" power on each laser will hold charge steady");
    if (!fired.empty()) out += tr(L" using ") + fired;
    return out;
}

}  // namespace

// The one answer the view gives, worked out once. Every figure in it is the
// same arithmetic the head rows show: what each head puts through this rock
// at this distance against what the rock gives back (0.2 x mass), and the
// laser power at which the two balance - the charge level stands still
// there and climbs above it.
// The active modules the figures count as fired, on these heads. The
// LOADOUT counts every module fitted as running - Surge included - so the
// figure says "with Surge fired", and the line under it what the laser
// does alone.
std::wstring MinerGUI::firedWords(const std::vector<const MiningLoadout*>& fits) const {
    std::vector<std::pair<const MiningModule*, int>> counted;
    for (const MiningLoadout* fit : fits) {
        if (!fit || !fit->laser) continue;
        for (const MiningModule* m : countedModules(*fit)) {
            if (!m->active) continue;
            bool seen = false;
            for (auto& c : counted) {
                if (c.first == m) { c.second++; seen = true; }
            }
            if (!seen) counted.push_back({m, 1});
        }
    }
    std::wstring out;
    for (const auto& c : counted) {
        if (!out.empty()) out += L" + ";
        out += toW(moduleShortName(*c.first));
        if (c.second > 1) out += L" \u00D7" + std::to_wstring(c.second);
    }
    return out;
}

float MinerGUI::holdWithoutActives(const std::vector<const MiningLoadout*>& fits) const {
    if (rock_.mass <= 0) return -1;
    const float resistance = rockResistanceForBreak();
    float through = 0;
    for (const MiningLoadout* fit : fits) {
        if (!fit || !fit->laser) continue;
        const LaserOutput alone = outputOf(*fit, rock_.distance, false);
        through += alone.atRange * resistanceLetsThrough(resistance, alone.resistance);
    }
    if (through <= 0) return -1;
    const float share = rock_.mass * modelOf(rock_).decayPerMass / through;
    return share <= BREAK_EDGE ? share * 100.0f : -1.0f;
}

void MinerGUI::sayFired(RockVerdict& v, const std::vector<const MiningLoadout*>& fits, std::wstring& note) const {
    v.fired = firedWords(fits);
    if (v.fired.empty()) return;
    v.holdAlone = holdWithoutActives(fits);
    wchar_t text[96];
    if (v.holdAlone > 0) {
        printInto(text, 96, tr(L"Without %ls approximately %.0f %%"), v.fired.c_str(), v.holdAlone);
    } else {
        printInto(text, 96, tr(L"Without %ls charge cannot be held steady"), v.fired.c_str());
    }
    note = std::wstring(text) + (note.empty() ? L"" : L"  ·  " + note);
}

MinerGUI::RockVerdict MinerGUI::rockVerdict() const {
    RockVerdict v;
    wchar_t text[256];
    if (!loadout_.laser) {
        v.kind = RockVerdict::NoLoadout;
        v.headline = tr(L"NO LOADOUT SELECTED");
        v.instruction = tr(L"Select your ship under SHIP, then its laser heads under EDIT SHIP");
        v.note = tr(L"Rock cannot be analyzed without them");
        return v;
    }
    if (rock_.mass <= 0) {
        v.kind = RockVerdict::Unread;
        v.headline = tr(L"READING PANEL");
        v.instruction = tr(L"Awaiting stable mass reading");
        return v;
    }
    if (firingCount() == 0) {
        v.kind = RockVerdict::HeadsOff;
        v.headline = tr(L"ALL LASER HEADS OFF");
        v.instruction = tr(L"Switch on at least one head below");
        v.note = tr(L"Each head row is a switch");
        return v;
    }

    const LaserOutput out = firingOutput();
    const float needs = rock_.mass * modelOf(rock_).decayPerMass;
    const int heads = firingCount();
    v.sway = rock_.instability > 1.0f ? 4.0f : 0.0f;

    if (rock_.distance > 0 && out.falloff <= 0.0f) {
        float zeroRange = 0;
        for (size_t i = 0; i < heads_.size(); i++) {
            if (i < firing_.size() && firing_[i] && heads_[i].laser) {
                zeroRange = (std::max)(zeroRange, heads_[i].laser->zeroRange);
            }
        }
        if (zeroRange == 0) zeroRange = loadout_.laser->zeroRange;
        v.kind = RockVerdict::OutOfRange;
        v.headline = tr(L"OUT OF RANGE");
        printInto(text, 256, tr(L"Maximum laser effective range %.0f meters - Rock currently at %.1f meters"), zeroRange, rock_.distance);
        v.instruction = text;
        return v;
    }

    // Where to stand when a head is too strong for the rock up close: it
    // cannot be turned down below its minimum, so the charge climbs on its
    // own, and distance is the one control left. Provisional with the
    // range falloff - see distanceFor.
    const auto tooStrong = [&](const MiningLoadout& fit, int head, float share) {
        v.kind = RockVerdict::SoloOverpowered;
        v.head = head;
        v.hold = share * 100.0f;
        v.floor = fit.laser->throttleMin * 100.0f;
        v.headline = tr(L"MIN LASER POWER AT OPTIMAL RANGE - HIGH");
        v.who = head >= 0 && heads_.size() > 1 ? headPlace(head) + L" " + headLabel(head) : L"";
        const LaserOutput one = outputOf(fit, rock_.distance);
        DistanceAdvice back;
        if (one.falloff > 0.0f && share > 0.0f) back = distanceFor(*fit.laser, share * one.falloff);
        printInto(text, 256, tr(L"Steadying the charge requires %.0f %%, below the laser's minimum of %.0f %%"),
                      v.hold, v.floor);
        v.instruction = text;
        std::wstring note;
        if (back.backOff && !back.tooLittle) {
            // what to do, and under it why
            note = v.instruction;
            printInto(text, 256, tr(L"Back away to near %.0f meters, then set laser power near %.0f %% to steady "
                          L"the charge"), back.metres, back.throttle);
            v.instruction = text;
        } else {
            note = tr(L"Charge will rise even at minimum power");
        }
        v.good = true;
        sayFired(v, {&fit}, note);
        v.note = note;
    };

    // One head, one person: the head that does it alone is the answer, and
    // the MOLE's three together only count with a person on each
    if (heads_.size() > 1) {
        std::vector<int> alone = headsThatHoldAlone();
        // ...and in a turret, the player's own head first: the one the
        // player can fly from there, other heads after it. Too strong for
        // the rock, it is still the one, to be backed away with.
        const int own = ownHead();
        if (own >= 0) {
            // out of its reach, whatever the other heads reach: the player's
            // head is the one to close in with
            if (rock_.distance > 0 && outputOf(heads_[own], rock_.distance).falloff <= 0.0f) {
                v.kind = RockVerdict::OutOfRange;
                v.head = own;
                v.headline = tr(L"OUT OF RANGE");
                printInto(text, 256, tr(L"Maximum laser effective range %.0f meters - Rock currently at %.1f meters"),
                              heads_[own].laser->zeroRange, rock_.distance);
                v.instruction = text;
                return v;
            }
            const auto at = std::find(alone.begin(), alone.end(), own);
            if (at != alone.end()) {
                alone.erase(at);
                alone.insert(alone.begin(), own);
            } else {
                const float share = shareForHead(own);
                if (share > 0 && share <= BREAK_EDGE) {
                    tooStrong(heads_[own], own, share);
                    return v;
                }
            }
        }
        if (!alone.empty()) {
            const int head = alone[0];
            const float share = shareForHead(head);
            v.kind = RockVerdict::Solo;
            v.head = head;
            v.hold = share * 100.0f;
            v.floor = heads_[head].laser->throttleMin * 100.0f;
            v.good = share <= BREAK_COMFORTABLE;
            v.headline = tr(L"CAPABLE SOLO");
            v.who = headPlace(head) + L" " + headLabel(head);
            std::wstring note;
            for (size_t k = 1; k < alone.size(); k++) {
                const float other = shareForHead(alone[k]);
                printInto(text, 256, tr(L"%s at %.0f %%"), headPlace(alone[k]).c_str(),
                              (std::min)(100.0f, other * 100.0f));
                note += (note.empty() ? tr(L"Also capable - ") : L", ") + std::wstring(text);
            }
            if (heads > 1) {
                const ThrottleAdvice all = throttleFor(rock_.mass, loadout_.laser, out.atRange,
                                                       modelOf(rock_).decayPerMass);
                printInto(text, 256, tr(L"All %d lasers together at approximately %s power each"), heads,
                              powerWords(all.toHold, v.sway).c_str());
                if (!note.empty()) note += L"  ·  ";
                note += text;
            }
            sayFired(v, {&heads_[head]}, note);
            v.instruction = holdWords(v.good ? v.hold : (std::min)(100.0f - v.sway, v.hold), v.sway, v.fired, v.good);
            v.note = note;
            return v;
        }
        const int calm = leastOverpoweredHead();
        if (calm >= 0) {
            tooStrong(heads_[calm], calm, shareForHead(calm));
            return v;
        }
        const std::vector<int> together = fewestHeadsNeeded();
        const ThrottleAdvice all = throttleFor(rock_.mass, loadout_.laser, out.atRange, modelOf(rock_).decayPerMass);
        if (!together.empty()) {
            float have = 0, floor = 0;
            std::wstring which;
            for (int i : together) {
                have += onRock(i).atRange;
                floor = (std::max)(floor, heads_[i].laser->throttleMin * 100.0f);
                if (!which.empty()) which += L" + ";
                which += headPlace(i);
            }
            v.kind = RockVerdict::Crew;
            v.hold = needs / have * 100.0f;
            v.floor = floor;
            v.crew = (int)together.size();
            // every head there is: no names to list, and nobody to leave out
            const bool everyHead = v.crew == heads;
            printInto(text, 256, everyHead ? tr(L"ALL %d LASERS REQUIRED") : tr(L"%d LASERS REQUIRED"), v.crew);
            v.headline = text;
            if (!everyHead) v.who = which;
            std::vector<const MiningLoadout*> fits;
            for (int i : together) fits.push_back(&heads_[i]);
            std::wstring note = everyHead ? tr(L"Not breakable solo, all available lasers must be manned to break deposit")
                                          : tr(L"Not breakable solo");
            sayFired(v, fits, note);
            v.instruction = eachHeadWords(v.hold, v.sway, v.fired) + tr(L"  ·  One operator per laser required");
            v.note = note;
            return v;
        }
        if (all.possible) {
            v.kind = RockVerdict::AllHeads;
            v.hold = all.toHold;
            v.floor = loadout_.laser->throttleMin * 100.0f;
            v.crew = heads;
            printInto(text, 256, tr(L"ALL %d LASERS REQUIRED"), heads);
            v.headline = text;
            std::vector<const MiningLoadout*> fits;
            for (size_t i = 0; i < heads_.size(); i++) {
                if (i < firing_.size() && firing_[i] && heads_[i].laser) fits.push_back(&heads_[i]);
            }
            std::wstring note = tr(L"Not breakable solo, all available lasers must be manned to break deposit");
            sayFired(v, fits, note);
            v.instruction = eachHeadWords(v.hold, v.sway, v.fired) + tr(L"  ·  One operator per laser required");
            v.note = note;
            return v;
        }
    } else {
        const ThrottleAdvice one = throttleFor(rock_.mass, loadout_.laser, out.atRange, modelOf(rock_).decayPerMass);
        if (one.possible && one.overpowered) {
            tooStrong(loadout_, -1, one.toHold / 100.0f);
            return v;
        }
        if (one.possible) {
            v.kind = RockVerdict::Solo;
            v.head = 0;
            v.hold = one.toHold;
            v.floor = loadout_.laser->throttleMin * 100.0f;
            v.good = one.toHold <= BREAK_COMFORTABLE * 100.0f;
            v.headline = tr(L"CAPABLE");
            std::wstring note;
            if (v.good) {
                printInto(text, 256, tr(L"%.0f %% power remains above that to raise the charge"), one.headroom);
                note = text;
            } else {
                note = tr(L"Laser's full power barely above deposit requirements - Charge will rise slowly");
            }
            sayFired(v, {&loadout_}, note);
            v.instruction = holdWords(v.good ? v.hold : (std::min)(100.0f - v.sway, v.hold), v.sway, v.fired, v.good);
            v.note = note;
            return v;
        }
    }

    // Nothing on board holds it: what the rock takes against what the heads
    // give it
    v.kind = RockVerdict::WontHold;
    v.headline = heads > 1 ? tr(L"LASERS CANNOT BREAK DEPOSIT") : tr(L"LASER CANNOT BREAK DEPOSIT");
    printInto(text, 256, tr(L"Required power: %s | Available power: %s"), formatNumber((int)needs).c_str(),
                  formatNumber((int)out.atRange).c_str());
    v.instruction = text;
    // only heads with a laser in them could add to it: an empty turret is no
    // help, and is not counted
    int fitted = 0;
    for (const MiningLoadout& h : heads_) {
        if (h.laser) fitted++;
    }
    if (heads < fitted) {
        printInto(text, 256, tr(L"%d of %d lasers active - Remaining lasers would add power"), heads, fitted);
        v.note = text;
    }
    return v;
}

// What the head rows say about a head on its own: the laser power it would
// need, and whether that is a setting anyone can make
MinerGUI::HeadState MinerGUI::headState(int head) const {
    HeadState s;
    if (head < 0 || head >= (int)heads_.size() || !heads_[head].laser) {
        s.words = tr(L"Empty");
        return s;
    }
    const float share = shareForHead(head);
    wchar_t text[64];
    if (rock_.mass <= 0) {
        s.words = L"—";
    } else if (share < 0) {
        s.words = tr(L"Out of range");
    } else if (share > BREAK_EDGE) {
        printInto(text, 64, tr(L"Requires %.0f %%"), share * 100.0f);
        s.words = text;
    } else if (share < heads_[head].laser->throttleMin) {
        printInto(text, 64, tr(L"%.0f %% - Below %.0f %% minimum"), share * 100.0f,
                      heads_[head].laser->throttleMin * 100.0f);
        s.words = text;
        s.standing = 1;
    } else if (share <= BREAK_COMFORTABLE) {
        std::swprintf(text, 64, L"%.0f %%", share * 100.0f);
        s.words = text;
        s.standing = 2;
    } else {
        printInto(text, 64, tr(L"%.0f %% - Slow charge"), (std::min)(100.0f, share * 100.0f));
        s.words = text;
        s.standing = 1;
    }
    // A head whose figure counts an active module as fired says what it
    // needs without: the number before the Surge is fired, or after it ran out
    if (rock_.mass > 0 && share >= 0 && !firedWords({&heads_[head]}).empty()) {
        const float alone = holdWithoutActives({&heads_[head]});
        if (alone > 0) {
            printInto(text, 64, tr(L"  ·  %.0f %% without module"), alone);
        } else {
            printInto(text, 64, tr(L"  ·  Module required"));
        }
        s.words += text;
    }
    return s;
}

void MinerGUI::drawRockCard(Gdiplus::Graphics& g, int cw) {
    Gdiplus::Font labelFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font valueFont(&lightNumeralFamily(), scaleF(Type::HERO), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font smallFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font figureFont(&numeralFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font pillFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font amountFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font unitFont(&textFamily(), scaleF(Type::MICRO), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);

    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);

    const float M = (float)scale(MARGIN);
    const float top = (float)scale(LY_SIGCARD) + belowContext();
    const float stripH = rockStripHeight();
    const float cardH = scaleF(76) + stripH;
    Gdiplus::RectF card(M - scaleF(6), top, (float)cw - 2 * M + scaleF(12), cardH);
    // A card like the signature's that stands here when no rock is up, the
    // label and the big number where it has them, so they do not jump
    // between the two; the mass in amber is what says this is the live thing
    mainscanCard(g, card, scaleF(1.0f));
    const float left = M + scaleF(6);

    g.DrawString(tr(L"SCANNED DEPOSIT"), -1, &labelFont, Gdiplus::PointF(left, top + scaleF(10)), &faintBrush);

    // The mass, big, the way the signature number is. The panel's figure is
    // in kilograms: what it is and its unit stand beside it, on the lines
    // the other three figures use for theirs - their feet on the big
    // number's line, the labels over them level with its top.
    float figuresFrom = left + scaleF(170);
    const float numberX = left - scaleF(8);
    const float labelY = top + scaleF(37);
    if (rock_.mass > 0) {
        const std::wstring mass = formatNumber((int)rock_.mass);
        g.DrawString(mass.c_str(), -1, &valueFont, Gdiplus::PointF(numberX, top + scaleF(26)), &accentBrush);
        Gdiplus::RectF measured;
        g.MeasureString(mass.c_str(), -1, &valueFont, Gdiplus::PointF(0, 0), &measured);
        const float unitX = numberX + measured.Width;
        g.DrawString(tr(L"MASS"), -1, &pillFont, Gdiplus::PointF(unitX, labelY), &faintBrush);
        g.DrawString(tr(L"kg"), -1, &smallFont, Gdiplus::PointF(unitX, top + scaleF(54)), &dimBrush);
        Gdiplus::RectF unitW;
        g.MeasureString(tr(L"MASS"), -1, &pillFont, Gdiplus::PointF(0, 0), &unitW);
        // A heavy rock's six figures push the other three along, not into
        // it - and with the width of a gap between figures, so MASS reads
        // as the number's own label and not as a fourth figure
        figuresFrom = (std::max)(figuresFrom, unitX + unitW.Width + scaleF(28));
    } else {
        g.DrawString(L"—", -1, &valueFont, Gdiplus::PointF(numberX, top + scaleF(26)), &faintBrush);
        Gdiplus::RectF dashW;
        g.MeasureString(L"—", -1, &valueFont, Gdiplus::PointF(0, 0), &dashW);
        g.DrawString(tr(L"MASS"), -1, &pillFont, Gdiplus::PointF(numberX + dashW.Width, labelY), &faintBrush);
    }

    // ...and the ore it is, in the corner where the signature card puts its pill
    if (!rock_.ore.empty()) cornerPill(g, card, toW(rock_.ore), COL_TEXT);

    // The three figures that decide everything, across the bottom right.
    // With a gadget on the rock the figures shown are the ones the gadget
    // leaves: "81 → 41 %". The panel reads the bare rock, and a player who
    // has just stuck a Sabir on it wants to see what that did.
    // A figure the reader could not settle is shown as unread, not as a
    // number: "-1 %" and "0.00 SCU" looked like readings and were not.
    const RockStats shown = withGadget(rock_, fittedGadget_);
    struct Figure { const wchar_t* label; std::wstring value; bool warn; };
    wchar_t inst[48], res[48], vol[24];
    if (rock_.resistance < 0) {
        std::swprintf(res, 48, L"—");
    } else if (fittedGadget_ && fittedGadget_->resistance != 0 && rock_.resistance > 0) {
        std::swprintf(res, 48, L"%.0f → %.0f %%", rock_.resistance, shown.resistance);
    } else {
        std::swprintf(res, 48, L"%.0f %%", shown.resistance);
    }
    if (rock_.instability < 0) {
        std::swprintf(inst, 48, L"—");
    } else if (fittedGadget_ && fittedGadget_->instability != 0 && rock_.instability > 0) {
        std::swprintf(inst, 48, L"%.1f → %.1f", rock_.instability, shown.instability);
    } else {
        std::swprintf(inst, 48, L"%.2f", shown.instability);
    }
    if (rock_.scu > 0) {
        std::swprintf(vol, 24, L"%.2f", rock_.scu);
    } else {
        std::swprintf(vol, 24, L"—");
    }
    const Figure figures[] = {
        {tr(L"RESISTANCE"), res, shown.resistance >= RESISTANCE_HARD},
        {tr(L"INSTABILITY"), inst, shown.instability >= INSTABILITY_RISKY && shown.instability > 0},
        {tr(L"SCU"), vol, false},
    };
    float fx = figuresFrom;
    const float step = (std::min)(scaleF(94), (card.GetRight() - scaleF(64) - fx) / 2);
    for (const Figure& f : figures) {
        g.DrawString(f.label, -1, &pillFont, Gdiplus::PointF(fx, labelY), &faintBrush);
        Gdiplus::SolidBrush warnBrush(COL_YELLOW);
        g.DrawString(f.value.c_str(), -1, &figureFont, Gdiplus::PointF(fx - scaleF(1), top + scaleF(52)),
                     f.warn ? &warnBrush : &textBrush);
        fx += step;
    }

    // What it holds, under a rule: every part the panel lists, as figures
    // like the three above - the ore over its quality, its share of the rock
    // beside that. An ore that is looked for, on the list or on an order is
    // named in amber, and its figures beat red the way its match's row does;
    // where a recipe on the list asks for a least quality, the part that has
    // it is green - and beats - and the one that has not says what is asked.
    // The inert rest stands at the end, by its share alone.
    if (stripH > 0) {
        const float sy = top + scaleF(76);
        const float right = card.GetRight() - scaleF(12);
        Gdiplus::Pen rule(COL_BORDER, 1.0f);
        g.DrawLine(&rule, left, sy - scaleF(4), right, sy - scaleF(4));
        const std::vector<const RockPartRead*> parts = rockPartsInOrder(rockContents_);
        const RockPartRead* rest = nullptr;
        for (const RockPartRead& part : rockContents_.parts) {
            if (part.inert) rest = &part;
        }
        const float restW = rest ? scaleF(72) : 0.0f;
        const float partW = parts.empty() ? 0.0f : (std::min)(scaleF(150), (right - left - restW) / (float)parts.size());
        Gdiplus::StringFormat noWrap;
        noWrap.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        Gdiplus::SolidBrush greenBrush(COL_GREEN);
        Gdiplus::SolidBrush yellowBrush(COL_YELLOW);
        wchar_t text[48];
        // The quality and the share beside it are two sizes of two faces on
        // one line: both stand on one baseline, on a whole pixel. Set from
        // their tops - 14 and 16 down - the share would stand four pixels
        // under the quality. (17 down from the strip's top: the name over
        // them has room under it, as the labels above have.)
        const float figureAsc = fontAscent(figureFont), shareAsc = fontAscent(smallFont);
        const float base = std::round(sy + scaleF(17) + figureAsc);
        float px = left;
        for (const RockPartRead* part : parts) {
            std::wstring name = toW(part->ore);
            std::transform(name.begin(), name.end(), name.begin(), ::towupper);
            const bool wanted = wantedByCart(part->ore) || lookingForOre(part->ore) || wantedByOrder(part->ore);
            const int least = cartQuality(part->ore);
            g.DrawString(name.c_str(), -1, &pillFont, Gdiplus::RectF(px, sy + scaleF(2), partW, scaleF(14)), &noWrap,
                         wanted ? &accentBrush : &faintBrush);
            if (least > 0 && part->quality < least) {
                Gdiplus::RectF nameW;
                g.MeasureString(name.c_str(), -1, &pillFont, Gdiplus::PointF(0, 0), &nameW);
                printInto(text, 48, tr(L"Min %d"), least);
                g.DrawString(text, -1, &smallFont,
                             Gdiplus::RectF(px + nameW.Width, sy + scaleF(1), partW - nameW.Width, scaleF(14)), &noWrap,
                             &yellowBrush);
            }
            const std::wstring quality = std::to_wstring(part->quality);
            Gdiplus::RectF qualityW;
            g.MeasureString(quality.c_str(), -1, &figureFont, Gdiplus::PointF(0, 0), &qualityW);
            std::swprintf(text, 48, L"%.2f %%", part->percent);
            const bool beats = rockPartWanted(*part);
            if (beats) {
                // behind the two figures, not the name over them: the name
                // says which ore, the beat what of it is the thing
                Gdiplus::RectF shareW;
                g.MeasureString(text, -1, &smallFont, Gdiplus::PointF(0, 0), &shareW);
                const float wide = (std::min)(qualityW.Width + shareW.Width + scaleF(4), partW - scaleF(4));
                // (as much room over the numerals as under them, and clear
                // of the name above)
                drawWantedBeat(g, Gdiplus::RectF(px - scaleF(3), base - scaleF(11.5f), wide, scaleF(14.5f)),
                               scaleF(4));
            }
            // in the colour of its rarity (qualityColor); what a recipe on
            // the list asks for says the beat, and "min" beside the name
            Gdiplus::SolidBrush qualityBrush(qualityColor(part->quality));
            g.DrawString(quality.c_str(), -1, &figureFont, Gdiplus::PointF(px - scaleF(1), base - figureAsc),
                         &qualityBrush);
            // (a share on the beat is read against red: a step brighter)
            g.DrawString(text, -1, &smallFont, Gdiplus::PointF(px + qualityW.Width, base - shareAsc),
                         beats ? &textBrush : &dimBrush);
            // ...and under them what the share comes to: the figure bold and
            // white, its unit small and grey on it, as in the overlay
            const std::wstring amount = partScu(rock_.scu, part->percent);
            if (!amount.empty()) drawAmount(g, amount, amountFont, unitFont, px, base + scaleF(3), partW);
            px += partW;
        }
        // what a player on the UEX marketplace pays for the best part of
        // quality 900 or more
        if (const std::wstring market = rockMarketLine(); !market.empty()) {
            const float my = sy + (rock_.scu > 0 ? scaleF(57) : scaleF(43)) - scaleF(4);
            Gdiplus::StringFormat trim;
            trim.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            trim.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
            g.DrawString(market.c_str(), -1, &smallFont, Gdiplus::RectF(left, my, right - left, scaleF(14)), &trim,
                         &accentBrush);
        }
        if (rest) {
            const float rx = right - restW + scaleF(10);
            g.DrawString(tr(L"INERT"), -1, &pillFont, Gdiplus::PointF(rx, sy + scaleF(2)), &faintBrush);
            std::swprintf(text, 48, L"%.2f %%", rest->percent);
            g.DrawString(text, -1, &smallFont, Gdiplus::PointF(rx, base - shareAsc), &dimBrush);
            const std::wstring amount = partScu(rock_.scu, rest->percent);
            if (!amount.empty()) drawAmount(g, amount, amountFont, unitFont, rx, base + scaleF(3), restW);
        }
    }
}

// The verdict, the heads it was drawn from, and the laser power to set
int MinerGUI::drawRockOutput(Gdiplus::Graphics& g, int cw, int yPos) {
    rockHeadHits_.clear();
    Gdiplus::Font labelFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font headlineFont(&textFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font rowFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font smallFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font tagFont(&textFamily(), scaleF(Type::MICRO), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);

    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush greenBrush(COL_GREEN);
    Gdiplus::SolidBrush yellowBrush(COL_YELLOW);

    const float M = (float)scale(MARGIN);
    const float w = (float)cw - 2 * M;
    float y = (float)yPos;
    Gdiplus::StringFormat oneLine;
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    Gdiplus::StringFormat right;
    right.SetAlignment(Gdiplus::StringAlignmentFar);
    right.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

    const RockVerdict v = rockVerdict();

    // --- the answer -------------------------------------------------------
    g.DrawString(tr(L"BREAK ANALYSIS"), -1, &labelFont, Gdiplus::PointF(M, y), &faintBrush);
    y += scaleF(18);

    // The instruction and the note go on to more lines where they are longer
    // than the card is wide - broken where their parts meet first, at
    // Windows' widths ("...steady using Surge" over "One operator per laser
    // required", fitLines) - and the head the answer names on a line of its
    // own where it does not fit beside the headline
    const float textW = w - scaleF(28);
    Gdiplus::StringFormat wrapped;
    wrapped.SetTrimming(Gdiplus::StringTrimmingNone);
    const Fitted instructionFit = fitLines(g, v.instruction, rowFont, textW);
    const Fitted noteFit = fitLines(g, v.note, smallFont, textW);
    const auto linesOf = [](const Fitted& fitted) {
        return fitted.text.empty() ? 0 : 1 + (int)std::count(fitted.text.begin(), fitted.text.end(), L'\n');
    };
    float headW = 0, whoW = 0;
    {
        Gdiplus::RectF m;
        g.MeasureString(v.headline.c_str(), -1, &headlineFont, Gdiplus::PointF(0, 0), &m);
        headW = m.Width;
        if (!v.who.empty()) {
            g.MeasureString((L"\u00B7  " + v.who).c_str(), -1, &rowFont, Gdiplus::PointF(0, 0), &m);
            whoW = m.Width;
        }
    }
    const bool whoBelow = !v.who.empty() && headW + scaleF(4) + whoW > textW;
    const int instructionLines = (std::max)(1, linesOf(instructionFit));
    const int noteLines = linesOf(noteFit);
    const bool hasNote = noteLines > 0;
    const float boxH = scaleF(12) + scaleF(24) + (whoBelow ? scaleF(18) : 0.0f) + scaleF(18) * instructionLines +
                       scaleF(16) * noteLines + scaleF(8);
    Gdiplus::RectF box(M, y, w, boxH);
    fillRoundRect(g, box, scaleF(R_CARD), COL_CARD);
    cardLight(g, box, scaleF(R_CARD), scaleF(44));
    Gdiplus::Color tone = COL_TEXT_DIM;
    bool toned = true;
    switch (v.kind) {
        case RockVerdict::Solo: tone = v.good ? COL_GREEN : COL_YELLOW; break;
        case RockVerdict::SoloOverpowered: tone = COL_YELLOW; break;
        case RockVerdict::Crew: tone = COL_YELLOW; break;
        case RockVerdict::AllHeads: tone = COL_YELLOW; break;
        case RockVerdict::WontHold: tone = COL_RED; break;
        case RockVerdict::OutOfRange: tone = COL_RED; break;
        default: toned = false; break;
    }
    // The answer is the colour of the answer: the card washed in it, the
    // wash strongest where the headline is and fading down the card, and a
    // bar of it down the left edge, as the best match has. No answer yet,
    // no colour.
    cardEdge(g, box, scaleF(R_CARD));
    if (toned) {
        Gdiplus::LinearGradientBrush wash(Gdiplus::RectF(box.X, box.Y - 1, box.Width, box.Height + 2),
                                          tint(tone, 34), tint(tone, 6), Gdiplus::LinearGradientModeVertical);
        Gdiplus::GraphicsPath path;
        addRoundRect(path, box, scaleF(R_CARD));
        g.FillPath(&wash, &path);
        edgeBar(g, box, scaleF(R_CARD), scaleF(3), tone);
    }
    Gdiplus::SolidBrush toneBrush(tone);

    const float inset = M + scaleF(14);
    float ty = y + scaleF(12);
    g.DrawString(v.headline.c_str(), -1, &headlineFont, Gdiplus::PointF(inset, ty), &toneBrush);
    if (!v.who.empty() && !whoBelow) {
        // on the headline's baseline
        g.DrawString((L"·  " + v.who).c_str(), -1, &rowFont,
                     Gdiplus::RectF(inset + headW + scaleF(4), ty + fontAscent(headlineFont) - fontAscent(rowFont),
                                    (std::max)(scaleF(40), w - headW - scaleF(36)), scaleF(18)),
                     &oneLine, &textBrush);
    }
    ty += scaleF(24);
    if (whoBelow) {
        g.DrawString(v.who.c_str(), -1, &rowFont, Gdiplus::RectF(inset, ty, textW, scaleF(18)), &oneLine, &textBrush);
        ty += scaleF(18);
    }
    g.DrawString(instructionFit.text.c_str(), -1, &rowFont,
                 Gdiplus::RectF(inset, ty, textW, scaleF(18) * instructionLines), &wrapped,
                 v.kind == RockVerdict::WontHold ? &yellowBrush : &textBrush);
    ty += scaleF(18) * instructionLines;
    if (hasNote) {
        g.DrawString(noteFit.text.c_str(), -1, &smallFont, Gdiplus::RectF(inset, ty, textW, scaleF(16) * noteLines),
                     &wrapped, &faintBrush);
        ty += scaleF(16) * noteLines;
    }
    y += boxH + scaleF(14);

    if (v.kind == RockVerdict::NoLoadout || v.kind == RockVerdict::Unread) return (int)y;

    // --- what would, when nothing on board does ---------------------------
    if (v.kind == RockVerdict::WontHold) y = (float)drawHeadSuggestion(g, M, w, y);

    // --- the heads --------------------------------------------------------
    // A MOLE's rows are switches - the heads fire together and the figures
    // are their sum - and each row says what its own head would need on its
    // own. One per row, so there is room for what is on it.
    const bool several = heads_.size() > 1;
    std::vector<const MiningLoadout*> rows;
    for (const MiningLoadout& h : heads_) rows.push_back(&h);
    if (rows.empty()) rows.push_back(&loadout_);
    g.DrawString(several ? tr(L"LASER HEADS") : tr(L"LASER HEAD"), -1, &labelFont, Gdiplus::PointF(M, y), &faintBrush);
    g.DrawString(several ? tr(L"Solo requirement per laser  ·  Click to switch a head on or off")
                         : tr(L"Power required to hold charge steady"),
                 -1, &smallFont, Gdiplus::RectF(M, y - scaleF(1), w, scaleF(14)), &right, &faintBrush);
    y += scaleF(18);

    const int safest = several ? safestSingleHead() : -1;
    const float rowH = scaleF(26);
    for (size_t i = 0; i < rows.size(); i++) {
        const MiningLoadout& fit = *rows[i];
        const bool lit = !several ? fit.laser != nullptr : (i < firing_.size() && firing_[i] && fit.laser);
        const bool safe = several && (int)i == safest;
        const std::wstring place = several ? headPlace((int)i) : L"";
        const float dotD = scaleF(7);
        // where the head's name starts: after the switch and the place
        const float tx = M + scaleF(12) + (place.empty() ? 0.0f : dotD + scaleF(9) + scaleF(52));
        HeadState state;
        if (several) {
            state = headState((int)i);
        } else if (v.kind == RockVerdict::Solo || v.kind == RockVerdict::SoloOverpowered) {
            state.words = powerWords(v.hold, 0.0f);
            state.standing = v.kind == RockVerdict::Solo && v.good ? 2 : 1;
        } else if (v.kind == RockVerdict::WontHold) {
            const ThrottleAdvice one = throttleFor(rock_.mass, loadout_.laser, firingOutput().atRange,
                                                   modelOf(rock_).decayPerMass);
            wchar_t needsText[48];
            printInto(needsText, 48, tr(L"Requires %.0f %%"), one.toHold);
            state.words = one.toHold > 0 ? needsText : L"—";
        } else {
            state.words = L"—";
        }
        float tagW = 0;
        if (safe) {
            Gdiplus::RectF measured;
            g.MeasureString(tr(L"SAFE CHOICE"), -1, &tagFont, Gdiplus::PointF(0, 0), &measured);
            tagW = measured.Width + scaleF(14);
        }
        const std::wstring words = fit.laser ? fitWords(fit, true) : tr(L"HEAD ") + std::to_wstring(i + 1) + tr(L" - Empty");
        // The state at the right of the row, beside the name where both fit;
        // where not, broken where its parts meet onto lines under its first,
        // and the row grows by them
        const float stateRight = M + w - scaleF(12);
        const float stateRoom = (std::max)(widestPart(g, state.words, smallFont),
                                           stateRight - tx - lineWidth(g, words, rowFont) - tagW - scaleF(10));
        const Fitted stateLines = fitLines(g, state.words, smallFont, stateRoom);
        const float rowHere = rowH + stateLines.more;
        Gdiplus::RectF tab(M, y, w, rowHere);
        const bool hot = several && isHot(hoverMain_, tab);
        // A head that fires is a raised row, one switched off lies flat in
        // the page; the safe one is washed in green on top of either, a bar
        // of it down its edge as the best match has
        fillRoundRect(g, tab, scaleF(R_CONTROL), lit ? (hot ? COL_HOVER : COL_CARD_HI) : (hot ? COL_CARD_HI : COL_CARD));
        if (safe) markedSurface(g, tab, scaleF(R_CONTROL), scaleF(1.0f), COL_GREEN);

        if (!place.empty()) {
            // The switch itself: a lit amber dot while the head fires, an
            // empty ring once it is off - centred on the caps of the place
            // beside it rather than on the row, which sits a hair higher
            const float d = dotD;
            const float dx = M + scaleF(12);
            const Gdiplus::RectF dot(dx, y + scaleF(14.5f) - d / 2, d, d);
            if (lit) {
                Gdiplus::SolidBrush halo(tint(COL_ACCENT, 50));
                g.FillEllipse(&halo, dot.X - scaleF(2), dot.Y - scaleF(2), d + scaleF(4), d + scaleF(4));
                Gdiplus::SolidBrush on(COL_ACCENT);
                g.FillEllipse(&on, dot);
            } else {
                Gdiplus::Pen off(COL_TEXT_FAINT, 1.0f);
                g.DrawEllipse(&off, dot);
            }
            Gdiplus::SolidBrush placeBrush(lit ? COL_TEXT : COL_TEXT_FAINT);
            g.DrawString(place.c_str(), -1, &labelFont, Gdiplus::PointF(dx + d + scaleF(9), y + scaleF(7)), &placeBrush);
        }
        const float wordsX = stateRight - stateLines.width;
        const float nameW = (std::max)(scaleF(40), wordsX - tagW - scaleF(10) - tx);
        g.DrawString(words.c_str(), -1, &rowFont, Gdiplus::RectF(tx, y + scaleF(5), nameW, scaleF(18)), &oneLine,
                     lit ? &textBrush : &faintBrush);
        if (safe) {
            Gdiplus::RectF pill(wordsX - tagW - scaleF(6), y + scaleF(5), tagW, scaleF(16));
            fillRoundRect(g, pill, scaleF(8), tint(COL_GREEN, 44));
            Gdiplus::StringFormat centred;
            centred.SetAlignment(Gdiplus::StringAlignmentCenter);
            centred.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            g.DrawString(tr(L"SAFE CHOICE"), -1, &tagFont, pill, &centred, &greenBrush);
        }
        Gdiplus::SolidBrush stateBrush(!lit ? COL_TEXT_FAINT
                                            : state.standing == 2 ? COL_GREEN
                                            : state.standing == 1 ? COL_YELLOW
                                                                  : COL_TEXT_DIM);
        if (stateLines.more > 0) {
            // right-aligned in the room it was broken for
            Gdiplus::StringFormat lines;
            lines.SetAlignment(Gdiplus::StringAlignmentFar);
            lines.SetTrimming(Gdiplus::StringTrimmingNone);
            g.DrawString(stateLines.text.c_str(), -1, &smallFont,
                         Gdiplus::RectF(stateRight - stateRoom, y + scaleF(7), stateRoom, scaleF(16) + stateLines.more),
                         &lines, &stateBrush);
        } else {
            g.DrawString(state.words.c_str(), -1, &smallFont, Gdiplus::PointF(wordsX, y + scaleF(7)), &stateBrush);
        }

        if (several) rockHeadHits_.push_back({tab, (int)i});
        y += rowHere + scaleF(4);
    }

    // The balance under the rows: what reaches the rock at this distance,
    // what its resistance holds back, and what it gives back - in a turret,
    // the player's own head's, which is the one fired from there
    if (v.kind != RockVerdict::HeadsOff && rock_.mass > 0) {
        const int own = ownHead();
        const LaserOutput out = own >= 0 ? onRock(own) : firingOutput();
        const float needs = rock_.mass * modelOf(rock_).decayPerMass;
        wchar_t part[192];
        printInto(part, 192, tr(L"Effective power %s  ·  Required power %s"), formatNumber((int)out.atRange).c_str(),
                      formatNumber((int)needs).c_str());
        std::wstring line = part;
        const float before = out.fracture * out.falloff;
        const float held = before > 0 ? 1.0f - out.atRange / before : 0.0f;
        if (held >= 0.01f) {
            printInto(part, 192, tr(L"  ·  Resistance %.0f %% reduces power by %.0f %%"), rockResistanceForBreak(),
                          held * 100.0f);
            line += part;
        }
        // on as many lines as it takes, broken where its parts meet
        const Fitted balance = fitLines(g, line, smallFont, w);
        Gdiplus::StringFormat lines;
        lines.SetTrimming(Gdiplus::StringTrimmingNone);
        g.DrawString(balance.text.c_str(), -1, &smallFont,
                     Gdiplus::RectF(M, y + scaleF(2), w, scaleF(16) + balance.more), &lines, &faintBrush);
        y += scaleF(18) + balance.more;
        // The distance is only said when it is known: it is read off the
        // marker under the rock, not the panel
        if (rock_.distance > 0) {
            float fullRange = 0, zeroRange = 0;
            for (size_t i = 0; i < heads_.size(); i++) {
                if (own >= 0 && (int)i != own) continue;
                if (own < 0 && (i >= firing_.size() || !firing_[i])) continue;
                if (!heads_[i].laser) continue;
                if (fullRange == 0 || heads_[i].laser->fullRange < fullRange) fullRange = heads_[i].laser->fullRange;
                zeroRange = (std::max)(zeroRange, heads_[i].laser->zeroRange);
            }
            if (fullRange == 0 && loadout_.laser) {
                fullRange = loadout_.laser->fullRange;
                zeroRange = loadout_.laser->zeroRange;
            }
            if (out.falloff >= 0.999f) {
                printInto(part, 192, tr(L"Deposit at %.1f m - Full power out to %.0f m"), rock_.distance, fullRange);
            } else if (out.falloff <= 0.0f) {
                printInto(part, 192, tr(L"Deposit at %.1f m - Out of range, maximum %.0f m"), rock_.distance,
                              zeroRange);
            } else {
                printInto(part, 192, tr(L"Deposit at %.1f m - %.0f %% of %s laser output effective, full power inside %.0f m"),
                              rock_.distance, out.falloff * 100.0f, formatNumber((int)out.fracture).c_str(), fullRange);
            }
            g.DrawString(part, -1, &smallFont, Gdiplus::RectF(M, y + scaleF(2), w, scaleF(16)), &oneLine,
                         out.falloff >= 0.999f ? &faintBrush : &yellowBrush);
            y += scaleF(18);
        }
    }
    return (int)(y + scaleF(8));
}

// When what is on the ship will not hold the rock: the head that would, off
// the shop shelf - stock if stock is enough, with the passive modules it has
// room for if those are, with active ones only if nothing else holds it, and
// then for as long as they run - or the plain word that nothing that fits
// this ship does. On a Golem the Pitman it came with is one of them.
MinerGUI::Suggestion MinerGUI::headSuggestion() const {
    Suggestion s;
    if (rock_.mass <= 0 || !loadout_.laser) return s;

    // the rock as it stands, gadget and all, by its own resistance
    RockStats own = rock_;
    own.resistance = rockResistanceForBreak();
    const float needs = own.mass * modelOf(own).decayPerMass;
    wchar_t text[192];

    const int8_t size = ship_ ? ship_->size : loadout_.laser->size;
    // the heads on board, for a crafted one among them: the same head with
    // other modules is an answer too
    std::vector<MiningLoadout> aboard = heads_;
    aboard.push_back(loadout_);
    const std::vector<LaserSuggestion> picks = suggestLasers(own, size, ship_, aboard);
    const LaserSuggestion* best = nullptr;
    for (const LaserSuggestion& p : picks) {
        if (!p.laser || (ship_ && !laserFits(*p.laser, *ship_))) continue;
        if (p.breaks) {
            best = &p;
            break;
        }
    }
    if (best) {
        MiningLoadout fit;
        fit.laser = best->laser;
        fit.modules = best->modules;
        fit.craftedPower = best->crafted;
        s.line = fitWords(fit, true);
        const std::wstring lasts = shownW(whileRuns(best->modules));
        if (!lasts.empty()) {
            printInto(text, 192, tr(L"%.0f %% laser power will hold charge steady%ls"), best->throttle, lasts.c_str());
        } else {
            printInto(text, 192, tr(L"%.0f %% laser power will hold charge steady, more power will raise it%s"),
                          best->throttle, best->stock ? tr(L"  ·  No modules required") : L"");
        }
        s.note = text;
        s.good = true;
        return s;
    }
    s.line = tr(L"NO COMPATIBLE LASER CAN BREAK DEPOSIT SOLO");
    // ...but several of the strongest might, on a ship with the heads: on
    // passive modules where those are enough between them, as above. Then
    // the heads and their modules are the card's line, as one head's are,
    // and how they hold it the note under it. Heads off the shelf only: a
    // crafted head is one of a kind.
    const LaserSuggestion* strongest = nullptr;
    const LaserSuggestion* steadiest = nullptr;  // the strongest on passive modules alone
    for (const LaserSuggestion& p : picks) {
        if (!p.laser || p.crafted != 0.0f || (ship_ && !laserFits(*p.laser, *ship_))) continue;
        if (p.power > 0 && (!strongest || p.power > strongest->power)) strongest = &p;
        if (p.passivePower > 0 && (!steadiest || p.passivePower > steadiest->passivePower)) steadiest = &p;
    }
    const int arms = ship_ ? ship_->heads : 1;
    if (steadiest && arms > 1 && needs / (steadiest->passivePower * arms) <= 1.0f) {
        s.line = std::to_wstring(arms) + L" × " + laserShortName(*steadiest->laser) + moduleWords(steadiest->passive);
        printInto(text, 192, tr(L"Required working together, at approximately %.0f %% each"),
                      needs / (steadiest->passivePower * arms) * 100.0f);
        s.note = text;
        s.together = true;
    } else if (strongest && arms > 1 && needs / (strongest->power * arms) <= 1.0f) {
        s.line = std::to_wstring(arms) + L" × " + laserShortName(*strongest->laser) + moduleWords(strongest->modules);
        printInto(text, 192, tr(L"Required working together, at approximately %.0f %% each%ls"),
                      needs / (strongest->power * arms) * 100.0f, shownW(whileRuns(strongest->modules)).c_str());
        s.note = text;
        s.together = true;
    } else if (arms > 1) {
        s.note = tr(L"Combining the full power of all available lasers on the ship would not break deposit");
    } else {
        s.note = tr(L"Ship with more laser heads is required");
    }
    return s;
}

int MinerGUI::drawHeadSuggestion(Gdiplus::Graphics& g, float x, float w, float y) {
    const Suggestion s = headSuggestion();
    if (s.line.empty()) return (int)y;
    Gdiplus::Font labelFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font rowFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font smallFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush greenBrush(COL_GREEN);
    Gdiplus::SolidBrush yellowBrush(COL_YELLOW);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::StringFormat oneLine;
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);

    g.DrawString(s.good ? tr(L"RECOMMENDED LOADOUT") : tr(L"ALTERNATIVE LOADOUT"), -1, &labelFont, Gdiplus::PointF(x, y),
                 &faintBrush);
    y += scaleF(18);
    // On a card of its own, like the answer above it and the gadget below -
    // a tight one: this is the state with the most to say, and the gadget
    // buttons at the bottom of it must still clear the footer
    const Gdiplus::RectF box(x, y, w, scaleF(44));
    fillRoundRect(g, box, scaleF(R_CARD), COL_CARD);
    cardLight(g, box, scaleF(R_CARD), scaleF(44));
    cardEdge(g, box, scaleF(R_CARD));
    const float inset = x + scaleF(14);
    g.DrawString(s.line.c_str(), -1, &rowFont, Gdiplus::RectF(inset, y + scaleF(7), w - scaleF(28), scaleF(18)),
                 &oneLine, s.good ? &greenBrush : &yellowBrush);
    g.DrawString(s.note.c_str(), -1, &smallFont, Gdiplus::RectF(inset, y + scaleF(25), w - scaleF(28), scaleF(16)),
                 &oneLine, &dimBrush);
    return (int)(y + box.Height + scaleF(10));
}

// The gadget: what the one on the rock did, or which one is needed, would
// help, or is worth having for another reason. One gadget goes on a rock -
// the game warns that more "can result in a catastrophic explosion" - so
// this names exactly one, and says plainly when none is the answer.
MinerGUI::GadgetWords MinerGUI::gadgetWords() const {
    GadgetWords out;
    out.tone = COL_TEXT_DIM;
    wchar_t text[192];
    if (!loadout_.laser) return out;
    if (fittedGadget_) {
        out.gadget = fittedGadget_;
        const bool placed = placed_.gadget == fittedGadget_ && placed_.onView;
        out.advice = placed ? GadgetWords::Applied : GadgetWords::IfApplied;
        out.tag = placed ? tr(L"APPLIED") : tr(L"IF APPLIED");
        out.tone = COL_ACCENT;
        const RockStats after = withGadget(rock_, fittedGadget_);
        std::wstring did;
        const auto add = [&](const std::wstring& part) { did += (did.empty() ? L"" : L"  ·  ") + part; };
        if (fittedGadget_->resistance != 0 && rock_.resistance > 0) {
            printInto(text, 192, tr(L"Resistance %.0f → %.0f %%"), rock_.resistance, after.resistance);
            add(text);
        }
        if (fittedGadget_->instability != 0 && rock_.instability > 0) {
            printInto(text, 192, tr(L"Instability %.1f → %.1f"), rock_.instability, after.instability);
            add(text);
        }
        if (fittedGadget_->window != 0) {
            printInto(text, 192, tr(L"Charge window %+.0f %%"), fittedGadget_->window);
            add(text);
        }
        if (fittedGadget_->cluster != 0) {
            printInto(text, 192, tr(L"Useful ore clustering %+.0f %%"), fittedGadget_->cluster);
            add(text);
        }
        out.line = did.empty() ? tr(L"No effect on what this rock requires") : did;
        out.note = placed ? tr(L"Placed in game - Cleared when picked up again")
                          : tr(L"One per deposit - Click it below to remove");
        return out;
    }

    BreakBalance balance;
    balance.needs = rock_.mass * modelOf(rock_).decayPerMass;
    balance.ownResistance = rockOwnResistanceBare();
    balance.powerThrough = [this](float own) { return powerThroughSolo(own); };
    // the range is the head's the rock view speaks to, not the card's
    const int solo = soloHead();
    const MiningLoadout& fit = solo >= 0 ? heads_[solo] : loadout_;
    const GadgetAdvice advice = advise(rock_, fit, firingCount() > 0 && rock_.mass > 0 ? &balance : nullptr);
    out.gadget = advice.gadget;
    if (!advice.gadget) {
        // (the line says it, in capitals: no pill beside it)
        out.line = shownW(advice.because);
        return out;
    }
    const RockStats after = withGadget(rock_, advice.gadget);
    if (advice.reason == MiningGoal::Breakable && advice.holdWith > 0) {
        const float own = rockOwnResistanceBare();
        printInto(text, 192, tr(L"Resistance %.0f → %.0f %%"), own,
                      (std::max)(0.0f, own * (1.0f + advice.gadget->resistance / 100.0f)));
        out.line = text;
        if (advice.needed) {
            out.advice = GadgetWords::Required;
            out.tag = tr(L"REQUIRED");
            out.tone = COL_ACCENT;
            printInto(text, 192, tr(L"Without it charge cannot be held steady - With it %.0f %% laser power will hold charge steady"),
                          advice.holdWith);
        } else {
            out.advice = GadgetWords::Recommended;
            out.tag = tr(L"RECOMMENDED");
            out.tone = COL_GREEN;
            printInto(text, 192, tr(L"Not required - Laser power %.0f → %.0f %%, more reserve to raise charge"),
                          advice.holdWithout, advice.holdWith);
        }
        out.note = text;
        return out;
    }
    // not about breaking: the one thing this rock is short of
    out.advice = GadgetWords::Optional;
    out.tag = tr(L"OPTIONAL");
    switch (advice.reason) {
        case MiningGoal::Safe:
            printInto(text, 192, tr(L"Instability %.1f → %.1f"), rock_.instability, after.instability);
            out.line = text;
            out.note = tr(L"Deposit unstable - Largest instability reduction");
            break;
        case MiningGoal::Easier:
            printInto(text, 192, tr(L"Optimal charge window %+.0f %%"), advice.gadget->window);
            out.line = text;
            out.note = tr(L"Narrow charge window on this laser - Largest window increase");
            break;
        case MiningGoal::Faster:
            printInto(text, 192, tr(L"Optimal charge rate %.0f %% faster"), std::fabs(advice.gadget->rate));
            out.line = text;
            out.note = tr(L"No deposit issues - Fastest charge rate");
            break;
        default:
            printInto(text, 192, tr(L"Useful ore clustering %+.0f %%"), advice.gadget->cluster);
            out.line = text;
            out.note = tr(L"Breakable as is - Best ore clustering on fracture");
            break;
    }
    return out;
}

int MinerGUI::drawRockAdvice(Gdiplus::Graphics& g, int cw, int yPos) {
    Gdiplus::Font labelFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font nameFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font rowFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font smallFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font tagFont(&textFamily(), scaleF(Type::MICRO), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);

    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);

    const float M = (float)scale(MARGIN);
    const float w = (float)cw - 2 * M;
    float y = (float)yPos;

    if (!loadout_.laser) return (int)y;
    Gdiplus::StringFormat right;
    right.SetAlignment(Gdiplus::StringAlignmentFar);

    g.DrawString(tr(L"GADGET"), -1, &labelFont, Gdiplus::PointF(M, y), &faintBrush);
    g.DrawString(tr(L"One per deposit  ·  Click to apply, click again to remove"), -1, &smallFont,
                 Gdiplus::RectF(M, y - scaleF(1), w, scaleF(14)), &right, &faintBrush);
    y += scaleF(18);

    const GadgetWords words = gadgetWords();
    const float inset = M + scaleF(14);
    float tagW = 0;
    if (!words.tag.empty()) {
        Gdiplus::RectF measured;
        g.MeasureString(words.tag.c_str(), -1, &tagFont, Gdiplus::PointF(0, 0), &measured);
        tagW = measured.Width + scaleF(14);
    }
    const float tx = tagW > 0 ? inset + tagW + scaleF(10) : inset;
    // With no gadget to name, the card says one thing, and is only as tall
    // as it takes to say it. With one, its line and the note under it go on
    // to more lines where they are longer than the card is wide - the line
    // broken where its parts meet, the note where its two halves do
    float boxH = scaleF(64);
    const float wordsW = w - scaleF(28);
    Fitted gadgetLine, gadgetNote;
    if (!words.gadget) {
        Gdiplus::RectF said;
        g.MeasureString(words.line.c_str(), -1, &rowFont,
                        Gdiplus::RectF(0, 0, w - (tx - M) - scaleF(14), scaleF(48)), &said);
        boxH = (std::min)(scaleF(64), (std::max)(scaleF(38), said.Height + scaleF(21)));
    } else {
        gadgetLine = fitLines(g, words.line, rowFont, wordsW);
        gadgetNote = fitLines(g, words.note, smallFont, wordsW, L" - ");
        boxH += gadgetLine.more + gadgetNote.more;
    }
    Gdiplus::RectF box(M, y, w, boxH);
    fillRoundRect(g, box, scaleF(R_CARD), COL_CARD);
    cardLight(g, box, scaleF(R_CARD), scaleF(44));
    cardEdge(g, box, scaleF(R_CARD));
    // A gadget on the rock gets the chosen one's amber down its edge and no
    // more: the pill, the amber name and the Selected button below already
    // say which one
    if (fittedGadget_) edgeBar(g, box, scaleF(R_CARD), scaleF(3), COL_ACCENT);
    if (tagW > 0) {
        Gdiplus::RectF pill(inset, y + scaleF(11), tagW, scaleF(16));
        fillRoundRect(g, pill, scaleF(8), tint(words.tone, 40));
        Gdiplus::SolidBrush toneBrush(words.tone);
        Gdiplus::StringFormat centred;
        centred.SetAlignment(Gdiplus::StringAlignmentCenter);
        centred.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        g.DrawString(words.tag.c_str(), -1, &tagFont, pill, &centred, &toneBrush);
    }
    if (words.gadget) {
        g.DrawString(toW(words.gadget->name).c_str(), -1, &nameFont, Gdiplus::PointF(tx, y + scaleF(9)),
                     fittedGadget_ ? &accentBrush : &textBrush);
        Gdiplus::StringFormat lines;
        lines.SetTrimming(Gdiplus::StringTrimmingNone);
        g.DrawString(gadgetLine.text.c_str(), -1, &rowFont,
                     Gdiplus::RectF(inset, y + scaleF(30), wordsW, scaleF(16) + gadgetLine.more), &lines, &dimBrush);
        g.DrawString(gadgetNote.text.c_str(), -1, &smallFont,
                     Gdiplus::RectF(inset, y + scaleF(45) + gadgetLine.more, wordsW, scaleF(16) + gadgetNote.more),
                     &lines, &faintBrush);
    } else {
        // no gadget helps: say what does
        Gdiplus::StringFormat wrap;
        g.DrawString(words.line.c_str(), -1, &rowFont,
                     Gdiplus::RectF(tx, y + scaleF(11), w - (tx - M) - scaleF(14), scaleF(48)), &wrap, &dimBrush);
    }
    y += boxH + scaleF(10);

    // ...and the six, to pick from. The gadget goes on the ROCK, so the rock
    // view is where it is set. Each is a button: the one on the rock is the
    // chosen one, the one the card above names carries a ring in the card's
    // colour, the rest are plain - in the regular face, so a pick of one in
    // six does not outweigh the answer it serves, or pass for the window's
    // own buttons at the top.
    rockGadgetHits_.clear();
    Gdiplus::Font chipFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    const float colW = (w - scaleF(16)) / 3;
    float gx = M;
    for (int i = 0; i < MINING_GADGET_COUNT; i++) {
        const MiningGadget& gd = MINING_GADGETS[i];
        Gdiplus::RectF row(gx, y, colW, scaleF(24));
        const bool fitted = (fittedGadget_ == &gd);
        const bool urged = !fittedGadget_ && (words.gadget == &gd);
        drawButton(g, row, toW(gd.name).c_str(), chipFont, fitted ? ButtonKind::Selected : ButtonKind::Secondary,
                   isHot(hoverMain_, row), scaleF(R_CONTROL));
        if (urged) strokeRoundRect(g, row, scaleF(R_CONTROL), tint(words.tone, 190));
        rockGadgetHits_.push_back({row, i});
        if ((i + 1) % 3 == 0) {
            gx = M;
            y += scaleF(30);
        } else {
            gx += colW + scaleF(8);
        }
    }
    if (MINING_GADGET_COUNT % 3 != 0) y += scaleF(30);
    return (int)(y + scaleF(6));
}

}  // namespace SCMiner
