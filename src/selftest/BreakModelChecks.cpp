// The self-test of the break model: where to stand, the rocks the model was measured
// against, what to reach for, gadgets.
#include "SelfTestSupport.h"

namespace {

// A head as the rocks below were measured with it: its laser, crafted bonus
// and modules, by id (checkBreakModel has looked every id up first)
SCMiner::MiningLoadout fitOf(const char* laserId, float crafted, std::initializer_list<const char*> moduleIds) {
    SCMiner::MiningLoadout fit;
    fit.laser = SCMiner::laserById(laserId);
    fit.craftedPower = crafted;
    for (const char* id : moduleIds) fit.modules.push_back(SCMiner::moduleById(id));
    return fit;
}

// a figure in a label, rounded to whole units
std::string whole(double v) { return std::to_string((int)std::lround(v)); }

}  // namespace

namespace selftest_detail {

void checkBreakModel(bool& allPassed) {
    // the heads, modules and gadget the model was measured with
    const std::string missing =
        notInTables({"thcn_helix_s1", "thcn_helix_s2", "shin_hofstede_s2", "grin_arbor_s2", "passive_focus_mk3",
                     "passive_rieger_mk3", "passive_fltr_mk3", "passive_deluge", "active_surge", "active_stampede",
                     "active_brandt", "active_rime", "shin_sabir"});
    if (!missing.empty()) {
        allPassed &= check(false, "Break model: the heads, modules and gadget it was measured with are in the tables "
                                  "(missing: " + missing + ")");
        return;
    }
    // Too strong up close: where to stand. A Helix I (minimum 20 %, full
    // power to 15 m, none from 45 m) on a rock that needs 5 % of it holds at
    // 42 m, where it puts out a tenth of its power, at 50 %; one that needs
    // 30 % is not too strong at all.
    {
        const SCMiner::MiningLaser* helix = SCMiner::laserById("thcn_helix_s1");
        const auto said = [](const SCMiner::DistanceAdvice& a) {
            return whole(a.metres) + " m at " + whole(a.throttle) + " %";
        };
        const SCMiner::DistanceAdvice back = SCMiner::distanceFor(*helix, 0.05f);
        allPassed &= check(back.backOff && !back.tooLittle && back.metres == 42.0f &&
                               std::abs(back.throttle - 50.0f) < 0.1f,
                           "a rock needing 5 % of a Helix I: back off to " + said(back));
        allPassed &= check(!SCMiner::distanceFor(*helix, 0.30f).backOff,
                           "...and one needing 30 % needs no distance");
        // 51 kg of quartz on Nyx I, 23 December 2026: 74 W, 1.6 % of a Helix I with Focus III and Rieger-C3
        const SCMiner::DistanceAdvice quartz = SCMiner::distanceFor(*helix, 51 * SCMiner::ROCKS_V5.decayPerMass / 4631);
        allPassed &= check(!quartz.tooLittle && quartz.metres == 43.0f && std::abs(quartz.throttle - 23.95f) < 0.1f,
                           "...one needing 1.6 %: " + said(quartz));
        // ...and as little as the 356 kg of ice below needed, which stood at 43.4 m
        const SCMiner::DistanceAdvice ice = SCMiner::distanceFor(*helix, 0.0117f);
        allPassed &= check(!ice.tooLittle && ice.metres == 44.0f,
                           "...one needing 1.2 %, as a rock that was held: " + said(ice));
        const SCMiner::MiningLaser* pitman = SCMiner::laserById("drak_golem_s1");
        allPassed &= check(SCMiner::distanceFor(*helix, 0.01f).tooLittle && pitman &&
                               SCMiner::distanceFor(*pitman, 0.02f).tooLittle,
                           "...and one needing 1 %, or 2 % of the Golem's Pitman, is past what a distance can help");
        // Every laser: the lighter the rock the further out, and the power given is what it takes at those metres
        std::string wrong;
        for (int l = 0; l < SCMiner::MINING_LASER_COUNT; l++) {
            const SCMiner::MiningLaser& laser = SCMiner::MINING_LASERS[l];
            float last = 0;
            for (float share = laser.throttleMin - 0.001f; share > 0.001f; share -= 0.001f) {
                const SCMiner::DistanceAdvice a = SCMiner::distanceFor(laser, share);
                if (a.tooLittle) break;
                const float there = SCMiner::rangeFalloff(laser, a.metres) * a.throttle / 100.0f;
                if (a.metres < last || std::abs(there - share) > 0.0001f || a.throttle < laser.throttleMin * 100.0f) {
                    wrong += std::string(" ") + laser.name + " " + said(a);
                }
                last = a.metres;
            }
        }
        allPassed &= check(wrong.empty(), "for every laser a lighter rock is held no nearer, and the laser power said "
                                          "is what it takes at those metres" + wrong);
        allPassed &= check(std::abs(SCMiner::rangeFalloff(*helix, SCMiner::distanceForFalloff(*helix, 0.37f)) - 0.37f) < 0.001f,
                           "distanceForFalloff undoes rangeFalloff");
    }

    // The rocks this model has been measured against.
    //
    // The tolerances are what the file's 0.2 costs against readings taken
    // off a moving bar: two to three points, and six on the one read as
    // "about 45 %". They are not slack for its own sake - they are the
    // size of the term that is still missing, which resistanceCurveFactor
    // is the named candidate for. Tightening them would mean fitting the
    // constant to the readings again.
    //
    // Both read off the charge bar standing still, which is where the
    // beam is putting in exactly what the rock takes back. They disagree
    // by six per cent, which is inside how well a moving bar can be read,
    // so the constant sits between them - see BREAK_DECAY_PER_MASS.
    {
        // 6,939 kg: Helix I, Focus III and Rieger-C3, stock. Still at
        // 28-29 %, climbing at 30 %.
        const SCMiner::MiningLoadout helixOne = fitOf("thcn_helix_s1", 0.0f, {"passive_focus_mk3", "passive_rieger_mk3"});
        const float onePower = SCMiner::outputOf(helixOne, 0).atRange;
        allPassed &= check(std::abs(onePower - 4631.0f) < 2.0f,
                           "the Helix I fit reads 4,631 fracture power, as the HUD shows");
        const SCMiner::ThrottleAdvice small =
            SCMiner::throttleFor(6939.0f, helixOne.laser, onePower);
        allPassed &= check(std::abs(small.toHold - 28.5f) <= 3.0f,
                           "the 6,939 kg rock stands still at 28-29 % (model says " +
                               whole(small.toHold) + " %)");

        // ...and two more on the same head, which is what makes the three
        // of them comparable at all
        //
        // Through the resistance they were read at, and one-sided on
        // purpose. The formula asks more than held these two (see
        // resistanceLetsThrough); what must never happen is the other
        // way, a throttle below what the rock took. The white reading is
        // assumed, which is the stricter test: it gives the lower figure.
        const float helixOneRes = SCMiner::outputOf(helixOne, 0).resistance;
        const SCMiner::ThrottleAdvice mid = SCMiner::throttleFor(
            12560.0f, helixOne.laser,
            onePower * SCMiner::resistanceLetsThrough(17.0f, helixOneRes));
        allPassed &= check(mid.toHold >= 55.5f - 3.0f,
                           "the 12,560 kg rock at 17 % held at 55-56 %, and the model asks "
                           "no less (says " +
                               whole(mid.toHold) + " %)");
        const SCMiner::ThrottleAdvice mid2 = SCMiner::throttleFor(
            13628.0f, helixOne.laser,
            onePower * SCMiner::resistanceLetsThrough(13.0f, helixOneRes));
        allPassed &= check(mid2.toHold >= 57.0f - 3.0f,
                           "the 13,628 kg rock at 13 % held at 57 %, and the model asks "
                           "no less (says " +
                               whole(mid2.toHold) + " %)");

        // On the same head, rocks read in green while it fired: frame by
        // frame, the charge bar falls at the first throttle and climbs at
        // the second, so the rock holds in between. The straight 1 - R x M
        // says 107 % of the first - impossible - yet that rock broke.
        struct Held { float mass, green, falls, climbs; const char* what; };
        for (const Held& rock : {Held{13147.0f, 47.0f, 95.4f, 100.0f, "13,147 kg of quantainium at 47 %"},
                                 Held{19930.0f, 12.0f, 92.6f, 99.7f, "19,930 kg of titanium at 12 %"},
                                 Held{15707.0f, 14.0f, 75.0f, 82.9f, "15,707 kg of titanium at 14 %"}}) {
            const float own = SCMiner::rockOwnResistance(rock.green, true, helixOneRes / 100.0f);
            const SCMiner::ThrottleAdvice held = SCMiner::throttleFor(
                rock.mass, helixOne.laser, onePower * SCMiner::resistanceLetsThrough(own, helixOneRes));
            allPassed &= check(held.possible && held.toHold >= rock.falls - 3.0f && held.toHold <= rock.climbs + 3.0f,
                               std::string(rock.what) + " fell at " + whole(rock.falls) +
                                   " % and climbed at " + whole(rock.climbs) +
                                   " % (model says " + whole(held.toHold) + " %)");
        }

        // What to reach for when the head on the ship will not do. The
        // suggestions take the rock's resistance through each head's own
        // factor, so the 48,929 kg savrilium is not handed to a stock
        // Helix II. Which modules count at once is read off the game
        // files (see countedModules): passive ones and Surge every copy,
        // the other actives one at a time.
        {
            const SCMiner::MiningModule* surge = SCMiner::moduleById("active_surge");
            const SCMiner::MiningModule* stampede = SCMiner::moduleById("active_stampede");
            const SCMiner::MiningModule* brandt = SCMiner::moduleById("active_brandt");
            const SCMiner::MiningModule* rieger = SCMiner::moduleById("passive_rieger_mk3");
            const SCMiner::MiningModule* deluge = SCMiner::moduleById("passive_deluge");
            auto onHelixTwo = [](std::vector<const SCMiner::MiningModule*> mods) {
                SCMiner::MiningLoadout fit;
                fit.laser = SCMiner::laserById("thcn_helix_s2");
                fit.modules = std::move(mods);
                return fit;
            };
            allPassed &= check(surge && !surge->interrupts && !surge->interruptible && stampede &&
                                   stampede->interrupts && stampede->interruptible,
                               "the files say Surge neither cuts off nor is cut off, Stampede both");
            const float threeSurge = SCMiner::outputOf(onHelixTwo({surge, surge, surge}), 0).fracture;
            allPassed &= check(std::abs(threeSurge - 4930.0f * 1.5f * 1.5f * 1.5f) < 1.0f,
                               "three Surge on one head count three times (" +
                                   whole(threeSurge) + ")");
            const float oneStampede = SCMiner::outputOf(onHelixTwo({stampede}), 0).fracture;
            const float twoStampede = SCMiner::outputOf(onHelixTwo({stampede, stampede}), 0).fracture;
            allPassed &= check(std::abs(twoStampede - oneStampede) < 0.5f,
                               "two Stampede count as one (" + whole(twoStampede) +
                                   " against " + whole(oneStampede) + ")");
            const SCMiner::LaserOutput pair = SCMiner::outputOf(onHelixTwo({brandt, stampede}), 0);
            allPassed &= check(std::abs(pair.fracture - 4930.0f * 1.35f) < 1.0f && std::abs(pair.resistance - 70.0f) < 0.5f,
                               "Brandt and Stampede together count as the Stampede alone (" +
                                   whole(pair.fracture) + ", resistance " +
                                   whole(pair.resistance) + ")");
            const float both = SCMiner::outputOf(onHelixTwo({surge, stampede}), 0).fracture;
            allPassed &= check(std::abs(both - 4930.0f * 1.5f * 1.35f) < 1.0f,
                               "Surge and Stampede together both count (" + whole(both) + ")");
            const float riegers = SCMiner::outputOf(onHelixTwo({rieger, rieger, rieger}), 0).fracture;
            allPassed &= check(std::abs(riegers - 4930.0f * 1.25f * 1.25f * 1.25f) < 1.0f,
                               "three Rieger-C3 on one head count three times (" +
                                   whole(riegers) + ")");
            const float alone = SCMiner::outputOf(onHelixTwo({rieger, surge, stampede}), 0, false).fracture;
            allPassed &= check(std::abs(alone - 4930.0f * 1.25f) < 1.0f,
                               "with no active module running only the Rieger counts (" +
                                   whole(alone) + ")");

            // No suggestion runs two of the actives that cut each other off,
            // on any head, for the hard rocks on record and a spread of made-up
            // ones; none takes an active module where its passive ones hold
            // the rock, and of the heads that hold it, none that needs a
            // charge comes before one that does not
            auto twoCutting = [](const SCMiner::LaserSuggestion& p) {
                int n = 0;
                for (const SCMiner::MiningModule* m : p.modules) n += SCMiner::cutsOthersOff(*m) ? 1 : 0;
                return n > 1;
            };
            int asked = 0, doubled = 0, chargedNeedless = 0, chargedFirst = 0, passiveHolds = 0;
            int ownHolds = 0, ownLate = 0;
            // ...and with a crafted head on board, one of each size: of
            // the heads that hold the rock the same way, with a charge or
            // without, it comes before every head off the shelf
            const SCMiner::MiningLoadout ownOne = fitOf("thcn_helix_s1", 28.84f, {});
            const SCMiner::MiningLoadout ownTwo = fitOf("thcn_helix_s2", 28.84f, {});
            for (bool withOwn : {false, true}) {
                for (float mass : {3000.0f, 13147.0f, 25000.0f, 48929.0f, 90000.0f}) {
                    for (float res : {0.0f, 30.0f, 67.0f, 75.0f, 90.0f}) {
                        for (int8_t size : {(int8_t)1, (int8_t)2}) {
                            SCMiner::RockStats r;
                            r.mass = mass;
                            r.resistance = res;
                            const float needs = mass * SCMiner::BREAK_DECAY_PER_MASS;
                            std::vector<SCMiner::MiningLoadout> aboard;
                            if (withOwn) aboard.push_back(size == 1 ? ownOne : ownTwo);
                            bool charged = false;
                            bool shelfHeld[2] = {false, false};   // without a charge, with one
                            for (const SCMiner::LaserSuggestion& p : SCMiner::suggestLasers(r, size, nullptr, aboard)) {
                                asked++;
                                if (twoCutting(p)) doubled++;
                                const bool runsOut = SCMiner::runsOut(p.modules);
                                if (runsOut && p.passivePower > 0 && needs / p.passivePower <= 1.0f) chargedNeedless++;
                                if (p.breaks && !runsOut && !p.stock) passiveHolds++;
                                if (p.breaks && !runsOut && charged) chargedFirst++;
                                if (p.breaks && runsOut) charged = true;
                                if (p.breaks && p.crafted != 0.0f) {
                                    ownHolds++;
                                    if (shelfHeld[runsOut ? 1 : 0]) ownLate++;
                                }
                                if (p.breaks && p.crafted == 0.0f) shelfHeld[runsOut ? 1 : 0] = true;
                            }
                        }
                    }
                }
            }
            allPassed &= check(asked > 0 && doubled == 0,
                               "no suggested head runs two actives that cut each other off (" +
                                   std::to_string(doubled) + " of " + std::to_string(asked) + ")");
            allPassed &= check(passiveHolds > 0 && chargedNeedless == 0 && chargedFirst == 0,
                               "a suggestion takes active modules only where its passive ones do not hold the rock (" +
                                   std::to_string(chargedNeedless) + "), and a head holding it on a charge comes "
                                   "after every one holding it without (" + std::to_string(chargedFirst) + "; " +
                                   std::to_string(passiveHolds) + " held on passive modules)");
            allPassed &= check(ownHolds > 0 && ownLate == 0,
                               "a crafted head on board that holds the rock comes before the heads off the shelf "
                               "holding it the same way (" + std::to_string(ownLate) + " late of " +
                                   std::to_string(ownHolds) + ")");

            SCMiner::RockStats sav;
            sav.mass = 48929.0f;
            sav.resistance = 75.0f;      // its own, as the MOLE's cockpit printed it
            const std::vector<SCMiner::LaserSuggestion> picks = SCMiner::suggestLasers(sav, 2);
            // The 48,929 kg savrilium is a Helix II with three Surge, near
            // 78 %: no passive mix holds it, its best (Rieger-C3 and two
            // Deluge) wanting more than the head has. The quantainium is a
            // Helix I with two Deluge, near 69 %, rather than two Surge at
            // 41 % that last 15 s, and the gold rock a Helix II with three
            // Rieger-C3.
            auto has = [](const SCMiner::LaserSuggestion& p, const SCMiner::MiningModule* m) {
                return std::count(p.modules.begin(), p.modules.end(), m);
            };
            const SCMiner::LaserSuggestion* top = picks.empty() ? nullptr : &picks[0];
            const bool threeSurgeHead = top && top->breaks && top->laser == SCMiner::laserById("thcn_helix_s2") &&
                                        has(*top, surge) == 3 && top->throttle > 65.0f && top->throttle < 90.0f &&
                                        !top->passive.empty() &&
                                        top->passivePower < sav.mass * SCMiner::BREAK_DECAY_PER_MASS;
            allPassed &= check(threeSurgeHead,
                               "48,929 kg at 75 % is a Helix II with three Surge, near " +
                                   whole(top ? top->throttle : 0.0f) +
                                   " %, no passive mix holding it");
            SCMiner::RockStats quant;
            quant.mass = 13147.0f;
            quant.resistance = 67.0f;    // 47 % in green through a Helix I
            const std::vector<SCMiner::LaserSuggestion> one = SCMiner::suggestLasers(quant, 1);
            const bool twoDelugeHelix = !one.empty() && one[0].breaks && one[0].laser == helixOne.laser &&
                                        has(one[0], deluge) == 2 && one[0].modules.size() == 2 &&
                                        one[0].throttle > 55.0f && one[0].throttle < 85.0f;
            allPassed &= check(twoDelugeHelix,
                               "the quantainium wants a Helix I with two Deluge, near " +
                                   whole(one.empty() ? 0.0f : one[0].throttle) + " %");
            SCMiner::RockStats gold;
            gold.mass = 22000.0f;
            gold.resistance = 50.0f;
            const std::vector<SCMiner::LaserSuggestion> mole = SCMiner::suggestLasers(gold, 2);
            const bool threeRieger = !mole.empty() && mole[0].breaks && mole[0].laser == SCMiner::laserById("thcn_helix_s2") &&
                                     has(mole[0], rieger) == 3;
            allPassed &= check(threeRieger,
                               "the 22,000 kg gold rock at 50 % is a Helix II with three Rieger-C3, near " +
                                   whole(mole.empty() ? 0.0f : mole[0].throttle) + " %");

            // The 30,280 kg savrilium at 79 % is three Surge on a Helix II
            // off the shelf; with a crafted Helix II (+28.84 %) on board,
            // two of its mounts, the answer is that head with three Deluge
            // - named once
            SCMiner::RockStats sav30;
            sav30.mass = 30280.0f;
            sav30.resistance = 79.0f;
            const SCMiner::MiningLoadout craftedTwo =
                fitOf("thcn_helix_s2", 28.84f, {"passive_focus_mk3", "passive_rieger_mk3"});
            const std::vector<SCMiner::LaserSuggestion> shelf = SCMiner::suggestLasers(sav30, 2);
            const std::vector<SCMiner::LaserSuggestion> aboard =
                SCMiner::suggestLasers(sav30, 2, nullptr, {craftedTwo, craftedTwo});
            const bool shelfSurge = !shelf.empty() && shelf[0].crafted == 0.0f && has(shelf[0], surge) == 3;
            const bool ownDeluge = !aboard.empty() && aboard[0].crafted == 28.84f && aboard[0].breaks &&
                                   aboard[0].laser == craftedTwo.laser && has(aboard[0], deluge) == 3 &&
                                   aboard[0].throttle > 75.0f && aboard[0].throttle < 95.0f;
            const auto ownNamed = std::count_if(aboard.begin(), aboard.end(),
                                                [](const SCMiner::LaserSuggestion& p) { return p.crafted != 0.0f; });
            allPassed &= check(shelfSurge && ownDeluge && ownNamed == 1 && aboard.size() == shelf.size() + 1,
                               "30,280 kg at 79 % is three Surge off the shelf, and three Deluge on the crafted "
                               "Helix II on board, near " +
                                   whole(aboard.empty() ? 0.0f : aboard[0].throttle) + " %");

            // ...and a hold that needs a charge says for how long
            const SCMiner::MiningModule* rime = SCMiner::moduleById("active_rime");
            allPassed &= check(SCMiner::whileRuns({surge, surge, surge}) == " while Surge runs, 15 s" &&
                                   SCMiner::whileRuns({rieger, deluge, deluge}).empty() &&
                                   SCMiner::whileRuns({}).empty() && rime &&
                                   SCMiner::whileRuns({surge, rieger, rime}) == " while Surge and Rime run, 15 s",
                               "a hold on a charge lasts \"" + SCMiner::whileRuns({surge, surge, surge}) +
                                   "\", one on passive modules says nothing of the kind");
        }

        // ...and whether a gadget is NEEDED or would help, off the balance
        // rather than a threshold: a stock Helix I cannot hold the
        // quantainium and a Sabir makes it hold; with Focus III and
        // Rieger-C3 it holds at 95 % and the Sabir would help; the ice
        // rock needs none to break.
        {
            SCMiner::RockStats quant;
            quant.mass = 13147.0f;
            quant.resistance = 47.0f;
            quant.resistanceAdjusted = true;
            quant.instability = 125.11f;
            const SCMiner::MiningLoadout stock = fitOf("thcn_helix_s1", 0.0f, {});
            SCMiner::BreakBalance bal;
            bal.needs = quant.mass * SCMiner::BREAK_DECAY_PER_MASS;
            bal.ownResistance = 67.0f;
            bal.powerThrough = [&stock](float own) {
                const SCMiner::LaserOutput o = SCMiner::outputOf(stock, 0);
                return o.atRange * SCMiner::resistanceLetsThrough(own, o.resistance);
            };
            const SCMiner::MiningGadget* sabir = SCMiner::gadgetById("shin_sabir");
            const SCMiner::GadgetAdvice needed = SCMiner::advise(quant, stock, &bal);
            allPassed &= check(sabir && needed.gadget == sabir && needed.reason == SCMiner::MiningGoal::Breakable &&
                                   needed.because.find("Required") == 0,
                               "a stock Helix I cannot hold the quantainium, and a Sabir is " +
                                   (needed.because.empty() ? std::string("?") : needed.because));
            bal.powerThrough = [&helixOne](float own) {
                const SCMiner::LaserOutput o = SCMiner::outputOf(helixOne, 0);
                return o.atRange * SCMiner::resistanceLetsThrough(own, o.resistance);
            };
            const SCMiner::GadgetAdvice helps = SCMiner::advise(quant, helixOne, &bal);
            allPassed &= check(helps.gadget == sabir && helps.because.find("Recommended") == 0,
                               "...with Focus III and Rieger-C3 the Sabir is " +
                                   (helps.because.empty() ? std::string("?") : helps.because));
            SCMiner::RockStats ice;
            ice.mass = 7148.0f;
            bal.needs = ice.mass * SCMiner::BREAK_DECAY_PER_MASS;
            bal.ownResistance = 0.0f;
            const SCMiner::GadgetAdvice easy = SCMiner::advise(ice, helixOne, &bal);
            allPassed &= check(easy.reason != SCMiner::MiningGoal::Breakable,
                               "...and 7,148 kg of ice at 0 % needs no gadget to break");
        }

        // The 22,457 kg rock is deliberately NOT a test. It was read four
        // times and gave 97, 96, 95 and 89 - eight points of spread on one
        // rock, at INST 24.44. A test written against any one of those
        // would be a test against a wave caught at one moment.

        // 31,298 kg: Helix II crafted +28.84 %, three Rieger-C3. Still at
        // about 45 %.
        const SCMiner::MiningLoadout helixTwo =
            fitOf("thcn_helix_s2", 28.84f, {"passive_rieger_mk3", "passive_rieger_mk3", "passive_rieger_mk3"});
        const float twoPower = SCMiner::outputOf(helixTwo, 0).atRange;
        const SCMiner::ThrottleAdvice big =
            SCMiner::throttleFor(31298.0f, helixTwo.laser, twoPower);
        // The one read with the other head, and the loosest: "about 45 %"
        // off a moving bar, and the only figure that also depends on a
        // crafting bonus being entered right.
        allPassed &= check(std::abs(big.toHold - 45.0f) <= 6.0f,
                           "...and the 31,298 kg rock at about 45 % (model says " +
                               whole(big.toHold) + " %)");

        // The same rock took a Hofstede-S2 crafted +21.72 % with a
        // Rieger-C3 a long time - so the model must call that possible,
        // and must not call it comfortable.
        const SCMiner::MiningLoadout hof = fitOf("shin_hofstede_s2", 21.72f, {"passive_rieger_mk3"});
        const SCMiner::ThrottleAdvice slow =
            SCMiner::throttleFor(31298.0f, hof.laser, SCMiner::outputOf(hof, 0).atRange);
        // What the window says, not the flag behind it. At the file's 0.2
        // this head comes out at 101 % - a hair over - and the rock was
        // broken with it. That hair is the whole reason the answer is
        // three-valued rather than two: past BREAK_COMFORTABLE and inside
        // BREAK_EDGE the app says "at the edge, slow going", which is
        // what happened. Demanding possible() here would be demanding a
        // hard line the measurements say is not there.
        allPassed &= check(slow.toHold / 100.0f <= SCMiner::BREAK_EDGE &&
                               slow.toHold / 100.0f > SCMiner::BREAK_COMFORTABLE,
                           "...and a Hofstede-S2 breaks it at the edge, as it did (model says " +
                               whole(slow.toHold) + " %)");
    }

    // The MOLE's Hofstede-S2, crafted +21.72 %, FLTR-XL and Rieger-C3, off
    // the turret recordings of 17.9.2026: where the bar stood still, or
    // the throttle it fell at and the one it climbed at, at the distance
    // the LASER RANGE pointer showed. Two-sided like the Helix I rocks,
    // with the same 3 points of slack.
    {
        const SCMiner::MiningLoadout hof = fitOf("shin_hofstede_s2", 21.72f, {"passive_fltr_mk3", "passive_rieger_mk3"});
        const SCMiner::LaserOutput close = SCMiner::outputOf(hof, 0);
        allPassed &= check(hof.laser && std::abs(close.fracture - 6177.0f) < 2.0f &&
                               std::abs(close.stock - 5075.0f) < 2.0f,
                           "the crafted Hofstede-S2 fit puts out 6,177 (5,075 stock)");
        struct Stood { float mass, green, metres, lo, hi; const char* what; };
        for (const Stood& rock : {Stood{21126.0f, 0.0f, 20.0f, 66.0f, 72.0f, "21,126 kg of copper at 20 m"},
                                  Stood{25175.0f, 0.0f, 51.0f, 78.0f, 82.0f, "25,175 kg of copper at 51 m"},
                                  Stood{14721.0f, 0.0f, 69.0f, 50.0f, 52.0f, "14,721 kg of copper at 69 m"},
                                  Stood{4049.0f, 0.0f, 19.0f, 12.0f, 17.0f, "4,049 kg of copper at 19 m"},
                                  Stood{3493.0f, 0.0f, 54.0f, 11.0f, 13.0f, "3,493 kg of copper at 54 m"},
                                  Stood{10542.0f, 34.0f, 33.0f, 46.0f, 47.2f, "10,542 kg at 34 % green, 33 m"},
                                  Stood{3050.0f, 40.0f, 40.0f, 12.0f, 17.8f, "3,050 kg at 40 % green, 40 m"},
                                  Stood{2380.0f, 26.0f, 86.0f, 10.0f, 11.0f, "2,380 kg of taranite at 26 % green, 86 m"}}) {
            const SCMiner::LaserOutput o = SCMiner::outputOf(hof, rock.metres);
            const float own = SCMiner::rockOwnResistance(rock.green, true, o.resistance / 100.0f);
            const SCMiner::ThrottleAdvice held = SCMiner::throttleFor(
                rock.mass, hof.laser, o.atRange * SCMiner::resistanceLetsThrough(own, o.resistance));
            allPassed &= check(held.possible && held.toHold >= rock.lo - 3.0f && held.toHold <= rock.hi + 3.0f,
                               std::string(rock.what) + " held between " + whole(rock.lo) +
                                   " and " + whole(rock.hi) + " % (model says " +
                                   whole(held.toHold) + " %)");
        }
        // ...and the crafting bonus is what makes it so: stock, the
        // 25,175 kg rock would ask 99 %, and it stood at 80
        const SCMiner::ThrottleAdvice asStock = SCMiner::throttleFor(
            25175.0f, hof.laser, close.stock * SCMiner::rangeFalloff(*hof.laser, 51.0f));
        allPassed &= check(asStock.toHold > 82.0f + 10.0f,
                           "...read stock, the 25,175 kg rock would ask " +
                               whole(asStock.toHold) + " % - the crafting bonus counts");
    }

    // The Prospector's Helix I crafted +30.96 %, Focus III and Rieger-C3,
    // off the recordings of 29.10.2026. 29,945 kg of iron at 0 % and
    // 11-12 m charged at 100 %, slowly - what the app says past
    // BREAK_COMFORTABLE. Read stock, the head could not have held it.
    {
        const SCMiner::MiningLoadout helix = fitOf("thcn_helix_s1", 30.96f, {"passive_focus_mk3", "passive_rieger_mk3"});
        const SCMiner::LaserOutput o = SCMiner::outputOf(helix, 11.5f);
        allPassed &= check(helix.laser && std::abs(o.atRange - 6065.0f) < 2.0f &&
                               std::abs(o.stock - 4631.0f) < 2.0f,
                           "the crafted Helix I fit puts out 6,065 at 11.5 m (4,631 stock)");
        const SCMiner::ThrottleAdvice iron = SCMiner::throttleFor(29945.0f, helix.laser, o.atRange);
        allPassed &= check(iron.possible && iron.toHold / 100.0f > SCMiner::BREAK_COMFORTABLE,
                           "29,945 kg of iron at 11.5 m charged slowly at 100 % (model says " +
                               whole(iron.toHold) + " %)");
        const SCMiner::ThrottleAdvice ironStock = SCMiner::throttleFor(29945.0f, helix.laser, o.stock);
        allPassed &= check(!ironStock.possible,
                           "...read stock, it would ask " + whole(ironStock.toHold) +
                               " % - the crafting bonus counts");
        // 356 kg of ice 2 m short of the head's 45 m stood in the optimal
        // window at 20-24 %, the beam at 42.6-43.4 m: somewhere in that
        // stretch the straight falloff has to reach the bracket
        const float nearer =
            SCMiner::throttleFor(356.0f, helix.laser, SCMiner::outputOf(helix, 42.6f).atRange).toHold;
        const float further =
            SCMiner::throttleFor(356.0f, helix.laser, SCMiner::outputOf(helix, 43.4f).atRange).toHold;
        allPassed &= check(nearer <= 24.0f && further >= 20.0f,
                           "356 kg of ice at 42.6-43.4 m stood at 20-24 % (model says " +
                               whole(nearer) + "-" +
                               whole(further) + " %)");
    }

    // 48,929 kg of savrilium at 75 %: the rock that needs resistance in
    // the model. One Helix II with three Rieger-C3 and +28.84 % crafted -
    // the game says IMPOSSIBLE and the bar does not move at 100 %, where
    // a model without resistance says it holds at 79 %.
    {
        const SCMiner::MiningLoadout helix =
            fitOf("thcn_helix_s2", 28.84f, {"passive_rieger_mk3", "passive_rieger_mk3", "passive_rieger_mk3"});
        const SCMiner::LaserOutput h = SCMiner::outputOf(helix, 0);
        allPassed &= check(std::abs(h.resistance - 70.0f) < 0.5f,
                           "a Helix II takes a rock's resistance to 70 %, as its HUD line shows");
        const float helixThrough = h.atRange * SCMiner::resistanceLetsThrough(75.0f, h.resistance);
        const SCMiner::ThrottleAdvice alone =
            SCMiner::throttleFor(48929.0f, helix.laser, helixThrough);
        allPassed &= check(!alone.possible,
                           "one Helix II cannot hold 48,929 kg at 75 %, as the game said (model says " +
                               whole(alone.toHold) + " %)");

        // The turret prints the same rock as 52 %, in green
        const float own = SCMiner::rockOwnResistance(52.0f, true, h.resistance / 100.0f);
        allPassed &= check(std::abs(own - 75.0f) < 1.5f,
                           "...and 52 % in green from the turret is that same 75 % rock (reads " +
                               whole(own) + " %)");

        // A laser can push it up as well, and then the panel prints red:
        // the MOLE's own stock Arbor MH2 adds a quarter. Red goes back to
        // the rock's own figure the same way green does.
        const SCMiner::MiningLoadout arbor = fitOf("grin_arbor_s2", 0.0f, {});
        const float arborFactor = SCMiner::outputOf(arbor, 0).resistance;
        const float fromRed = SCMiner::rockOwnResistance(93.75f, true, arborFactor / 100.0f);
        allPassed &= check(std::abs(arborFactor - 125.0f) < 0.5f && std::abs(fromRed - 75.0f) < 0.5f,
                           "...and a stock Arbor MH2 raises it to 125 %, so 94 % in red is that "
                           "rock too (reads " + whole(fromRed) + " %)");

        // Three people at three heads can
        const SCMiner::MiningLoadout hof = fitOf("shin_hofstede_s2", 21.72f, {"passive_focus_mk3", "passive_fltr_mk3"});
        const SCMiner::LaserOutput o = SCMiner::outputOf(hof, 0);
        const float crewThrough =
            2 * helixThrough + o.atRange * SCMiner::resistanceLetsThrough(75.0f, o.resistance);
        const SCMiner::ThrottleAdvice crew =
            SCMiner::throttleFor(48929.0f, helix.laser, crewThrough);
        allPassed &= check(crew.possible,
                           "...while all three heads of that MOLE together can (model says " +
                               whole(crew.toHold) + " %)");
    }
}

}  // namespace selftest_detail
