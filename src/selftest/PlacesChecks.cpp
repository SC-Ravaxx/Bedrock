// The self-test of places: the Aaron Halo's bands on a route, places named by the log
// and the state across a jump, and the place a rock scan is sent with.
#include "SelfTestSupport.h"

namespace selftest_detail {

void checkHaloRoute(bool& allPassed) {
    // --- The Aaron Halo: where a quantum route crosses each band, as the
    //     distance left to its destination (HaloRoute.h). Laid on the
    //     places' points, the Cornerstone survey's bands give back its own
    //     chart for ARC-L1 to CRU-L4 (3.16.1) ---
    {
        using SCMiner::HaloPass;
        using SCMiner::NavPoint;
        auto at = [](const std::string& name) {
            NavPoint p;
            SCMiner::navPoint(name, "Stanton", p);
            return p;
        };
        auto band = [](const std::vector<HaloPass>& passes, int number) -> const HaloPass* {
            for (const HaloPass& pass : passes) {
                if (pass.band == number) return &pass;
            }
            return nullptr;
        };
        // the bands in order, each densest within its edges
        bool ordered = true;
        for (int i = 0; i < SCMiner::HALO_BAND_COUNT; i++) {
            const SCMiner::HaloBand& b = SCMiner::HALO_BANDS[i];
            ordered &= b.number == i + 1 && b.innerKm < b.outerKm && b.densestKm >= b.innerKm &&
                       b.densestKm <= b.outerKm && (i == 0 || b.innerKm >= SCMiner::HALO_BANDS[i - 1].outerKm) &&
                       b.aboveKm > 0 && b.belowKm > 0;
        }
        allPassed &= check(ordered, "the ten bands of the Aaron Halo lie one after another, each densest within its "
                                    "edges");

        // ARC-L1 to CRU-L4: every band, each where the survey's chart has it
        // (km before CRU-L4), what is left of the difference the stations'
        // moves since 3.16.1
        const long long CHART[10] = {12744803, 13157847, 13510150, 13934165, 14292609,
                                     14637246, 15058764, 15524706, 15938061, 16188952};
        const std::vector<HaloPass> arc = SCMiner::haloPasses(at("ARC-L1"), at("CRU-L4"));
        bool charted = arc.size() == 10;
        double worst = 0;
        for (int i = 0; charted && i < 10; i++) {
            const HaloPass* pass = band(arc, i + 1);
            charted = pass && pass->inIt() && pass->enterKm > pass->exitKm && pass->exitKm > pass->leaveKm;
            if (pass) worst = (std::max)(worst, std::abs(pass->exitKm - (double)CHART[i]));
        }
        const HaloPass* five = band(arc, 5);
        charted &= worst < 3000 && five && SCMiner::gigametres(five->exitKm * 1000) == "14.3 Gm" &&
                   SCMiner::gigametres(five->enterKm * 1000) == "14.5 Gm" &&
                   SCMiner::gigametres(five->leaveKm * 1000) == "14.1 Gm" && SCMiner::bestHaloPass(arc) == five;
        allPassed &= check(charted, "ARC-L1 to CRU-L4 crosses all ten bands where the Cornerstone chart has them "
                                    "(worst " + std::to_string((int)worst) + " km off), band 5 at 14.3 Gm before "
                                    "CRU-L4, in it from 14.5 to 14.1 (got " +
                                        (five ? SCMiner::gigametres(five->exitKm * 1000) : std::string("none")) + ")");

        // Twice through the belt - in, across the hole, out again: the
        // first time is the one named
        const std::vector<HaloPass> across = SCMiner::haloPasses(at("ARC-L1"), at("microTech"));
        const HaloPass* fiveAcross = band(across, 5);
        allPassed &= check(across.size() == 10 && fiveAcross &&
                               SCMiner::gigametres(fiveAcross->exitKm * 1000) == "47.3 Gm" &&
                               band(across, 10)->exitKm > fiveAcross->exitKm,
                           "ARC-L1 to microTech crosses the belt twice, and the bands are named on the way in: "
                           "band 5 at 47.3 Gm before microTech (got " +
                               (fiveAcross ? SCMiner::gigametres(fiveAcross->exitKm * 1000) : std::string("none")) +
                               ")");

        // Heights: from HUR-L1 the route is 1,276 km over the plane at band
        // 1, which reaches 615 km up - over it -, and in the rest; from
        // MIC-L2's station, 10,635 km under the plane, under every band on
        // the way to HUR-L5; from the Pyro Gateway nowhere near
        const std::vector<HaloPass> hurArc = SCMiner::haloPasses(at("HUR-L1"), at("ARC-L1"));
        const HaloPass* hurOne = band(hurArc, 1);
        const HaloPass* hurFive = band(hurArc, 5);
        const std::vector<HaloPass> mic = SCMiner::haloPasses(at("MIC-L2"), at("HUR-L5"));
        NavPoint gateway;
        SCMiner::navPoint("Pyro Gateway", "Stanton", gateway);
        const std::vector<HaloPass> gate = SCMiner::haloPasses(at("HUR-L1"), gateway);
        const bool heights =
            hurOne && hurOne->overIt() && !hurOne->inIt() && hurFive && hurFive->inIt() &&
            SCMiner::bestHaloPass(hurArc) == hurFive && mic.size() == 10 &&
            std::all_of(mic.begin(), mic.end(), [](const HaloPass& p) { return p.underIt(); }) &&
            !SCMiner::bestHaloPass(mic) && !gate.empty() &&
            std::all_of(gate.begin(), gate.end(), [](const HaloPass& p) { return p.heightKm < -1000000; });
        allPassed &= check(heights, "a route over or under a band misses it: HUR-L1 to ARC-L1 over band 1 and in "
                                    "band 5, MIC-L2 to HUR-L5 under all ten, HUR-L1 to the Pyro Gateway "
                                    "millions of km under them");
        // ...and only the bands a route reaches are listed
        const std::vector<HaloPass> reached = SCMiner::haloBandsReached(at("HUR-L1"), at("ARC-L1"));
        allPassed &= check(reached.size() == 9 && !band(reached, 1) && band(reached, 5) &&
                               SCMiner::haloBandsReached(at("ARC-L1"), at("CRU-L4")).size() == 10 &&
                               SCMiner::haloBandsReached(at("MIC-L2"), at("HUR-L5")).empty(),
                           "only the bands a route reaches are listed: HUR-L1 to ARC-L1 nine, not band 1 it passes "
                           "over; ARC-L1 to CRU-L4 all ten; MIC-L2 to HUR-L5, under all of them, none");

        // ...and none at all where it does not cross: inside the belt both
        // ends, or out of Stanton
        NavPoint pyro;
        SCMiner::navPoint("Checkmate", "Pyro", pyro);
        allPassed &= check(SCMiner::haloPasses(at("HUR-L1"), at("Crusader")).empty() &&
                               SCMiner::haloPasses(at("Daymar"), at("CRU-L4")).empty() &&
                               SCMiner::haloPasses(pyro, at("ARC-L1")).empty() &&
                               SCMiner::haloPasses(at("ARC-L1"), at("ARC-L1")).empty(),
                           "a route inside the belt, out of Stanton or nowhere crosses no band");

        // The places to plan from and to: all of them points, in their rows;
        // the stations where their own containers put them
        bool placed = true;
        int row = 0;
        for (const SCMiner::HaloPlace& place : SCMiner::HALO_PLACES) {
            NavPoint p;
            placed &= SCMiner::navPoint(place.name, "Stanton", p) && place.row >= row &&
                      place.row < SCMiner::HALO_PLACE_ROWS;
            row = place.row;
        }
        const NavPoint arcL1 = at("ARC-L1"), cruL2 = at("CRU-L2"), micL4 = at("MIC-L4");
        placed &= std::abs(arcL1.z / 1000 - 2240) < 1 && cruL2.z == 0 && std::abs(micL4.z / 1000 + 11799) < 1;
        allPassed &= check(placed, "the places a route is planned from and to all stand somewhere, ARC-L1's station "
                                   "2,240 km over the plane, MIC-L4's 11,799 km under it, CRU-L2 (no station) on it");

        // Only places a route runs through the belt to are offered to go
        // to - from every place some -, and the nearest through band 5
        // first
        auto offers = [](const std::string& from, const std::string& to) {
            for (const SCMiner::HaloPlace* place : SCMiner::haloDestinations(from)) {
                if (to == place->name) return true;
            }
            return false;
        };
        bool offered = true;
        size_t fewest = SCMiner::HALO_PLACE_COUNT;
        for (const SCMiner::HaloPlace& place : SCMiner::HALO_PLACES) {
            const NavPoint from = at(place.name);
            const auto to = SCMiner::haloDestinations(place.name);
            fewest = (std::min)(fewest, to.size());
            for (const SCMiner::HaloPlace* end : to) {
                offered &= end != &place && SCMiner::runsThroughHalo(from, at(end->name));
            }
        }
        offered &= fewest > 0 && !offers("Hurston", "Crusader") && !offers("HUR-L1", "Crusader") &&
                   offers("Hurston", "ARC-L4") && offers("ARC-L1", "CRU-L4") &&
                   SCMiner::nearestHaloDestination("ARC-L1") == "HUR-L5" &&
                   SCMiner::nearestHaloDestination("Hurston") == "ARC-L4" &&
                   SCMiner::nearestHaloDestination("Aaron Halo").empty();
        allPassed &= check(offered, "only places a route runs through the belt to are offered, at least " +
                                        std::to_string(fewest) + " from each: from Hurston ARC-L4, not Crusader (both "
                                        "inside the belt); the nearest through band 5 first (ARC-L1: HUR-L5, Hurston: "
                                        "ARC-L4)");
        // ...and no place the game has no quantum target at: CRU-L2, whose
        // container holds next to nothing
        bool noCruL2 = true;
        for (const SCMiner::HaloPlace& place : SCMiner::HALO_PLACES) noCruL2 &= std::string(place.name) != "CRU-L2";
        const std::string fromOrison = SCMiner::nearestHaloDestination("Orison");
        allPassed &= check(noCruL2 && !fromOrison.empty() && fromOrison != "CRU-L2",
                           "CRU-L2, where the game has no quantum target, is no route's end (from Orison: " + fromOrison +
                               ")");

        // The log's pick of a destination stands until the drive arrives,
        // and so does where its route set off: a moon streamed in on the way
        // moves the place, not the start, and a route the game plots to a
        // mission's beacon by itself is another route
        SCMiner::GameState route;
        auto feed = [&](const std::string& line) {
            SCMiner::GameState::Event event;
            return SCMiner::GameState::parse(line, &event) && route.apply(event);
        };
        const std::string ship = "MISC_Prospector_824000000606[824000000606]";
        const std::string calc = "<2026-10-17T11:57:37.025Z> [Notice] <Calculate Route> [ItemNavigation][CL][33972] | "
                                 "NOT AUTH | " + ship + "|CSCItemNavigation::CalculateRoute|Projected Start Location is ";
        const bool picked =
            feed("<2026-10-17T11:57:37.025Z> [Notice] <Player Selected Quantum Target - Local> [ItemNavigation][CL]"
                 "[33972] | NOT AUTH | " + ship + "|CSCItemNavigation::OnPlayerSelectedQuantumTarget|Player has "
                 "selected point LOC_RR_S2_L4 as their destination, routing locally [Team_CGP4][QuantumTravel]");
        const std::string before = route.routeStart();
        feed(calc + "ARC-L1 Wide Forest Station for route to destination LOC_RR_S2_L4 [Team_CGP4][QuantumTravel]");
        const std::string during = route.target(), from = route.routeStart();
        feed("<2026-10-17T11:58:02.114Z> [Notice] <ProximitySensorMakingLocalHelper> Proximity sensor [3341], helper "
             "is being made in zone [OOC_Stanton_2b_Daymar - Class(OrbitingObjectContainer) - Context(Unstreamable "
             "Immovable) - Socpak(data/objectcontainers/pu/system/stanton/stanton2b.socpak)] [Team_CGP4]");
        const std::string movedTo = route.place();
        feed(calc + "Daymar for route to destination MISSION_QT_Kaboos_865816641754 [Team_CGP4][QuantumTravel]");
        const std::string still = route.routeStart();
        const bool arrived =
            feed("<2026-10-17T11:59:37.868Z> [Notice] <Quantum Drive Arrived - Arrived at Final Destination> "
                 "[ItemNavigation][CL][33972] | NOT AUTH | " + ship + "|CSCItemNavigation::OnQuantumDriveArrived|"
                 "Quantum Drive has arrived at final destination [Team_CGP4][QuantumTravel]");
        allPassed &= check(picked && before.empty() && during == "LOC_RR_S2_L4" && from == "ARC-L1" &&
                               SCMiner::placeByDestination(during, "Stanton").name == "CRU-L4" &&
                               movedTo == "Daymar" && still == "ARC-L1" && arrived && route.target().empty() &&
                               route.routeStart().empty() && route.place() == "CRU-L4",
                           "a quantum target picked stands, with where its route set off, until the drive arrives "
                           "(got " + during + " from " + from + ", " + still + " after Daymar and a beacon)");
    }
}

void checkPlacesOffLog(bool& allPassed) {
    // Where exactly: the names the log uses, the tables' places behind
    // them, and the state machine across a jump, on the log of a trip from
    // Levski to Monox by way of the Nyx-Pyro jump
    using SCMiner::placeByLogName;
    using SCMiner::placeByDestination;
    const auto monox = placeByLogName("Monox", "");
    allPassed &= check(monox.system == "Pyro" && monox.oreLocation == "Pyro II (Monox)",
                       "Monox is Pyro II in the ore tables (got " + monox.system + ", " + monox.oreLocation + ")");
    const auto hurl1 = placeByLogName("HUR-L1 Green Glade Station", "");
    allPassed &= check(hurl1.name == "HUR-L1" && hurl1.system == "Stanton" && hurl1.oreLocation == "Lagrange A",
                       "HUR-L1 is Lagrange A of the tables (got " + hurl1.name + ", " + hurl1.oreLocation + ")");
    allPassed &= check(placeByLogName("HUR L2", "").oreLocation == "Lagrange F", "HUR L2 is Lagrange F");
    {
        // ...and all twenty of Stanton's can be picked by hand, each with
        // its group of the tables
        int lagrangePoints = 0;
        bool hur3 = false;
        for (const SCMiner::GamePlace& place : SCMiner::minablePlaces()) {
            if (place.system == "Stanton" && place.oreLocation.rfind("Lagrange ", 0) == 0) lagrangePoints++;
            if (place.name == "HUR-L3") hur3 = place.oreLocation == "Lagrange E";
        }
        allPassed &= check(lagrangePoints == 20 && hur3,
                           "Stanton's twenty Lagrange points in the list a place is picked from by hand, HUR-L3 "
                           "as Lagrange E (got " + std::to_string(lagrangePoints) + ")");
        // ...and Pyro's clusters as one entry, a place the log can then
        // name more closely
        int clusters = 0;
        for (const SCMiner::GamePlace& place : SCMiner::minablePlaces()) {
            if (place.system == "Pyro" && place.oreLocation == "Pyro Deep Space Asteroids") clusters++;
        }
        allPassed &= check(clusters == 1 && placeByLogName("Asteroid clusters", "").system == "Pyro" &&
                               placeByLogName("Asteroid clusters", "").oreLocation == "Pyro Deep Space Asteroids" &&
                               SCMiner::contradictsHandPlace("Asteroid clusters", "PYR2 L4", "Pyro"),
                           "Pyro's asteroid clusters as one entry to pick, the tables' Pyro Deep Space Asteroids - "
                           "and PYR2 L4 off the log takes over from it");
    }
    allPassed &= check(placeByLogName("Grim HEX", "").oreLocation == "Yela Asteroid Belt",
                       "Grim HEX sits in Yela's belt");
    allPassed &= check(placeByLogName("Magda ", "").name == "Magda", "a trailing space is trimmed");
    allPassed &= check(placeByLogName("Stanton Gateway", "Nyx").system.empty(),
                       "a gateway does not say which system it stands in");
    allPassed &= check(!placeByLogName("Nyx System", "").known() && !placeByLogName("Stanton", "").known(),
                       "the system itself is no place");
    // A terminal opened says where: the inventory request's codes
    using SCMiner::placeByLocationCode;
    const auto gate = placeByLocationCode("RR_JP_StantonPyro", "");
    const auto back = placeByLocationCode("RR_JP_PyroStanton", "");
    const auto levski = placeByLocationCode("Nyx_Levski", "");
    const auto checkmate = placeByLocationCode("RR_P2_L4", "");
    const bool codes = gate.name == "Pyro Gateway" && gate.system == "Stanton" && back.name == "Stanton Gateway" &&
                       back.system == "Pyro" && levski.name == "Levski" && levski.system == "Nyx" &&
                       placeByLocationCode("Stanton1_Lorville", "").name == "Lorville" &&
                       placeByLocationCode("RR_HUR_LEO", "").name == "Everus Harbor" &&
                       placeByLocationCode("RR_HUR_L1", "").name == "HUR-L1" && checkmate.name == "Checkmate" &&
                       checkmate.system == "Pyro" && placeByLocationCode("RR_P6_LEO", "").name == "Ruin Station" &&
                       placeByLocationCode("GrimHEX", "").name == "Grim HEX" &&
                       !placeByLocationCode("INVALID_LOCATION_ID", "").known() &&
                       !placeByLocationCode("Pyro4_Outpost_col_m_scrp_indy_001", "").known();
    allPassed &= check(codes, "where a terminal was opened: a gateway in the system it stands in, Levski, Lorville, "
                              "a planet's station, Stanton's and Pyro's rest stops by name - an outpost not at all");
    allPassed &= check(placeByLogName("Asteroid Cluster", "Pyro").oreLocation == "Pyro Deep Space Asteroids" &&
                           placeByLogName("Asteroid Cluster", "Stanton").oreLocation.empty(),
                       "an asteroid cluster is Pyro's deep space only in Pyro");
    allPassed &= check(placeByLogName("RAB-CHARLIE", "").oreLocation == "Pyro Deep Space Asteroids",
                       "a remote asteroid base is Pyro's deep space");
    allPassed &= check(placeByDestination("pyro2", "").name == "Monox" &&
                           placeByDestination("pyro5c", "").oreLocation == "Pyro V-c (Adir)",
                       "pyro2 is Monox, pyro5c is Adir");
    allPassed &= check(placeByDestination("OOC_Stanton_2b_Daymar", "").oreLocation == "Daymar" &&
                           placeByDestination("OOC_Stanton_4_Microtech", "").oreLocation == "microTech",
                       "Stanton's object containers name the body at the end");
    allPassed &= check(placeByDestination("LOC_RR_S1_L2", "").oreLocation == "Lagrange F",
                       "the rest stop at HUR-L2 is Lagrange F");
    allPassed &= check(placeByDestination("levski_all-001", "").system == "Nyx", "levski_all-001 is Levski");
    {
        // Nyx I (5.0 PTU) by the name the physics statistics give its
        // terrain, after a pick from Levski to a point without a name
        const auto nyx1 = placeByDestination("nyx1", "");
        SCMiner::GameState planet;
        auto feedPlanet = [&](const std::string& line) {
            SCMiner::GameState::Event event;
            if (SCMiner::GameState::parse(line, &event)) planet.apply(event);
        };
        feedPlanet("<2026-11-15T10:34:00.130Z> [Notice] <RequestLocationInventory> Player[<player>] requested "
                   "inventory for Location[Nyx_Levski] [Team_CoreGameplayFeatures][Inventory]");
        feedPlanet("<2026-11-15T10:39:50.343Z>   planet cells:   70 [16384] meshes:   38 [ 2048] name: nyx1");
        allPassed &= check(nyx1.name == "Nyx I" && nyx1.system == "Nyx" && nyx1.oreLocation == "Nyx I" &&
                               nyx1.surface == 1 && planet.place() == "Nyx I" && planet.system() == "Nyx",
                           "nyx1 is Nyx I, a body, and the statistics' line puts the ship there (got " +
                               planet.place() + ")");
    }
    {
        // 5.0 picks a body by its entity id, and the planet's own line
        // names the id at login: Levski to Nyx I in a Hornet (16 Nov) is
        // at Nyx I on arrival, not four minutes later with the next route
        SCMiner::GameState byId;
        auto feedId = [&](const char* line) {
            SCMiner::GameState::Event event;
            if (SCMiner::GameState::parse(line, &event)) byId.apply(event);
        };
        feedId("<2026-11-16T21:45:11.545Z> [Notice] <Planet Update Branch Inputs> Planet 'nyx1' (entity "
               "876113521728) first update: tech type 2, V5 behaviour yes, server no, dedicated no, render "
               "window yes, editor no [Team_PlanetTech][Planet]");
        feedId("<2026-11-16T21:45:21.678Z> [Notice] <RequestLocationInventory> Player[<player>] requested "
               "inventory for Location[Nyx_Levski] [Team_CoreGameplayFeatures][Inventory]");
        feedId("<2026-11-16T21:59:20.130Z> [Notice] <Player Selected Quantum Target - Local> [ItemNavigation][CL]"
               "[34240] | NOT AUTH | ANVL_Hornet_F7CS_Mk2_876145772294[876145772294]|CSCItemNavigation::"
               "OnPlayerSelectedQuantumTarget|Player has selected point 876113521728 as their destination, "
               "routing locally [Team_CGP4][QuantumTravel]");
        feedId("<2026-11-16T21:59:20.131Z> [Notice] <Calculate Route> [ItemNavigation][CL][34240] | NOT AUTH | "
               "ANVL_Hornet_F7CS_Mk2_876145772294[876145772294]|CSCItemNavigation::CalculateRoute|Projected Start "
               "Location is Levski for route to destination 876113521728 [Team_CGP4][QuantumTravel]");
        const std::string picked = byId.target(), from = byId.routeStart(), before = byId.place();
        feedId("<2026-11-16T22:01:59.005Z> [Notice] <Quantum Drive Arrived - Arrived at Final Destination> "
               "[ItemNavigation][CL][34240] | NOT AUTH | ANVL_Hornet_F7CS_Mk2_876145772294[876145772294]|"
               "CSCItemNavigation::OnQuantumDriveArrived|Quantum Drive has arrived at final destination "
               "[Team_CGP4][QuantumTravel]");
        const std::string arrived = byId.place();
        // ...and an id no line named - a surface location - stays an id,
        // and its arrival leaves the place as it was
        feedId("<2026-11-16T22:05:43.183Z> [Notice] <Player Selected Quantum Target - Local> [ItemNavigation][CL]"
               "[34240] | NOT AUTH | ANVL_Hornet_F7CS_Mk2_876145772294[876145772294]|CSCItemNavigation::"
               "OnPlayerSelectedQuantumTarget|Player has selected point 876116703927 as their destination, "
               "routing locally [Team_CGP4][QuantumTravel]");
        const std::string surface = byId.target();
        feedId("<2026-11-16T22:07:25.550Z> [Notice] <Quantum Drive Arrived - Arrived at Final Destination> "
               "[ItemNavigation][CL][34240] | NOT AUTH | ANVL_Hornet_F7CS_Mk2_876145772294[876145772294]|"
               "CSCItemNavigation::OnQuantumDriveArrived|Quantum Drive has arrived at final destination "
               "[Team_CGP4][QuantumTravel]");
        allPassed &= check(picked == "nyx1" && from == "Levski" && before == "Levski" && arrived == "Nyx I" &&
                               surface == "876116703927" && byId.place() == "Nyx I",
                           "a body picked by its 5.0 entity id is the body the planet's line named: Nyx I on "
                           "arrival from Levski (got " + picked + ", " + from + " -> " + arrived + ")");
    }
    // A planet's low-orbit station is no Lagrange point, and a Lagrange
    // point itself is one
    allPassed &= check(placeByDestination("rs_ext_pyro3_leo", "").name == "Orbituary" &&
                           placeByDestination("rs_ext_pyro6_leo", "").name == "Ruin Station" &&
                           placeByDestination("rs_ext_cru-leo1", "").name == "Seraphim Station" &&
                           placeByDestination("rs_ext_pyro2_l4", "").name == "PYR2 L4" &&
                           placeByDestination("P5_L3", "").name == "PYR5 L3" &&
                           placeByDestination("OOC_Stanton2_L2", "").name == "CRU-L2" &&
                           placeByDestination("OOC_Stanton2_L2", "").oreLocation == "Lagrange E" &&
                           placeByDestination("rs_ext_arc-l001", "").name == "ARC-L2" &&
                           placeByDestination("LOC_RR_S3_L1", "").name == "ARC-L1",
                       "rs_ext_pyro3_leo is Orbituary, rs_ext_pyro6_leo Ruin Station, rs_ext_cru-leo1 Seraphim "
                       "Station; rs_ext_pyro2_l4 and P5_L3 are Pyro's Lagrange points, OOC_Stanton2_L2 is CRU-L2; "
                       "rs_ext_arc-l001 is ARC-L2's station, LOC_RR_S3_L1 ARC-L1's");
    allPassed &= check(SCMiner::jumpDestination("rs_ext_nyx-pyro_jp1") == "Pyro" &&
                           SCMiner::jumpDestination("LOC_rs_ext_stan-magnus_jp1") == "Nyx" &&
                           SCMiner::jumpDestination("rs_ext_nyx-castra_jp1") == "Stanton" &&
                           SCMiner::jumpDestination("pyro2").empty(),
                       "a jump point names the far side - Stanton's named for Magnus leads to Nyx, Nyx's named "
                       "for Castra to Stanton");
    {
        // ...and so do the gateways' codes: the Stanton Gateway in Nyx,
        // the Nyx Gateway in Stanton (a terminal opened at each, 31 Oct)
        const auto inNyx = placeByLocationCode("RR_JP_NyxCastra", "");
        const auto inStanton = placeByLocationCode("RR_JP_StantonMagnus", "");
        const auto atPoint = placeByDestination("rs_ext_nyx-castra_jp1", "");
        allPassed &= check(inNyx.name == "Stanton Gateway" && inNyx.system == "Nyx" &&
                               inStanton.name == "Nyx Gateway" && inStanton.system == "Stanton" &&
                               atPoint.name == "Stanton Gateway" && atPoint.system == "Nyx",
                           "RR_JP_NyxCastra is the Stanton Gateway in Nyx, RR_JP_StantonMagnus the Nyx Gateway in "
                           "Stanton (got " + inNyx.name + ", " + inStanton.name + ")");
        // From Nyx to Stanton without a terminal on the way, as the log
        // wrote it: after the crossing the ship is in Stanton, at the
        // gateway there - not in a system named for the jump point
        SCMiner::GameState crossing;
        auto put = [&](const char* line) {
            SCMiner::GameState::Event event;
            if (SCMiner::GameState::parse(line, &event)) crossing.apply(event);
        };
        put("<2026-10-31T16:23:14.789Z> [Notice] <Player Selected Quantum Target - Local> [ItemNavigation][CL][31008] | "
            "NOT AUTH | ESPR_Prowler_Utility_910484762854[910484762854]|CSCItemNavigation::OnPlayerSelectedQuantumTarget|"
            "Player has selected point rs_ext_nyx-castra_jp1 as their destination, routing locally "
            "[Team_CGP4][QuantumTravel]");
        put("<2026-10-31T16:23:14.789Z> [Notice] <Calculate Route> [ItemNavigation][CL][31008] | NOT AUTH | "
            "ESPR_Prowler_Utility_910484762854[910484762854]|CSCItemNavigation::CalculateRoute|Projected Start Location "
            "is Nyx System for route to destination rs_ext_nyx-castra_jp1 [Team_CGP4][QuantumTravel]");
        put("<2026-10-31T16:25:14.999Z> [Notice] <Quantum Drive Arrived - Arrived at Final Destination> "
            "[ItemNavigation][CL][31008] | NOT AUTH | ESPR_Prowler_Utility_910484762854[910484762854]|"
            "CSCItemNavigation::OnQuantumDriveArrived|Quantum Drive has arrived at final destination "
            "[Team_CGP4][QuantumTravel]");
        const bool before = crossing.system() == "Nyx" && crossing.place() == "Stanton Gateway";
        const std::string beforeSaid = crossing.system() + ", " + crossing.place();
        put("<2026-10-31T16:28:40.008Z> [Notice] <Calculate Route> [ItemNavigation][CL][31008] | NOT AUTH | "
            "ESPR_Prowler_Utility_910484762854[910484762854]|CSCItemNavigation::CalculateRoute|Projected Start Location "
            "is Nyx Gateway for route to destination ab_collector_gas_Stanton2 [Team_CGP4][QuantumTravel]");
        allPassed &= check(before && crossing.system() == "Stanton" && crossing.place() == "Nyx Gateway",
                           "from Nyx to Stanton: at the jump point still Nyx (got " + beforeSaid +
                               "), after it Stanton at the Nyx Gateway (got " + crossing.system() + ", " +
                               crossing.place() + ")");
    }
    allPassed &= check(!placeByDestination("MISSION_QT_Quantum_Beacon_784491487948", "").known() &&
                           !placeByDestination("ObjectContainer_RestStop", "").known(),
                       "a beacon or an unnamed rest stop says nothing");
    // The state across a jump from Nyx to Pyro, as the game log writes it
    SCMiner::GameState state;
    auto feed = [&](const char* line) {
        SCMiner::GameState::Event event;
        if (SCMiner::GameState::parse(line, &event)) state.apply(event);
    };
    feed("<2026-09-11T10:27:45.903Z> Loading screen for Nyx : SC_Frontend closed after 44.25 seconds");
    feed("<2026-09-11T10:31:49.569Z> [Notice] <Calculate Route> [ItemNavigation][CL][41716] | NOT AUTH | "
         "ARGO_MOLE_820000000404[820000000404]|CSCItemNavigation::CalculateRoute|Projected Start Location is Levski "
         "for route to destination rs_ext_nyx-pyro_jp1 [Team_CGP4][QuantumTravel]");
    allPassed &= check(state.system() == "Nyx" && state.place() == "Levski",
                       "a route from Levski puts the ship at Levski (got " + state.place() + ")");
    feed("<2026-09-11T10:31:49.556Z> [Notice] <Player Selected Quantum Target - Local> [ItemNavigation][CL][41716] | "
         "NOT AUTH | ARGO_MOLE_820000000404[820000000404]|CSCItemNavigation::OnPlayerSelectedQuantumTarget|Player has "
         "selected point rs_ext_nyx-pyro_jp1 as their destination, routing locally [Team_CGP4][QuantumTravel]");
    feed("<2026-09-11T10:34:25.413Z> [Notice] <Quantum Drive Arrived - Arrived at Final Destination> "
         "[ItemNavigation][CL][41716] | NOT AUTH | ARGO_MOLE_820000000404[820000000404]|CSCItemNavigation::"
         "OnQuantumDriveArrived|Quantum Drive has arrived at final destination [Team_CGP4][QuantumTravel]");
    allPassed &= check(state.system() == "Nyx" && state.place() == "Pyro Gateway",
                       "arriving at the jump point is still this side (got " + state.system() + ", " + state.place() + ")");
    feed("<2026-09-11T10:38:03.569Z> [Notice] <Calculate Route> [ItemNavigation][CL][41716] | NOT AUTH | "
         "ARGO_MOLE_820000000404[820000000404]|CSCItemNavigation::CalculateRoute|Projected Start Location is Nyx "
         "Gateway for route to destination pyro2 [Team_CGP4][QuantumTravel]");
    allPassed &= check(state.system() == "Pyro" && state.place() == "Nyx Gateway",
                       "the gateway after the jump is the far side (got " + state.system() + ")");
    feed("<2026-09-11T10:38:03.569Z> [Notice] <Player Selected Quantum Target - Local> [ItemNavigation][CL][41716] | "
         "NOT AUTH | ARGO_MOLE_820000000404[820000000404]|CSCItemNavigation::OnPlayerSelectedQuantumTarget|Player has "
         "selected point pyro2 as their destination, routing locally [Team_CGP4][QuantumTravel]");
    feed("<2026-09-11T10:41:37.000Z> [Notice] <Quantum Drive Arrived - Arrived at Final Destination> "
         "[ItemNavigation][CL][41716] | NOT AUTH | ARGO_MOLE_820000000404[820000000404]|CSCItemNavigation::"
         "OnQuantumDriveArrived|Quantum Drive has arrived at final destination [Team_CGP4][QuantumTravel]");
    allPassed &= check(state.system() == "Pyro" && state.place() == "Monox",
                       "arriving at pyro2 puts the ship at Monox (got " + state.place() + ")");
    feed("<2026-09-11T11:00:00.000Z> [Notice] <Calculate Route> [ItemNavigation][CL][41716] | NOT AUTH | "
         "ARGO_MOLE_820000000404[820000000404]|CSCItemNavigation::CalculateRoute|Projected Start Location is Pyro "
         "for route to destination pyro1 [Team_CGP4][QuantumTravel]");
    allPassed &= check(state.system() == "Pyro" && state.place().empty() && state.inSpace(),
                       "a route from the system itself is out in space");
    feed("<2026-09-11T11:00:00.000Z> [Notice] <Calculate Route> [ItemNavigation][CL][41716] | NOT AUTH | "
         "ARGO_MOLE_820000000404[820000000404]|CSCItemNavigation::CalculateRoute|Projected Start Location is Stanton "
         "Gateway for route to destination levski_all-001 [Team_CGP4][QuantumTravel]");
    allPassed &= check(state.system() == "Pyro" && state.place() == "Stanton Gateway",
                       "a gateway on its own changes no system (got " + state.system() + ")");
    // Arriving at a jump point and then NOT crossing. The gateway on
    // this side is named after the far system, so the far system's own
    // name is the one thing it cannot prove: "Nyx Gateway" stands in
    // Pyro.
    feed("<2026-09-11T11:20:00.000Z> [Notice] <Player Selected Quantum Target - Local> [ItemNavigation][CL][41716] | "
         "NOT AUTH | ARGO_MOLE_820000000404[820000000404]|CSCItemNavigation::OnPlayerSelectedQuantumTarget|Player has "
         "selected point rs_ext_pyro-nyx_jp as their destination, routing locally [Team_CGP4][QuantumTravel]");
    feed("<2026-09-11T11:24:00.000Z> [Notice] <Quantum Drive Arrived - Arrived at Final Destination> "
         "[ItemNavigation][CL][41716] | NOT AUTH | ARGO_MOLE_820000000404[820000000404]|CSCItemNavigation::"
         "OnQuantumDriveArrived|Quantum Drive has arrived at final destination [Team_CGP4][QuantumTravel]");
    allPassed &= check(state.system() == "Pyro" && state.place() == "Nyx Gateway",
                       "the jump point to Nyx is still in Pyro (got " + state.system() + ", " + state.place() + ")");
    feed("<2026-09-11T11:30:00.000Z> [Notice] <Calculate Route> [ItemNavigation][CL][41716] | NOT AUTH | "
         "ARGO_MOLE_820000000404[820000000404]|CSCItemNavigation::CalculateRoute|Projected Start Location is Nyx "
         "Gateway for route to destination pyro2 [Team_CGP4][QuantumTravel]");
    allPassed &= check(state.system() == "Pyro" && state.place() == "Nyx Gateway",
                       "...and Nyx Gateway is where you wait for it, not where you land (got " +
                           state.system() + ")");
    allPassed &= check(!state.inSpace(), "...and a place named again is not open space any more");
    // A hop to something the map cannot place - one's own parked ship,
    // a beacon, a party member - leaves the place where it was.
    feed("<2026-09-11T11:10:00.000Z> [Notice] <Calculate Route> [ItemNavigation][CL][41716] | NOT AUTH | "
         "ARGO_MOLE_820000000404[820000000404]|CSCItemNavigation::CalculateRoute|Projected Start Location is Monox "
         "for route to destination UnattendedVehicleMarker_821192826829 [Team_CGP4][QuantumTravel]");
    feed("<2026-09-11T11:10:01.000Z> [Notice] <Player Selected Quantum Target - Local> [ItemNavigation][CL][41716] | "
         "NOT AUTH | ARGO_MOLE_820000000404[820000000404]|CSCItemNavigation::OnPlayerSelectedQuantumTarget|Player has "
         "selected point UnattendedVehicleMarker_821192826829 as their destination, routing locally [Team_CGP4][QuantumTravel]");
    feed("<2026-09-11T11:11:31.000Z> [Notice] <Quantum Drive Arrived - Arrived at Final Destination> "
         "[ItemNavigation][CL][41716] | NOT AUTH | ARGO_MOLE_820000000404[820000000404]|CSCItemNavigation::"
         "OnQuantumDriveArrived|Quantum Drive has arrived at final destination [Team_CGP4][QuantumTravel]");
    allPassed &= check(state.place() == "Monox",
                       "a hop to something unplaceable leaves the place alone (got " +
                           (state.place().empty() ? std::string("nothing") : state.place()) + ")");

    // ...but a place the ship cannot be at any more does not survive the
    // system changing: Bloom is in Pyro, so a jump to Nyx clears it.
    feed("<2026-09-11T11:12:00.000Z> [Notice] <Calculate Route> [ItemNavigation][CL][41716] | NOT AUTH | "
         "ARGO_MOLE_820000000404[820000000404]|CSCItemNavigation::CalculateRoute|Projected Start Location is Bloom "
         "for route to destination UnattendedVehicleMarker_1 [Team_CGP4][QuantumTravel]");
    allPassed &= check(state.place() == "Bloom" && state.system() == "Pyro",
                       "a route from Bloom puts the ship in Pyro");
    feed("<2026-09-11T11:13:00.000Z> Loading screen for Nyx : SC_Frontend closed after 21.00 seconds");
    allPassed &= check(state.system() == "Nyx" && state.place().empty(),
                       "...and changing system to Nyx drops Bloom, which is not in it (got " +
                           (state.place().empty() ? std::string("nothing") : state.place()) + ")");

    // ...until the moon itself streams in. The proximity sensor line is
    // the only one written on ARRIVAL, and it names the body's own
    // object container.
    feed("<2026-09-13T21:54:42.000Z> [Notice] <Calculate Route> [ItemNavigation][CL][41716] | NOT AUTH | "
         "ARGO_MOLE_820000000404[820000000404]|CSCItemNavigation::CalculateRoute|Projected Start Location is Nyx "
         "Gateway for route to destination NavPoint_Dynamic_817077013330 [Team_CGP4][QuantumTravel]");
    allPassed &= check(state.place() == "Nyx Gateway",
                       "a route to a dynamic nav point still says only where it set off from");
    feed("<2026-09-13T21:58:02.000Z> [Notice] <ProximitySensorMakingLocalHelper> Proximity sensor "
         "[DoorProximitySensorItem_Template_807238271341 - Class(DoorProximitySensorItem_Template) - "
         "Context(Streamable Immovable) - Socpak()], helper is being made in zone [pyro4 - "
         "Class(OrbitingObjectContainer) - Context(Unstreamable Immovable) - "
         "Socpak(Data/objectcontainers/pu/system/pyro/pyro4.socpak)] [Team_ActorTech][Entity]");
    allPassed &= check(state.system() == "Pyro" && state.place() == "Pyro IV",
                       "the body streaming in says where the ship landed (got " +
                           (state.place().empty() ? std::string("nothing") : state.place()) + ")");
    feed("<2026-09-13T22:31:18.000Z> [Notice] <ProximitySensorMakingLocalHelper> Proximity sensor "
         "[DoorProximitySensorItem_2x5x1_5_804698222453 - Class(DoorProximitySensorItem_2x5x1_5) - "
         "Context(Streamable Immovable) - Socpak()], helper is being made in zone [OOC_Stanton_2b_Daymar - "
         "Class(OrbitingObjectContainer) - Context(Unstreamable Immovable) - "
         "Socpak(Data/objectcontainers/pu/system/stanton/stanton2b.socpak)] [Team_ActorTech][Entity]");
    allPassed &= check(state.system() == "Stanton" && state.place() == "Daymar",
                       "...and it carries the system with it (got " + state.system() + ", " + state.place() + ")");
    {
        SCMiner::GameState::Event ev;
        SCMiner::GameState::parse(
            "<2026-09-13T22:31:18.000Z> [Notice] <ProximitySensorMakingLocalHelper> Proximity sensor [x], "
            "helper is being made in zone [Area18_central-001 - Class(ObjectContainer) - Context(Streamable "
            "Immovable) - Socpak(Data/objectcontainers/pu/loc/flagship/stanton/area18.socpak)]",
            &ev);
        allPassed &= check(ev.zone.empty(), "a zone that is not a body is no place");
    }

    // Whose lines: the navigation lines carry the ship's entity id, and the
    // log has every ship in range. Another ship's arrival between the
    // player's pick and their own must not set the place early (33 in 200
    // logs), nor may other ships' route lines move the system and the place
    // (163).
    {
        SCMiner::GameState::Event ev;
        SCMiner::GameState::parse(
            "<2026-09-27T09:16:22.155Z> [Notice] <Quantum Drive Arrived - Arrived at Final Destination> "
            "[ItemNavigation][CL][4888] | NOT AUTH | MISC_Prospector_840000000707[840000000707]|CSCItemNavigation::"
            "OnQuantumDriveArrived|Quantum Drive has arrived at final destination [Team_CGP4][QuantumTravel]", &ev);
        allPassed &= check(ev.arrived && ev.navShip == "840000000707" && !ev.playerAct &&
                               ev.stamp == "2026-09-27T09:16:22",
                           "an arrival line names its ship by id and carries its time (got " + ev.navShip + ", " +
                               ev.stamp + ")");
        SCMiner::GameState::Event pick;
        SCMiner::GameState::parse(
            "<2026-09-27T09:15:47.965Z> [Notice] <Player Selected Quantum Target - Local> [ItemNavigation][CL][4888] "
            "| NOT AUTH | MISC_Prospector_840000000707[840000000707]|CSCItemNavigation::OnPlayerSelectedQuantumTarget|"
            "Player has selected point pyro5c as their destination, routing locally [Team_CGP4][QuantumTravel]", &pick);
        allPassed &= check(pick.playerAct && pick.navShip == "840000000707" && pick.target == "pyro5c",
                           "a pick line is the player's own act in that ship");
    }
    {
        SCMiner::GameState own;
        auto feedTo = [&](const char* line) {
            SCMiner::GameState::Event event;
            if (SCMiner::GameState::parse(line, &event)) own.apply(event);
        };
        feedTo("<2026-09-27T09:15:47.965Z> [Notice] <Player Selected Quantum Target - Local> [ItemNavigation][CL][4888] "
               "| NOT AUTH | MISC_Prospector_840000000707[840000000707]|CSCItemNavigation::OnPlayerSelectedQuantumTarget|"
               "Player has selected point pyro5c as their destination, routing locally [Team_CGP4][QuantumTravel]");
        feedTo("<2026-09-27T09:15:47.966Z> [Notice] <Calculate Route> [ItemNavigation][CL][4888] | NOT AUTH | "
               "MISC_Prospector_840000000707[840000000707]|CSCItemNavigation::CalculateRoute|Projected Start Location is "
               "Ignis for route to destination pyro5c [Team_CGP4][QuantumTravel]");
        allPassed &= check(own.place() == "Ignis" && own.system() == "Pyro", "the player's own route sets off from Ignis");
        feedTo("<2026-09-27T09:16:01.000Z> [Notice] <Quantum Drive Arrived - Arrived at Final Destination> "
               "[ItemNavigation][CL][4888] | NOT AUTH | ANVL_Hornet_F7A_Mk2_800000000001[800000000001]|CSCItemNavigation::"
               "OnQuantumDriveArrived|Quantum Drive has arrived at final destination [Team_CGP4][QuantumTravel]");
        allPassed &= check(own.place() == "Ignis",
                           "another ship arriving is not the player arriving (got " + own.place() + ")");
        feedTo("<2026-09-27T09:16:10.000Z> [Notice] <Calculate Route> [ItemNavigation][CL][4888] | NOT AUTH | "
               "AEGS_Idris_P_800000000002[800000000002]|CSCItemNavigation::CalculateRoute|Projected Start Location is Nyx "
               "for route to destination levski_all-001 [Team_CGP4][QuantumTravel]");
        allPassed &= check(own.place() == "Ignis" && own.system() == "Pyro" && !own.inSpace(),
                           "another ship's route moves neither the place nor the system (got " + own.system() + ", " +
                               own.place() + ")");
        feedTo("<2026-09-27T09:16:22.155Z> [Notice] <Quantum Drive Arrived - Arrived at Final Destination> "
               "[ItemNavigation][CL][4888] | NOT AUTH | MISC_Prospector_840000000707[840000000707]|CSCItemNavigation::"
               "OnQuantumDriveArrived|Quantum Drive has arrived at final destination [Team_CGP4][QuantumTravel]");
        allPassed &= check(own.place() == "Adir", "...and the player's own arrival does (got " + own.place() + ")");
        // A new ship's first route line comes a few hundred milliseconds
        // before the line that names the player picking in it; held, it
        // counts once that line comes
        feedTo("<2026-09-27T12:37:05.503Z> [Notice] <Calculate Route> [ItemNavigation][CL][4888] | NOT AUTH | "
               "ARGO_MOLE_800000000003[800000000003]|CSCItemNavigation::CalculateRoute|Projected Start Location is Monox "
               "for route to destination pyro1 [Team_CGP4][QuantumTravel]");
        allPassed &= check(own.place() == "Adir",
                           "a route of a ship the player has not acted in waits (got " + own.place() + ")");
        feedTo("<2026-09-27T12:37:05.671Z> [Notice] <Player Selected Quantum Target - Local> [ItemNavigation][CL][4888] "
               "| NOT AUTH | ARGO_MOLE_800000000003[800000000003]|CSCItemNavigation::OnPlayerSelectedQuantumTarget|"
               "Player has selected point pyro1 as their destination, routing locally [Team_CGP4][QuantumTravel]");
        allPassed &= check(own.place() == "Monox",
                           "...and counts once the player's own line names that ship (got " + own.place() + ")");
        // The ten-minute statistics: the one body with terrain loaded
        feedTo("<2026-09-27T12:47:53.737Z>   planet cells:    0 [    0] meshes:    0 [    0] name: OOC_Stanton_3a_Lyria");
        allPassed &= check(own.place() == "Monox", "a body with no terrain loaded says nothing");
        feedTo("<2026-09-27T12:47:53.737Z>   planet cells: 1591 [16384] meshes:  117 [ 2048] name: OOC_Stanton_3b_Wala");
        allPassed &= check(own.place() == "Wala" && own.system() == "Stanton",
                           "the body with terrain loaded is where the ship is (got " + own.system() + ", " +
                               own.place() + ")");
        allPassed &= check(own.namedPlace() == "Wala" && own.namedSystem() == "Stanton" &&
                               own.namedStamp() == "2026-09-27T12:47:53",
                           "...and it is what the log last named, with its time (got " + own.namedPlace() + " " +
                               own.namedStamp() + ")");
        feedTo("<2026-09-27T12:50:00.000Z> Loading screen for Pyro : SC_Frontend closed after 21.00 seconds");
        allPassed &= check(own.namedPlace().empty() && own.namedSystem() == "Pyro" &&
                               own.namedStamp() == "2026-09-27T12:50:00",
                           "a loading screen names the system alone (got " + own.namedSystem() + ")");
    }
    // A place set by hand against what the log named since
    allPassed &= check(SCMiner::contradictsHandPlace("Wala", "Lyria", "Stanton") &&
                           SCMiner::contradictsHandPlace("Wala", "", "Pyro") &&
                           SCMiner::contradictsHandPlace("Monox", "Nyx Gateway", "Pyro"),
                       "a hand-set place is contradicted by another place, or by another system");
    allPassed &= check(!SCMiner::contradictsHandPlace("Wala", "wala", "Stanton") &&
                           !SCMiner::contradictsHandPlace("Wala", "", "Stanton") &&
                           !SCMiner::contradictsHandPlace("Wala", "", "") &&
                           !SCMiner::contradictsHandPlace("Nowhere Special", "Lyria", "Stanton"),
                       "...and not by itself, by its own system, by nothing, or when the tables do not know it");
}

void checkRockPlace(bool& allPassed) {
    // The place a rock scan is sent with (rockPlace): a place of the ore
    // tables where ships mine, or nothing - never the station, gateway or
    // cluster the header may name. By name first...
    {
        using SCMiner::RockPlaceState;
        auto rockAt = [](const std::string& place,
                         RockPlaceState::Terrain terrain = RockPlaceState::Terrain::Unknown) {
            RockPlaceState state;
            state.place = place;
            state.terrain = terrain;
            return SCMiner::rockPlace(state);
        };
        auto said = [](const std::string& place) { return place.empty() ? std::string("nothing") : place; };
        // ...each station by what lies around it
        const std::pair<const char*, const char*> AROUND[] = {
            {"Levski", "Nyx - Glaciem Ring"},
            {"Grim HEX", "Stanton - Yela Asteroid Belt"},
            {"People's Service Station Alpha", "Nyx - Keeger Belt"},
            {"People's Service Station Delta", "Nyx - Keeger Belt"},
            {"People's Service Station Lambda", "Nyx - Keeger Belt"},
            {"People's Service Station Theta", "Nyx - Keeger Belt"},
            {"Lorville", "Stanton - Hurston"},
            {"New Babbage", "Stanton - microTech"}};
        for (const auto& [station, around] : AROUND) {
            allPassed &= check(rockAt(station) == around, std::string("a rock by ") + station + " is in " + around +
                                                              " (got " + said(rockAt(station)) + ")");
        }
        allPassed &= check(rockAt("Checkmate").empty() && rockAt("Gaslight").empty() && rockAt("Ruin Station").empty(),
                           "a rock by a Pyro rest stop has its Lagrange point's place, which the tables do not list - "
                           "and one by a station in low orbit none (got " + said(rockAt("Checkmate")) + ")");
        // ...a body, belt or ring as the header spells it
        allPassed &= check(rockAt("Monox") == "Pyro - Monox" && rockAt("Pyro I") == "Pyro - Pyro I" &&
                               rockAt("Daymar") == "Stanton - Daymar" && rockAt("Terminus Ring") == "Pyro - Terminus Ring" &&
                               rockAt("Glaciem Ring") == "Nyx - Glaciem Ring" && rockAt("Keeger Belt") == "Nyx - Keeger Belt",
                           "a rock on a body, in a belt or a ring has the header's place: Pyro - Monox, not Pyro II "
                           "(Monox) (got " + said(rockAt("Monox")) + ")");
        allPassed &= check(rockAt("Magda\xC2\xA0") == "Stanton - Magda" && rockAt("Ariel") == "Stanton - Arial",
                           "...Magda with the no-break space some routes give it, and Arial by the engine's \"Ariel\" "
                           "(got " + said(rockAt("Magda\xC2\xA0")) + ", " + said(rockAt("Ariel")) + ")");
        allPassed &= check(rockAt("Crusader").empty() && rockAt("ArcCorp").empty() && rockAt("Pyro V").empty(),
                           "...and none on a body the tables have no ship rocks for");
        // ...a Lagrange point by the tables' group whose note lists it
        allPassed &= check(rockAt("HUR-L1") == "Stanton - Lagrange A" && rockAt("HUR L2") == "Stanton - Lagrange F" &&
                               rockAt("CRU-L1 Ambitious Dream Station") == "Stanton - Lagrange E" &&
                               rockAt("MIC L4") == "Stanton - Lagrange D",
                           "a rock at a Lagrange point is in its group of the tables: HUR-L1 Lagrange A (got " +
                               said(rockAt("HUR-L1")) + ")");
        allPassed &= check(rockAt("PYR2 L4").empty() && rockAt("PYR5 L2").empty(),
                           "...and nowhere at a point of Pyro's, which no group of the tables lists (got " +
                               said(rockAt("PYR2 L4")) + ")");
        // ...and nothing else
        const char* const NOWHERE[] = {"Area18", "Orison", "Everus Harbor", "Seraphim Station", "Port Tressler",
                                       "Baijini Point", "QV Breaker Station", "Stanton Gateway", "Nyx Gateway",
                                       "Stanton-Pyro Jump Point", "Asteroid Cluster", "Keeger Belt Cluster",
                                       "RAB-CHARLIE", "OM-3", "<= UNINITIALIZED =>", "Stanton", ""};
        std::string somewhere;
        for (const char* place : NOWHERE) {
            if (!rockAt(place).empty()) somewhere += std::string(somewhere.empty() ? "" : ", ") + place;
        }
        allPassed &= check(somewhere.empty(), "a rock by another station or city, a gateway, a jump point, an "
                                              "Asteroid Cluster, a name the tables do not know, a system alone or "
                                              "open space has no place (got one at: " + said(somewhere) + ")");
        // ...under way, or after arriving where the log has no name
        RockPlaceState away;
        away.place = "Monox";
        away.travelling = true;
        RockPlaceState lost;
        lost.place = "Levski";
        lost.unnamed = true;
        allPassed &= check(SCMiner::rockPlace(away).empty() && SCMiner::rockPlace(lost).empty(),
                           "...nor under way from Monox, or after an arrival without a name beside Levski");
        // ...Yela by its terrain: the belt lies in the moon's own container
        allPassed &= check(rockAt("Yela").empty() && rockAt("Yela", RockPlaceState::Terrain::Loaded) == "Stanton - Yela" &&
                               rockAt("Yela", RockPlaceState::Terrain::None) == "Stanton - Yela Asteroid Belt",
                           "a rock at Yela is on the moon with its terrain loaded, in the belt after a round of "
                           "statistics with none, and nowhere before either");
        // ...and a place set by hand when it is one of the tables'
        allPassed &= check(SCMiner::rockPlaceByHand("Wala") == "Stanton - Wala" &&
                               SCMiner::rockPlaceByHand("Yela") == "Stanton - Yela" &&
                               SCMiner::rockPlaceByHand("HUR-L3") == "Stanton - Lagrange E" &&
                               SCMiner::rockPlaceByHand("Grim HEX") == "Stanton - Yela Asteroid Belt" &&
                               SCMiner::rockPlaceByHand("Asteroid clusters") == "Pyro - Asteroid clusters" &&
                               SCMiner::rockPlaceByHand("Nowhere Special").empty() &&
                               SCMiner::rockPlaceByHand("Area18").empty(),
                           "a place set by hand goes with a rock when the tables have it (got " +
                               said(SCMiner::rockPlaceByHand("HUR-L3")) + " for HUR-L3)");
    }
    // ...then off the log, line by line, on lines as the game writes them
    {
        SCMiner::GameState rock;
        auto feedRock = [&](const std::string& line) {
            SCMiner::GameState::Event event;
            if (SCMiner::GameState::parse(line, &event)) rock.apply(event);
        };
        auto said = [](const std::string& place) { return place.empty() ? std::string("nothing") : place; };
        const std::string PICK = "[Notice] <Player Selected Quantum Target - Local> [ItemNavigation][CL][41716] | NOT AUTH "
                                 "| MISC_Prospector_830000000101[830000000101]|CSCItemNavigation::"
                                 "OnPlayerSelectedQuantumTarget|Player has selected point ";
        const std::string PICKED = " as their destination, routing locally [Team_CGP4][QuantumTravel]";
        const std::string ROUTE = "[Notice] <Calculate Route> [ItemNavigation][CL][41716] | NOT AUTH | "
                                  "MISC_Prospector_830000000101[830000000101]|CSCItemNavigation::CalculateRoute|"
                                  "Projected Start Location is ";
        const std::string ARRIVED = "[Notice] <Quantum Drive Arrived - Arrived at Final Destination> [ItemNavigation]"
                                    "[CL][41716] | NOT AUTH | MISC_Prospector_830000000101[830000000101]|"
                                    "CSCItemNavigation::OnQuantumDriveArrived|Quantum Drive has arrived at final "
                                    "destination [Team_CGP4][QuantumTravel]";
        const std::string TERMINAL = "[Notice] <RequestLocationInventory> Player[<player>] requested inventory for "
                                     "Location[";
        const std::string TEAM = "] [Team_CoreGameplayFeatures][Inventory]";
        auto cells = [&](const char* stamp, const char* body, int count) {
            char text[200];
            std::snprintf(text, sizeof(text), "<%s>   planet cells: %4d [%5d] meshes:    0 [    0] name: %s", stamp,
                          count, count > 0 ? 16384 : 0, body);
            feedRock(text);
        };
        // A login at Levski, out of the station into the ring: no line
        // in between, and the ring it is
        feedRock("<2026-10-29T14:50:29.000Z> Loading screen for Nyx : SC_Frontend closed after 21.00 seconds");
        const std::string spawned = rock.rockPlace();
        feedRock("<2026-10-29T14:50:30.000Z> " + TERMINAL + "Nyx_Levski" + TEAM);
        feedRock("<2026-10-29T14:52:47.570Z> [Notice] <SHUDEvent_OnNotification> Added notification \"Leaving "
                 "Armistice Zone - Caution Advised: \" [6] to queue. New queue size: 2, MissionId: "
                 "[00000000-0000-0000-0000-000000000000], ObjectiveId: [] [Team_CoreGameplayFeatures][Missions][Comms]");
        allPassed &= check(spawned.empty() && rock.rockPlace() == "Nyx - Glaciem Ring" && rock.place() == "Levski",
                           "spawned at Levski and out into the ring: no place before the terminal, then the Glaciem "
                           "Ring - the header still at Levski (got " + said(rock.rockPlace()) + ")");
        {
            // ...and the spawn's terminal line written while a long
            // loading screen was still up - 54 s before one up 138.73 s
            // (17 Nov): the ring all the same; a line from before the
            // screen came up says nothing about the spawn
            SCMiner::GameState spawn;
            auto feedSpawn = [&](const std::string& line) {
                SCMiner::GameState::Event event;
                if (SCMiner::GameState::parse(line, &event)) spawn.apply(event);
            };
            feedSpawn("<2026-11-17T14:26:03.571Z> " + TERMINAL + "Nyx_Levski" + TEAM);
            feedSpawn("<2026-11-17T14:26:57.043Z> Loading screen for Nyx : SC_Frontend closed after 138.73 seconds");
            const std::string during = spawn.rockPlace();
            feedSpawn("<2026-11-17T14:40:00.000Z> Loading screen for Nyx : SC_Frontend closed after 45.02 seconds");
            allPassed &= check(during == "Nyx - Glaciem Ring" && spawn.rockPlace().empty() && spawn.place() == "Levski",
                               "a terminal line written while the loading screen was still up is the spawn's: the "
                               "ring; one from before the screen came up is not (got " + said(during) + ", " +
                                   said(spawn.rockPlace()) + ")");
        }
        // A contract's coordinates from there: a pick, a nav point without
        // a name - the geodes of a QV Breaker Station, not the ring
        feedRock("<2026-10-29T15:00:00.000Z> " + PICK + "NavPoint_Dynamic_830000000202" + PICKED);
        feedRock("<2026-10-29T15:00:00.001Z> " + ROUTE + "Levski for route to destination NavPoint_Dynamic_830000000202 "
                 "[Team_CGP4][QuantumTravel]");
        const std::string picked = rock.rockPlace();
        feedRock("<2026-10-29T15:03:10.000Z> " + ARRIVED);
        allPassed &= check(picked.empty() && rock.rockPlace().empty() && rock.place() == "Levski",
                           "...a pick from Levski and the arrival at a nav point: no place on the way or after, with "
                           "the header still at Levski (got " + said(picked) + ", " + said(rock.rockPlace()) + ")");
        // ...a round of statistics says nothing there, and a terminal of a
        // code without a name neither
        feedRock("<2026-10-29T15:08:00.000Z> PHYSICS INSTANCE STATS BEGIN 3");
        cells("2026-10-29T15:08:00.000Z", "OOC_Stanton_2c_Yela", 0);
        feedRock("<2026-10-29T15:08:00.001Z> PHYSICS INSTANCE STATS END");
        const std::string round = rock.rockPlace();
        feedRock("<2026-10-29T15:10:00.000Z> " + TERMINAL + "Nyx_Kaboos" + TEAM);
        allPassed &= check(round.empty() && rock.rockPlace().empty(),
                           "...and none after a round of statistics or at a terminal the app has no name for (got " +
                               said(round) + ", " + said(rock.rockPlace()) + ")");
        // ...until the next place line: back at Levski's terminals
        feedRock("<2026-10-29T15:30:00.000Z> " + TERMINAL + "Nyx_Levski" + TEAM);
        allPassed &= check(rock.rockPlace() == "Nyx - Glaciem Ring",
                           "...until a place line: back at Levski, the ring again (got " + said(rock.rockPlace()) + ")");
        // A pick that ends without an arrival line, at Levski's terminal
        // (6 November: picked Levski from the ring, docked, mined again)
        feedRock("<2026-11-06T17:53:34.000Z> " + PICK + "levski_all-001" + PICKED);
        feedRock("<2026-11-06T17:53:34.001Z> " + ROUTE + "Nyx System for route to destination levski_all-001 "
                 "[Team_CGP4][QuantumTravel]");
        const std::string toLevski = rock.rockPlace();
        feedRock("<2026-11-06T17:54:32.000Z> " + TERMINAL + "Nyx_Levski" + TEAM);
        allPassed &= check(toLevski.empty() && rock.rockPlace() == "Nyx - Glaciem Ring",
                           "...a pick from open space has none, and Levski's terminal without an arrival line ends it "
                           "(got " + said(toLevski) + ", " + said(rock.rockPlace()) + ")");
        // An Asteroid Cluster in Nyx says nothing: the Glaciem or the Keeger
        feedRock("<2026-11-06T18:20:00.000Z> " + ROUTE + "Asteroid Cluster for route to destination levski_all-001 "
                 "[Team_CGP4][QuantumTravel]");
        allPassed &= check(rock.place() == "Asteroid Cluster" && rock.rockPlace().empty(),
                           "a route from an Asteroid Cluster in Nyx: no place for a rock (got " +
                               said(rock.rockPlace()) + ")");
        // Grim HEX: Yela's belt
        feedRock("<2026-09-21T18:23:35.000Z> " + TERMINAL + "GrimHEX" + TEAM);
        allPassed &= check(rock.rockPlace() == "Stanton - Yela Asteroid Belt",
                           "a terminal at Grim HEX: Yela's belt (got " + said(rock.rockPlace()) + ")");
        // Star Citizen 5.0 (build 13215521, 17 November 2026): a login and a
        // respawn at People's Service Station Theta, whose terminals write
        // AsteroidClusterBase_Nyx_Social_Keeger_003 - the Keeger Belt it
        // stands in, whichever station the number is. Before, the login had
        // no place for three minutes, and after the respawn the place stayed
        // Nyx I, where the ship was lost. Lines as that log writes them,
        // the player's name taken out.
        [&] {
            SCMiner::GameState keeger;
            auto feedKeeger = [&](const std::string& line) {
                SCMiner::GameState::Event event;
                if (SCMiner::GameState::parse(line, &event)) keeger.apply(event);
            };
            const std::string STATION = "AsteroidClusterBase_Nyx_Social_Keeger_003";
            feedKeeger("<2026-11-17T23:15:55.294Z> " + TERMINAL + STATION + TEAM);
            feedKeeger("<2026-11-17T23:15:55.757Z> Loading screen for Nyx : SC_Frontend closed after 46.47 seconds");
            const std::string login = keeger.place(), loginRock = keeger.rockPlace();
            feedKeeger("<2026-11-17T23:25:00.000Z> PHYSICS INSTANCE STATS BEGIN 7");
            feedKeeger("<2026-11-17T23:25:00.000Z>   planet cells:   70 [16384] meshes:    0 [    0] name: nyx1");
            feedKeeger("<2026-11-17T23:25:00.001Z> PHYSICS INSTANCE STATS END");
            const std::string out = keeger.place();
            feedKeeger("<2026-11-17T23:28:07.123Z> " + TERMINAL + STATION + TEAM);
            allPassed &= check(login == "Keeger Belt" && loginRock == "Nyx - Keeger Belt" && out == "Nyx I" &&
                                   keeger.place() == "Keeger Belt" && keeger.rockPlace() == "Nyx - Keeger Belt",
                               "5.0's terminals at a People's Service Station are the Keeger Belt's, at the login and "
                               "after Nyx I (got " + said(login) + " / " + said(loginRock) + ", " + said(out) + ", " +
                                   said(keeger.place()) + " / " + said(keeger.rockPlace()) + ")");
        }();
        // Where People's Service Station Delta stands depends on the game:
        // in the Keeger Belt with the other three until 4.10, at the new
        // Lagrange point Nyx I L1 in 5.0 (its segment taken out of the belt,
        // the station rs_asmbl_keeger_02 in lagrangepoints/nyx1_l1.socpak),
        // which no ore table lists. The log's header says which game; a log
        // without one reads as 4.10.
        [&] {
            const std::string FIVE = "<2026-11-17T23:13:28.643Z> [Trace] @env_session:  'ptu-sc-alpha-500-13215521'";
            const std::string TEN = "<2026-11-15T20:32:28.000Z> [Trace] @env_session:  'pub-sc-alpha-4103-13165946'";
            struct Seen {
                std::string place, rock;
                int generation;
            };
            auto replay = [&](const std::string& header, const std::vector<std::string>& lines) {
                SCMiner::GameState gs;
                auto feed = [&](const std::string& line) {
                    SCMiner::GameState::Event event;
                    if (SCMiner::GameState::parse(line, &event)) gs.apply(event);
                };
                if (!header.empty()) feed(header);
                for (const std::string& line : lines) feed(line);
                return Seen{gs.place(), gs.rockPlace(), gs.generation()};
            };
            auto seen = [&](const Seen& s) { return said(s.place) + " / " + said(s.rock); };
            auto terminal = [&](const char* code) {
                return std::vector<std::string>{"<2026-11-17T23:17:34.000Z> " + TERMINAL + code + TEAM};
            };
            const Seen delta5 = replay(FIVE, terminal("AsteroidClusterBase_Nyx_Social_Keeger_002"));
            const Seen delta4 = replay(TEN, terminal("AsteroidClusterBase_Nyx_Social_Keeger_002"));
            const Seen delta0 = replay("", terminal("AsteroidClusterBase_Nyx_Social_Keeger_002"));
            const Seen theta5 = replay(FIVE, terminal("AsteroidClusterBase_Nyx_Social_Keeger_003"));
            allPassed &= check(delta5.generation == 5 && delta4.generation == 4 && delta0.generation == 0 &&
                                   delta5.place == "Nyx I L1" && delta5.rock.empty() && delta4.place == "Keeger Belt" &&
                                   delta4.rock == "Nyx - Keeger Belt" && delta0.place == "Keeger Belt" &&
                                   theta5.place == "Keeger Belt" && theta5.rock == "Nyx - Keeger Belt",
                               "Delta's terminals: Nyx I L1 in 5.0, the Keeger Belt in 4.10 and in a log without its "
                               "header; Theta's the belt in 5.0 (got " + seen(delta5) + ", " + seen(delta4) + ", " +
                                   seen(delta0) + ", " + seen(theta5) + ")");
            // ...a route from Delta, and a quantum jump to its marker
            const std::vector<std::string> route = {"<2026-11-17T23:19:09.000Z> " + ROUTE +
                                                    "People's Service Station Delta for route to destination "
                                                    "876473592184 [Team_CGP4][QuantumTravel]"};
            const Seen from5 = replay(FIVE, route), from4 = replay(TEN, route);
            const std::vector<std::string> jump = {"<2026-11-17T23:20:00.000Z> " + PICK + "rs_asmbl_keeger_02" + PICKED,
                                                   "<2026-11-17T23:22:00.000Z> " + ARRIVED};
            const Seen at5 = replay(FIVE, jump), at4 = replay(TEN, jump);
            allPassed &= check(from5.place == "People's Service Station Delta" && from5.rock.empty() &&
                                   from4.rock == "Nyx - Keeger Belt" && at5.place == "Nyx I L1" && at5.rock.empty() &&
                                   at4.place == "Keeger Belt" && at4.rock == "Nyx - Keeger Belt",
                               "a route from Delta and a jump to its marker: Nyx I L1's (no table) in 5.0, the Keeger "
                               "Belt's in 4.10 (got " + seen(from5) + ", " + seen(from4) + ", " + seen(at5) + ", " +
                                   seen(at4) + ")");
        }();
        // 5.0 builds Nyx I's settlements as zones of their own inside the
        // planet's container, and from the approach on their lines say the
        // ship is at Nyx I: after a quantum jump from People's Service
        // Station Theta to a spot on Nyx I (18 Nov 2026) the place stayed the
        // station for 7 min 45 s, until the statistics named nyx1. Lines as
        // that log writes them; a zone of another class, or of a container
        // that is no body's, says nothing.
        [&] {
            SCMiner::GameState gs;
            auto feed = [&](const std::string& line) {
                SCMiner::GameState::Event event;
                if (SCMiner::GameState::parse(line, &event)) gs.apply(event);
            };
            const std::string HELPER =
                "[Notice] <ProximitySensorMakingLocalHelper> Proximity sensor [DoorProximitySensorItem_2x5x1_5_"
                "AlwaysTriggerOnEnterHACK_876479666777 - Class(DoorProximitySensorItem_2x5x1_5_AlwaysTriggerOnEnterHACK) "
                "- Context(Streamable Immovable) - Socpak(Data/objectcontainers/pu/loc/mod/outpost/ht_a/habitation/"
                "ht_a_habitation_occu_003_default_int_001.socpak)] is creating a local helper for cross-zone "
                "detection. Master zone is [StreamingSOC_ht_a_habitation_occu_003_default_int_comp_001 - "
                "Class(ObjectContainer) - Context(Streamable Movable) - Socpak(Data/objectcontainers/pu/loc/mod/"
                "outpost/ht_a/habitation/ht_a_habitation_occu_003_default_int_comp_001.socpak)], helper is being "
                "made in zone [";
            const std::string GATEWAY = "] [Team_CoreGameplayFeatures][Gateway]";
            feed("<2026-11-17T23:13:28.643Z> [Trace] @env_session:  'ptu-sc-alpha-500-13215521'");
            feed("<2026-11-17T23:28:07.123Z> " + TERMINAL + "AsteroidClusterBase_Nyx_Social_Keeger_003" + TEAM);
            feed("<2026-11-17T23:31:26.000Z> " + PICK + "876476846616" + PICKED);
            feed("<2026-11-17T23:31:26.001Z> " + ROUTE +
                 "People's Service Station Theta for route to destination 876476846616 [Team_CGP4][QuantumTravel]");
            const std::string away = gs.place();
            feed("<2026-11-17T23:35:10.000Z> " + HELPER +
                 "StreamingSOC_ht_a_habitation_occu_003_default_int_comp_001 - Class(ObjectContainer) - Context("
                 "Streamable Movable) - Socpak(Data/objectcontainers/pu/loc/mod/outpost/ht_a/habitation/"
                 "ht_a_habitation_occu_003_default_int_comp_001.socpak)" + GATEWAY);
            feed("<2026-11-17T23:35:12.000Z> " + HELPER +
                 "cluster_ht_a_xs_001_remote (Green Preserve) - Class(BaseLocationTemplate) - Context(Streamable "
                 "Movable) - Socpak(Data/objectcontainers/pu/system/nyx/lagrangepoints/nyx1_l1.socpak)" + GATEWAY);
            const std::string still = gs.place();
            feed("<2026-11-17T23:35:18.000Z> " + HELPER +
                 "cluster_ht_a_xs_001_remote (Green Preserve) - Class(BaseLocationTemplate) - Context(Streamable "
                 "Movable) - Socpak(Data/objectcontainers/pu/system/nyx/nyx1.socpak)" + GATEWAY);
            allPassed &= check(away == "People's Service Station Theta" && still == away && gs.place() == "Nyx I" &&
                                   gs.system() == "Nyx",
                               "5.0: a settlement's zone in Nyx I's own container is Nyx I, on the approach from "
                               "the station; a door's zone and a container no body's are nothing (got " + said(away) +
                                   ", " + said(still) + ", " + said(gs.place()) + ")");
        }();
        // Yela itself, as a route out of Grim HEX starts: neither moon nor
        // belt until the statistics say which. A round begun before that
        // place line is not a whole one since, and a round without bodies
        // (before the universe loads) says nothing.
        feedRock("<2026-09-21T18:28:07.000Z> PHYSICS INSTANCE STATS BEGIN 4");
        feedRock("<2026-09-21T18:28:07.000Z> " + ROUTE + "Yela for route to destination MISSION_QT_Quantum_Beacon_1 "
                 "[Team_CGP4][QuantumTravel]");
        const std::string fromYela = rock.rockPlace();
        cells("2026-09-21T18:28:07.000Z", "OOC_Stanton_2c_Yela", 0);
        cells("2026-09-21T18:28:07.000Z", "OOC_Stanton_2b_Daymar", 0);
        feedRock("<2026-09-21T18:28:07.001Z> PHYSICS INSTANCE STATS END");
        const std::string halfRound = rock.rockPlace();
        feedRock("<2026-09-21T18:30:00.000Z> PHYSICS INSTANCE STATS BEGIN 5");
        feedRock("<2026-09-21T18:30:00.001Z> PHYSICS INSTANCE STATS END");
        const std::string noBodies = rock.rockPlace();
        feedRock("<2026-09-21T18:38:07.000Z> PHYSICS INSTANCE STATS BEGIN 6");
        cells("2026-09-21T18:38:07.000Z", "OOC_Stanton_2c_Yela", 0);
        cells("2026-09-21T18:38:07.000Z", "OOC_Stanton_2b_Daymar", 0);
        feedRock("<2026-09-21T18:38:07.001Z> PHYSICS INSTANCE STATS END");
        allPassed &= check(rock.place() == "Yela" && fromYela.empty() && halfRound.empty() && noBodies.empty() &&
                               rock.rockPlace() == "Stanton - Yela Asteroid Belt",
                           "at Yela no place for a rock until a whole round of statistics since passed without "
                           "terrain - then Yela's belt (got " + said(fromYela) + ", " + said(halfRound) + ", " +
                               said(noBodies) + ", " + said(rock.rockPlace()) + ")");
        // ...an arrival at the moon starts over, and its terrain loaded
        // says the moon
        feedRock("<2026-09-21T18:45:00.000Z> " + PICK + "OOC_Stanton_2c_Yela" + PICKED);
        feedRock("<2026-09-21T18:47:38.000Z> " + ARRIVED);
        const std::string atYela = rock.rockPlace();
        feedRock("<2026-09-21T18:48:07.000Z> PHYSICS INSTANCE STATS BEGIN 7");
        cells("2026-09-21T18:48:07.000Z", "OOC_Stanton_2c_Yela", 317);
        const std::string moon = rock.rockPlace();
        cells("2026-09-21T18:48:07.000Z", "OOC_Stanton_2b_Daymar", 0);
        feedRock("<2026-09-21T18:48:07.001Z> PHYSICS INSTANCE STATS END");
        allPassed &= check(atYela.empty() && moon == "Stanton - Yela" && rock.rockPlace() == "Stanton - Yela",
                           "...an arrival at the moon has none, its terrain loaded the moon (got " + said(atYela) +
                               ", " + said(rock.rockPlace()) + ")");
        // Another body's terrain: that body, as the header has it
        cells("2026-09-21T19:08:07.000Z", "OOC_Stanton_2b_Daymar", 125);
        allPassed &= check(rock.place() == "Daymar" && rock.rockPlace() == "Stanton - Daymar",
                           "terrain loaded on Daymar: a rock there is on Daymar (got " + said(rock.rockPlace()) + ")");
        // A rest stop at a Lagrange point: the point's group of the tables
        feedRock("<2026-09-21T19:30:00.000Z> " + TERMINAL + "RR_HUR_L1" + TEAM);
        allPassed &= check(rock.place() == "HUR-L1" && rock.rockPlace() == "Stanton - Lagrange A",
                           "a terminal at HUR-L1: Lagrange A for a rock, HUR-L1 in the header (got " +
                               said(rock.rockPlace()) + ")");
        // Under way, before the drive's arrival line: the place set off
        // from is behind the ship
        feedRock("<2026-09-21T19:40:00.000Z> " + PICK + "OOC_Stanton_2b_Daymar" + PICKED);
        feedRock("<2026-09-21T19:40:00.001Z> " + ROUTE + "HUR-L1 Green Glade Station for route to destination "
                 "OOC_Stanton_2b_Daymar [Team_CGP4][QuantumTravel]");
        allPassed &= check(rock.place() == "HUR-L1" && rock.rockPlace().empty(),
                           "...and none from the pick on, the route's own start included (got " +
                               said(rock.rockPlace()) + ")");
        // Monox, as on 12 November: Checkmate, a pick, the arrival
        feedRock("<2026-11-12T10:50:00.000Z> " + TERMINAL + "RR_P2_L4" + TEAM);
        const std::string checkmate = rock.rockPlace();
        feedRock("<2026-11-12T10:55:08.000Z> " + PICK + "pyro2" + PICKED);
        feedRock("<2026-11-12T10:55:08.001Z> " + ROUTE + "Checkmate for route to destination pyro2 "
                 "[Team_CGP4][QuantumTravel]");
        const std::string toMonox = rock.rockPlace();
        feedRock("<2026-11-12T10:56:15.000Z> " + ARRIVED);
        allPassed &= check(checkmate.empty() && toMonox.empty() && rock.rockPlace() == "Pyro - Monox",
                           "Checkmate has no place for a rock, nor the way to Monox; Monox has Pyro - Monox (got " +
                               said(checkmate) + ", " + said(toMonox) + ", " + said(rock.rockPlace()) + ")");
        // A spawn: nothing until a place line says where
        feedRock("<2026-11-12T12:29:41.000Z> Loading screen for Pyro : SC_Frontend closed after 21.00 seconds");
        allPassed &= check(rock.rockPlace().empty() && rock.place() == "Monox",
                           "a loading screen leaves the header's place, but a rock none until a place line (got " +
                               said(rock.rockPlace()) + ")");
        // Out of quantum travel in the Aaron Halo: the drive writes its
        // arrival there as at the end (Orison to Wala, 22 November 2026
        // 00:49), and the game leaves the ship in Stanton's open space.
        // 30 seconds on, the place is the Halo; a ship streamed into its
        // moon within them is there. A route that does not cross the belt
        // arrives at once, and so does one whose L-point took the ship in
        // before the line.
        {
            const std::string MOVED = "[Notice] <Update Inventory Location> Player [<player>] is changing "
                                      "location. Landing [0] -> [0]. Location [";
            const std::string PENDING = "]. Pending [0] [Team_CoreGameplayFeatures][Inventory]";
            const std::string OPEN = "1902223495", CRUSADER = "2493660041", WALA = "1569897220";
            auto moved = [&](const std::string& stamp, const std::string& from, const std::string& to) {
                feedRock("<" + stamp + "> " + MOVED + from + "] -> [" + to + PENDING);
            };
            auto stats = [&](const std::string& stamp) { feedRock("<" + stamp + "> PHYSICS INSTANCE STATS BEGIN 2"); };
            feedRock("<2026-11-21T23:46:05.471Z> " + PICK + "OOC_Stanton_3b_Wala" + PICKED);
            feedRock("<2026-11-21T23:46:05.472Z> " + ROUTE + "Orison for route to destination OOC_Stanton_3b_Wala "
                     "[Team_CGP4][QuantumTravel]");
            moved("2026-11-21T23:46:29.729Z", "1105811199", CRUSADER);
            moved("2026-11-21T23:46:58.403Z", CRUSADER, OPEN);
            feedRock("<2026-11-21T23:49:11.245Z> " + ARRIVED);
            const std::string held = rock.place(), heldRock = rock.rockPlace(), heldTarget = rock.target();
            stats("2026-11-21T23:49:40.000Z");
            const std::string early = rock.place();
            stats("2026-11-21T23:49:42.000Z");
            const std::string halo = rock.place(), haloRock = rock.rockPlace();
            // ...a route from there, out in open space, leaves it the Halo
            feedRock("<2026-11-22T00:20:00.000Z> " + PICK + "OOC_Stanton_3b_Wala" + PICKED);
            feedRock("<2026-11-22T00:20:00.001Z> " + ROUTE + "Stanton System for route to destination "
                     "OOC_Stanton_3b_Wala [Team_CGP4][QuantumTravel]");
            const std::string plotted = rock.place();
            // ...and the drive arriving at Wala, the moon streaming in 5 s on
            feedRock("<2026-11-22T00:22:00.000Z> " + ARRIVED);
            const std::string beforeMoon = rock.place();
            moved("2026-11-22T00:22:05.000Z", OPEN, WALA);
            allPassed &= check(held == "Orison" && heldRock.empty() && heldTarget == "OOC_Stanton_3b_Wala" &&
                                   early == "Orison" && halo == "Aaron Halo" &&
                                   haloRock == "Stanton - Aaron Halo" && plotted == "Aaron Halo" &&
                                   beforeMoon == "Aaron Halo" && rock.place() == "Wala" && rock.target().empty(),
                               "out of quantum travel in the Aaron Halo: the arrival line held, the Halo 30 s on, "
                               "kept while a route is plotted from there, Wala once its moon streams in (got " +
                                   said(held) + ", " + said(early) + ", " + said(halo) + " / " + said(haloRock) +
                                   ", " + said(plotted) + ", " + said(beforeMoon) + ", " + said(rock.place()) + ")");
            // A real arrival through the belt, Wala to Crusader: there 4 s after the line
            feedRock("<2026-11-22T01:00:00.000Z> " + PICK + "OOC_Stanton_2_Crusader" + PICKED);
            feedRock("<2026-11-22T01:00:00.001Z> " + ROUTE + "Wala for route to destination OOC_Stanton_2_Crusader "
                     "[Team_CGP4][QuantumTravel]");
            moved("2026-11-22T01:00:20.000Z", WALA, OPEN);
            feedRock("<2026-11-22T01:03:00.000Z> " + ARRIVED);
            const std::string onTheWay = rock.place();
            moved("2026-11-22T01:03:04.000Z", OPEN, CRUSADER);
            const std::string crusader = rock.place();
            // ...from Crusader to Daymar, inside the belt: at once
            feedRock("<2026-11-22T01:10:00.000Z> " + PICK + "OOC_Stanton_2b_Daymar" + PICKED);
            feedRock("<2026-11-22T01:10:00.001Z> " + ROUTE + "Crusader for route to destination "
                     "OOC_Stanton_2b_Daymar [Team_CGP4][QuantumTravel]");
            moved("2026-11-22T01:10:30.000Z", CRUSADER, OPEN);
            feedRock("<2026-11-22T01:11:00.000Z> " + ARRIVED);
            allPassed &= check(onTheWay == "Wala" && crusader == "Crusader" && rock.place() == "Daymar",
                               "a real arrival through the belt: the place once the ship streams in; within it at "
                               "once (got " + said(onTheWay) + ", " + said(crusader) + ", " + said(rock.place()) +
                                   ")");
        }
    }
}

}  // namespace selftest_detail
