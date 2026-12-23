// The self-test of the game's texts: the marks filled in, the file put together, whose
// file it is, user.cfg, and a file out of an archive like Data.p4k.
#include "SelfTestSupport.h"

namespace selftest_detail {

namespace {

// Someone else's global.ini - a language pack - while Bedrock's file is ticked on and off, in the channel folder
// checkGameTexts made (its Data.p4k, user.cfg set to english, no global.ini): put aside in its own folder as
// global.ini.before-bedrock and back; the newest pack saved; never one over another; nothing written where the
// pack cannot be renamed; a game in another language left alone
void checkGameTextPacks(bool& allPassed, const std::filesystem::path& channel) {
    using SCMiner::GameTexts;
    const std::filesystem::path folder = channel / "Data" / "localization" / "english";
    const std::filesystem::path place = folder / "global.ini";
    const std::filesystem::path saved = folder / (std::string("global.ini") + GameTexts::SAVED_PACK);
    const std::vector<bool> none(SCMiner::CRAFT_BLUEPRINT_COUNT);
    const std::string pack = "\xEF\xBB\xBFpack_key=A pack\r\n", newer = "\xEF\xBB\xBFpack_key=The pack, updated\r\n";
    std::error_code ec;
    auto there = [](const std::filesystem::path& p) {
        std::error_code e;
        return std::filesystem::exists(p, e);
    };

    const GameTexts::Outcome alone = GameTexts::write(channel, none);
    const bool aloneOurs = GameTexts::isOurs(readFile(place));
    GameTexts::remove(channel);
    allPassed &= check(alone.written && aloneOurs && !there(saved) && !there(place),
                       "Bedrock's language file with no pack there saves nothing, and goes again");

    writeFile(place, pack);
    const GameTexts::Outcome ticked = GameTexts::write(channel, none);
    const bool packSaved = readFile(saved) == pack && GameTexts::isOurs(readFile(place));
    writeFile(place, newer);   // the pack's updater, while Bedrock's file is on
    GameTexts::write(channel, none);
    const bool newestSaved = readFile(saved) == newer && GameTexts::isOurs(readFile(place));
    const GameTexts::Outcome unticked = GameTexts::remove(channel);
    allPassed &= check(ticked.written && packSaved && newestSaved && readFile(place) == newer && !there(saved),
                       "a language pack is renamed to global.ini.before-bedrock byte for byte when Bedrock writes its "
                       "file, the newest pack saved after its update, and put back when unticked (" + ticked.note +
                           " / " + unticked.note + ")");

    // each case below on files of its own: a probe that breaks one rule flips its check alone
    writeFile(place, newer);
    writeFile(saved, pack);   // a saved pack, and another put in place meanwhile
    const GameTexts::Outcome both = GameTexts::remove(channel);
    allPassed &= check(readFile(place) == newer && readFile(saved) == pack &&
                           both.note.find("Saved copy kept too") != std::string::npos,
                       "unticked with another pack in place and a saved one, both stay (" + both.note + ")");
    std::filesystem::remove(saved, ec);

    // a rename that cannot be done: a folder where the saved copy would go
    writeFile(place, newer);
    std::filesystem::create_directories(saved / "in the way", ec);
    const GameTexts::Outcome refused = GameTexts::write(channel, none);
    const std::vector<std::string> steps = {"data", "Localization", "english", "global.ini"};
    allPassed &= check(!refused.written && readFile(place) == newer &&
                           GameTexts::spellings(channel, steps).size() == 1 &&
                           refused.note.rfind("Cannot save the language pack", 0) == 0,
                       "a pack that cannot be renamed stays as it is, and nothing is written (" + refused.note + ")");
    std::filesystem::remove_all(saved, ec);

    writeFile(place, newer);
    const std::string cfg = readFile(channel / "USER.cfg");
    writeFile(channel / "USER.cfg", "g_language = german_(germany)\r\n");
    const GameTexts::Outcome german = GameTexts::write(channel, none);
    allPassed &= check(!german.written && readFile(place) == newer && !there(saved),
                       "with the game in another language the pack is not moved (" + german.note + ")");
    writeFile(channel / "USER.cfg", cfg);
    std::filesystem::remove(place, ec);
}

// Real contracts' texts as the game reads them, no blueprint owned: the terms under what a contract brings, a title's
// amounts by rank, and in the BLUEPRINTS part the figure behind a rank and a blueprint paid before the end
// (gen_game_texts.py: term_lines, by_rank, rank_text, paid_while_running)
void checkGameTextTerms(bool& allPassed) {
    const std::string dot = " \xC2\xB7 ", dash = "\xE2\x80\x93";
    const std::string game =
        "cfp_sabotage_servers_VH_XT_desc_001=Servers\r\n"
        "bitzeros_shipheist_E_desc_001=Heist\r\n"
        "Battaglia_RPT_Scan_Golem_desc=Scan\r\n"
        "foxwell_DefendShip_M_desc_001=Defend\r\n"
        "LingFamilyHauling_Delivery_Nyx_RelocatePersonalEffects_Desc=Relocate\r\n"
        "Adagio_Industrial_Component_Salvage_Pyro_M_Desc_001,P=Salvage\r\n"
        "cfp_defendship_VLRT_desc_001=Escort\r\n"
        "RedWind_RecoverHaul_Nyx_1x24_E_Title_001=Recover Lost Cargo\r\n"
        "BHG_Certification_Easy_Title=Permit\r\n"
        "Shubin_Industrial_SMine_Nyx_MedQuantity_Alum_Hub_Title_001=Order\r\n"
        "RedWind_RecoverHaul_Nyx_1x24_E_Desc_001=Recover\r\n"
        "Shubin_Industrial_SMine_Nyx_MedQuantity_Alum_Hub_Desc_001=Mine\r\n"
        "TheCollector_Recipes_Desc_L22Wolf=Wolf\r\n";
    std::string out;
    SCMiner::GameTexts::compose(game, [](int) { return false; }, out);
    auto has = [&out](const std::string& text) { return out.find(text) != std::string::npos; };
    auto line = [](const std::string& heading, const std::string& rest = "") {
        return "\\n<EM4>" + heading + "</EM4>" + rest;
    };

    const bool sabotage = has("=Servers\\n" + line("DIFFICULTY", " Hard") + line("STANDING", " 300") +
                              line("AFFINITY", " 50") + line("COOLDOWN", " 45 min") +
                              line("RANK", " Sr. Contractor (1,650) and up") + line("REGION", " Pyro (Bloom)") +
                              "\\n" + line("BLUEPRINTS", dot + "One of 14"));
    const bool heist = has("=Heist\\n" + line("COOLDOWN", " 45 min") + line("RANK", " Jr. Contractor (350) and up") +
                           line("BUY-IN", " 13,500 aUEC") + line("CANNOT BE SHARED") + "\r\n");
    const bool scan = has(line("RANK", " Prestige 1 (10,800) and up") + line("CANNOT BE SHARED") + line("ONCE ONLY") +
                          "\r\n");
    const bool variants = has(line("RANK", " Jr. Contractor (350) to Veteran Contractor (4,800)") + "\\n") &&
                          has(line("COOLDOWN", " 15" + dash + "30 min") + "\r\n");
    // a wait in the unit it has, one rank only, and no region where the variants name all four
    const bool salvage = has(line("COOLDOWN", " 2 days") + line("RANK", " Jr. Contractor (350) only") + "\\n" +
                             line("BLUEPRINTS", dot + "One of 5"));
    const bool escort = has("=Escort\\n" + line("DIFFICULTY", " Normal" + dot + "Up to 4 enemy ships at a time") +
                            line("STANDING", " 100") + line("COOLDOWN", " 45 min") + "\\n" +
                            line("BLUEPRINTS", dot + "One of 10"));
    allPassed &= check(sabotage && heist && scan && variants && salvage && escort,
                       "a contract's description says its terms under what it brings: the cooldown, the ranks it is "
                       "offered at, Pyro's region, the buy-in, that it cannot be shared, that it comes once only");

    const bool eachRank =
        has("=Recover Lost Cargo" + dot + "Very easy" + dot + "100/400 STD" + dot + "100/200 GUILD <EM4>[BP*]") &&
        has("=Permit" + dot + "Easy" + dot + "100/0 GUILD" + dot + "100/50 BH\r\n");
    const bool severalInOne =
        has("=Order" + dot + "Normal" + dot + "100" + dash + "425 STD" + dot + "100" + dash + "250 GUILD ");
    allPassed &= check(eachRank && severalInOne,
                       "a title names each rank's amount, the lowest rank's first - the least and the most where one "
                       "rank has several");

    allPassed &= check(has("\\nOnly the Contractor (750) variant pays out\\n") &&
                           has(line("Sr. Contractor (1,650)", dot)) && has(line("Jr. Contractor (350)", dot)),
                       "a rank that pays out blueprints has the reputation it starts at behind it");
    allPassed &= check(has(line("BLUEPRINTS", dot + "<EM4>None owned</EM4>") +
                           "\\nGiven while the contract runs\\n<EM4>\xE2\x80\xA2 Metamaterial Test #152</EM4>\r\n"),
                       "a blueprint handed out before the contract is completed says so");
}

}  // namespace

void checkGameTexts(bool& allPassed) {
    // --- The game's texts: the marks filled in, the file put together, whose
    //     file it is, user.cfg, and one file out of an archive like Data.p4k ---
    {
        using SCMiner::GameTexts;
        const std::string dot = " \xC2\xB7 ";
        // blue for what is missing, plain for what is owned - never <font>,
        // which the mobiGlas prints as raw text
        const std::string blue = "<EM4>", blueEnd = "</EM4>";
        auto owns = [](std::initializer_list<int> rows) {
            std::vector<int> v(rows);
            return GameTexts::OwnedFn([v](int b) { return std::find(v.begin(), v.end(), b) != v.end(); });
        };
        allPassed &= check(GameTexts::render("{S}{T2:5,7|[BP]}", "Title", owns({5})) == " <EM4>[BP]</EM4>",
                           "a title with a blueprint still to get keeps its blue [BP]");
        allPassed &= check(GameTexts::render("{S}{T2:5,7|[BP*]}", "Title ", owns({5, 7})) == "[BP*]",
                           "a title whose blueprints are all owned has a plain tag, and no second space");
        allPassed &= check(GameTexts::render("{I5|\xE2\x80\xA2 A}\\n{I6|\xE2\x80\xA2 B}\\n{I-1|\xE2\x80\xA2 C}", "",
                                             owns({6})) ==
                               blue + "\xE2\x80\xA2 A" + blueEnd + "\\n\xE2\x80\xA2 B\\n" +
                                   blue + "\xE2\x80\xA2 C" + blueEnd,
                           "a missing line is blue, an owned one plain, one with no row missing");
        allPassed &= check(GameTexts::render("x{O3:5,7}", "", owns({5})) == "x" + dot + blue + "2 missing" + blueEnd &&
                               GameTexts::render("x{O2:5,7}", "", owns({5, 7})) == "x" + dot + "All owned" &&
                               GameTexts::render("x{O2:5,7}", "", owns({})) == "x" + dot + blue + "None owned" + blueEnd,
                           "a list says in blue what is missing of it, or that all is owned");
        allPassed &= check(GameTexts::render("h{A3:5,7}", "", owns({5, 7})) == "h" &&
                               GameTexts::render("h{A2:5,7}", "", owns({5, 7})) == "h" + dot + "All owned",
                           "a line without a row keeps 'all owned' away");
        allPassed &= check(GameTexts::render("{S}{T2:5,7|[BP]}{I5|a}{O1:5}{A1:5}", "", owns({5})).find("<font") ==
                               std::string::npos,
                           "no <font> tag, which the mobiGlas shows as text");

        // A key in the case the game writes it, a ',P' the game has dropped,
        // a BOM, CRLF: the file comes back the same with only the marks added
        std::string title, withP;
        for (int i = 0; i < SCMiner::GAME_TEXT_MARK_COUNT; i++) {
            const std::string k = SCMiner::GAME_TEXT_MARKS[i].key;
            if (title.empty() && std::strncmp(SCMiner::GAME_TEXT_MARKS[i].text, "{S}{T", 5) == 0) title = k;
            if (withP.empty() && k.size() > 2 && k.compare(k.size() - 2, 2, ",P") == 0 &&
                std::strncmp(SCMiner::GAME_TEXT_MARKS[i].text, "\\n\\n", 4) == 0 &&
                std::strstr(SCMiner::GAME_TEXT_MARKS[i].text, "<EM4>BLUEPRINTS</EM4>")) {
                withP = k;    // a description's, which gets a list
            }
        }
        std::string upper = title;
        for (auto& c : upper) c = (char)std::toupper((unsigned char)c);
        const std::string base = "\xEF\xBB\xBF" + upper + "=Wanted\r\nnot_a_contract=Stays\r\n" +
                                 withP.substr(0, withP.size() - 2) + "=Text\r\n";
        std::string out;
        const int marked = GameTexts::compose(base, owns({}), out);
        const std::string first = "\xEF\xBB\xBF" + upper + "=Wanted <EM4>[BP";
        allPassed &= check(!title.empty() && !withP.empty() && marked == 2 && out.compare(0, first.size(), first) == 0 &&
                               out.find("\r\nnot_a_contract=Stays\r\n") != std::string::npos &&
                               (out.find("=Text\\n\\n<EM4>DIFFICULTY</EM4>") != std::string::npos ||
                                out.find("=Text\\n\\n<EM4>BLUEPRINTS</EM4>") != std::string::npos) &&
                               out.find("<EM4>BLUEPRINTS</EM4>") != std::string::npos &&
                               out.find("\r\nbedrock_game_texts=Written by Bedrock") != std::string::npos,
                           "the game's file comes back line for line, marks added, and Bedrock's line last (" +
                               std::to_string(marked) + " marked)");
        allPassed &= check(GameTexts::isOurs(out) && GameTexts::isOurs("a=b\\n<EM4>BLUEPRINTS</EM4> \xC2\xB7 One of 3") &&
                               !GameTexts::isOurs("a=b <EM4>Potential Blueprints</EM4>"),
                           "Bedrock's file is known as Bedrock's, a pack's is not");
        // ...a contract's description how hard it is, in the game's words, how
        // many enemy ships it puts up at once and what it brings - Standing,
        // a career and Affinity apart - above its blueprints; its title the
        // word and what it brings, and where it goes - the places filled in by
        // the game: a haul's, a recovered cargo's, a distribution run's (whose
        // first drop-off is Destination1 in one variant), an order's. Where
        // the contracts sharing a text differ (every rank and size of Red
        // Wind's hauls goes by one title), the least and the most. From 5.0 a
        // guild's own ladder apart from a career: Ling's relocation 50 GUILD
        // beside 50 HAUL. A Covalex haul's says nothing of what it brings: its
        // record names the ladder, not how much.
        {
            const std::string hauls =
                "Covalex_HaulCargo_AToB_title=~mission(ReputationRank) Rank - Direct Cargo Haul\r\n"
                "RedWind_HaulCargo_AToB_title_01=Haul\r\n"
                "RedWind_HaulCargo_MultiToSingle_title_01=Haul \r\n"
                "RedWind_HaulCargo_SingleToMulti_title_01=Haul\r\n"
                "LingFamily_RecoverCargo_Easy_Title=Ling Shipment Recovery\r\n"
                "Shubin_Industrial_ShipMining_Stanton_M_Solar_Title_001=Order\r\n"
                "headhunters_EliminateSpecific_Asteroid_Generic_VE_title_001=Deep space hit\r\n"
                "cfp_bombingrun_E_title_001=Fuel stores\r\n"
                "EckhartSecurity_Defend_E_Title_001=Secure Site\r\n"
                "LingFamilyHauling_Delivery_Nyx_RelocatePersonalEffects_Title=Ling Cargo Relocation\r\n"
                "TheCollector_Recipes_Title_VGLflightsuit=Flight suit\r\n"
                "RedWind_HaulCargo_AToB_desc_01=Haul text\r\n"
                "Foxwell_ShipWaveAttack_ClearHostiles_Desc_M_001=Text\r\n";
            std::string withRoutes;
            GameTexts::compose(hauls, owns({}), withRoutes);
            const std::string dot = " \xC2\xB7 ", from = "~mission(Location|Name)", to = "~mission(Destination|Name)";
            const std::string dash = "\xE2\x80\x93", redWind = dot + "Easy" + dash + "Hard" + dot;
            allPassed &= check(withRoutes.find("Rank - Direct Cargo Haul" + dot + "Easy" + dot + from + " > " + to +
                                               " <EM4>[BP]</EM4>\r\n") != std::string::npos &&
                                   withRoutes.find("RedWind_HaulCargo_AToB_title_01=Haul" + redWind + "50" + dash +
                                                   "1,000 HAUL" + dot + "0" + dash + "50 AFF" + dot + from + " > " +
                                                   to + "\r\n") != std::string::npos &&
                                   withRoutes.find("RedWind_HaulCargo_MultiToSingle_title_01=Haul" + redWind + "200" + dash +
                                                   "4,000 HAUL" + dot) != std::string::npos &&
                                   withRoutes.find(" AFF" + dot + from + ", ... > " + to + "\r\n") !=
                                       std::string::npos &&
                                   withRoutes.find("RedWind_HaulCargo_SingleToMulti_title_01=Haul" + redWind + "100" + dash +
                                                   "4,000 HAUL" + dot + "0" + dash + "50 AFF" + dot + from +
                                                   " > ~mission(Destination1|Name), ...\r\n") != std::string::npos &&
                                   withRoutes.find("=Ling Shipment Recovery" + dot + "Easy" + dot + "100 STD" + dot + from +
                                                   " > " + to + "\r\n") != std::string::npos &&
                                   withRoutes.find("_Title_001=Order" + dot + "Easy" + dot + "150 STD" + dot + "to " + to +
                                                   " <EM4>[BP") != std::string::npos &&
                                   withRoutes.find("=Deep space hit" + dot + "Easy" + dot + "50 STD <EM4>[BP]</EM4>\r\n") !=
                                       std::string::npos &&
                                   withRoutes.find("=Fuel stores" + dot + "Easy" + dot + "200 STD" + dot +
                                                   "50 AFF <EM4>[BP]</EM4>\r\n") != std::string::npos &&
                                   withRoutes.find("=Secure Site" + dot + "Normal" + dot + "500 SEC\r\n") !=
                                       std::string::npos &&
                                   withRoutes.find("=Ling Cargo Relocation" + dot + "Very easy" + dot + "50 GUILD" +
                                                   dot + "50 HAUL\r\n") != std::string::npos &&
                                   withRoutes.find("=Flight suit" + dot + "10 B&T <EM4>[BP]</EM4>\r\n") !=
                                       std::string::npos &&
                                   withRoutes.find("=Haul text\\n\\n<EM4>DIFFICULTY</EM4> Easy" + dash +
                                                   "Hard\\n<EM4>CAREER</EM4> 50" + dash + "1,000 Hauling\\n<EM4>AFFINITY</EM4> 0" +
                                                   dash + "50") != std::string::npos &&
                                   withRoutes.find("=Text\\n\\n<EM4>DIFFICULTY</EM4> Hard" + dot +
                                                   "Up to 4 enemy ships at a time\\n<EM4>STANDING</EM4> 150\\n") !=
                                       std::string::npos &&
                                   withRoutes.find("\\n\\n<EM4>BLUEPRINTS</EM4>" + dot + "One of 6") !=
                                       std::string::npos,
                               "a contract's title says how hard it is, what it brings and where it goes, its description "
                               "how hard it is, how many enemy ships come at once and what it brings, above its "
                               "blueprints - Standing, a guild's, a career and Affinity apart, the least and the most where the "
                               "contracts sharing a text differ");
        }

        // ...and the names: class, size and grade before a component's,
        // tracking signal and size before a missile's - read off the game's
        // own descriptions, whichever way their heads are written - and
        // nothing before anything else. A component's short name keeps as it
        // is, as in StarStrings; a missile's gets its prefix too.
        {
            const std::string items =
                "\xEF\xBB\xBFitem_NameCOOL_AEGS_S01_Bracer=Bracer\r\n"
                "item_NameCOOL_AEGS_S01_Bracer_SCItem=Bracer\r\n"
                "item_DescCOOL_AEGS_S01_Bracer=Item Type: Cooler\\nManufacturer: Aegis Dynamics\\nSize: 1\\nGrade: C\\n"
                "Class: Military\\n\\nA cooler.\r\n"
                "item_Name_SHLD_ASAS_S01_Veil=Veil\r\n"
                "item_Desc_SHLD_ASAS_S01_Veil=Item Type: Shield Generator\\nManufacturer: Ascension Astro\\nSize: 1\\n"
                "Grade: B\\nClass: Stealth\r\n"
                "item_NameCOOL_ACOM_S01_QuickCool=QuikCool\r\n"
                "item_DescCOOL_ACOM_S01_QuickCool=Item Type: Cooler\\nManufacturer: ACOM\\nSize: 1\\nGrade: D\\n"
                "Class:\xC2\xA0"
                "Competition\\n\\nFast.\r\n"
                "item_NameQDMP_WETK_S01_Burke=Burke QD\r\n"
                "item_NameQDMP_WETK_S01_Burke_short=Burke\r\n"
                "item_DescQDMP_WETK_S01_Burke=Manufacturer: Wei-Tek\\nType: Quantum Dampener\\nSize: 1\\nGrade: A\\n"
                "Class: Military\\n\\nA dampener.\r\n"
                "item_NameMISL_S12_IR_BEHR_Executor=EX-T12-IR \"Executor\" Torpedo\r\n"
                "item_NameMISL_S12_IR_BEHR_Executor_Short=EX-T12-IR Torpedo\r\n"
                "item_DescMISL_S12_IR_BEHR_Executor=Manufacturer: Behring\\nTracking Signal: Infared\\nSize: 12\\n\\n"
                "A torpedo.\r\n"
                "item_NameMISL_S01_CS_BEHR_Spearhead_Ground=Spearhead GVI-CS Missile\r\n"
                "item_DescMISL_S01_CS_BEHR_Spearhead_Ground=Manufacturer: Behring\\nTracking Signal: Cross Section\\n"
                "Size: 1 (Ground Vehicle Only)\\n\\nA missile.\r\n"
                "item_NameMISL_S01_CS_FSKI_Spark=Spark I Missile\r\n"
                "item_NameMISL_S01_CS_FSKI_Spark_short=Spark I\r\n"
                "item_DescMISL_S01_CS_FSKI_Spark=Manufacturer: FireStorm Kinetics\\nTracking Signal: Cross Section\\n"
                "Size: 1\\n\\nA missile.\r\n"
                "item_NameGMISL_S02_CS_THCN_StrikeForce=StrikeForce II-G Missile\r\n"
                "item_DescGMISL_S02_CS_THCN_StrikeForce=Manufacturer: Thermyte Concern\\nTracking Signal: Cross Section\\n"
                "Size: 2\\n\\nA missile.\r\n"
                "item_NameMISL_S12_CS_TALN_Calamity=Calamity XII-CS Torpedo\r\n"
                "item_DescMISL_S12_CS_TALN_Calamity=Manufacturer: Talon\\nTracking Signal: Cross Section\\nSize: 12\\n\\n"
                "A torpedo.\r\n"
                "item_NameKSAR_Rifle=Karna\r\n"
                "item_DescKSAR_Rifle=Manufacturer: Kastak Arms\\nItem Type: Assault Rifle\\nClass: Energy (Plasma)\\n\\n"
                "A rifle.\r\n"
                "item_NameSHLD_NONE_S01_Odd=Odd\r\n"
                "item_DescSHLD_NONE_S01_Odd=Item Type: Shield Generator\\nSize: 1\\nGrade: B\\nClass: Unknown\r\n";
            std::string named;
            int names = -1;
            const int marks = GameTexts::compose(items, owns({}), named, false, true, &names);
            auto has = [&named](const std::string& line) { return named.find(line) != std::string::npos; };
            allPassed &= check(marks == 0 && names == 12 &&
                                   has("\xEF\xBB\xBFitem_NameCOOL_AEGS_S01_Bracer=Mil/1/C Bracer\r\n") &&
                                   has("\nitem_NameCOOL_AEGS_S01_Bracer_SCItem=Mil/1/C Bracer\r\n") &&
                                   has("\nitem_Name_SHLD_ASAS_S01_Veil=Sth/1/B Veil\r\n") &&
                                   has("\nitem_NameCOOL_ACOM_S01_QuickCool=Cmp/1/D QuikCool\r\n") &&
                                   has("\nitem_NameQDMP_WETK_S01_Burke=Mil/1/A Burke QD\r\n") &&
                                   has("\nitem_NameQDMP_WETK_S01_Burke_short=Burke\r\n") &&
                                   has("\nitem_NameMISL_S12_IR_BEHR_Executor=[IR12] EX-T12-IR \"Executor\" Torpedo\r\n") &&
                                   has("\nitem_NameMISL_S12_IR_BEHR_Executor_Short=[IR12] EX-T12-IR Torpedo\r\n") &&
                                   has("\nitem_NameMISL_S01_CS_BEHR_Spearhead_Ground=[CS1] Spearhead GVI-CS Missile\r\n") &&
                                   has("\nitem_NameKSAR_Rifle=Karna\r\n") && has("\nitem_NameSHLD_NONE_S01_Odd=Odd\r\n") &&
                                   has("\nitem_DescCOOL_AEGS_S01_Bracer=Item Type: Cooler\\n"),
                               "a component's class, size and grade and a missile's tracking signal and size go before "
                               "their names, off the descriptions, and before nothing else (" +
                                   std::to_string(names) + " named)");
            // ...and a missile's size once, in the prefix: the numeral its
            // name carries it in goes, a size inside a model's code stays
            allPassed &= check(has("\nitem_NameMISL_S01_CS_FSKI_Spark=[CS1] Spark Missile\r\n") &&
                                   has("\nitem_NameMISL_S01_CS_FSKI_Spark_short=[CS1] Spark\r\n") &&
                                   has("\nitem_NameGMISL_S02_CS_THCN_StrikeForce=[CS2] StrikeForce-G Missile\r\n") &&
                                   has("\nitem_NameMISL_S12_CS_TALN_Calamity=[CS12] Calamity-CS Torpedo\r\n"),
                               "a missile's size stands once: Spark I is [CS1] Spark, Calamity XII-CS [CS12] Calamity-CS, "
                               "and EX-T12-IR and GVI-CS keep theirs");
            std::string plain, twice;
            GameTexts::compose(items, owns({}), plain, false, false);
            GameTexts::compose(named, owns({}), twice, false, true);
            allPassed &= check(plain.compare(0, items.size(), items) == 0 &&
                                   twice.find("Mil/1/C Mil/1/C") == std::string::npos &&
                                   twice.find("[CS1] [CS1]") == std::string::npos &&
                                   twice.find("=[CS1] Spark Missile\r\n") != std::string::npos &&
                                   named.find("Untick the options in its Blueprints window") != std::string::npos,
                               "without the names the game's text comes back as it is, and a name gets its prefix once");
        }

        std::string cfg, language;
        bool changed = false;
        allPassed &= check(GameTexts::wantEnglish(cfg, language, changed) && changed && cfg == "g_language = english\r\n",
                           "an empty user.cfg is told g_language = english");
        cfg = "r_displayinfo = 0\r\ng_languageAudio = english";
        allPassed &= check(GameTexts::wantEnglish(cfg, language, changed) && changed &&
                               cfg == "r_displayinfo = 0\r\ng_languageAudio = english\r\ng_language = english\r\n",
                           "g_languageAudio is not g_language");
        cfg = "g_language = english\r\n";
        allPassed &= check(GameTexts::wantEnglish(cfg, language, changed) && !changed,
                           "a user.cfg that asks for english is left as it is");
        cfg = "g_language=german_(germany)\n";
        const bool english = GameTexts::wantEnglish(cfg, language, changed);
        allPassed &= check(!english && !changed && language == "german_(germany)",
                           "a game set to another language is not changed (got: " + language + ")");

        // A ZIP64 archive the way Data.p4k is made: one entry stored, one a
        // zstd frame whose sizes and offset stand in the ZIP64 extra field
        const std::string plain = "hello from the archive";
        // one contract Bedrock knows, for the whole write further down
        std::string ini = "\xEF\xBB\xBFkey=value\r\n" + title + "=A contract\r\n";
        for (int i = 0; i < 500; i++) ini += "k" + std::to_string(i) + "=a line of text to squeeze\r\n";
        std::string packed(ZSTD_compressBound(ini.size()), '\0');
        packed.resize(ZSTD_compress(packed.data(), packed.size(), ini.data(), ini.size(), 3));
        std::string zip, dir;
        auto put16 = [](std::string& s, uint16_t v) { s += (char)(v & 0xFF); s += (char)(v >> 8); };
        auto put32 = [&](std::string& s, uint32_t v) { put16(s, (uint16_t)v); put16(s, (uint16_t)(v >> 16)); };
        auto put64 = [&](std::string& s, uint64_t v) { put32(s, (uint32_t)v); put32(s, (uint32_t)(v >> 32)); };
        auto entry = [&](const std::string& name, uint16_t method, const std::string& data, size_t size, bool zip64) {
            const uint64_t at = zip.size();
            put32(zip, 0x04034b50); put16(zip, 45); put16(zip, 0); put16(zip, method);
            put32(zip, 0); put32(zip, 0); put32(zip, (uint32_t)data.size()); put32(zip, (uint32_t)size);
            put16(zip, (uint16_t)name.size()); put16(zip, 0);
            zip += name + data;
            std::string extra;
            if (zip64) { put16(extra, 1); put16(extra, 24); put64(extra, size); put64(extra, data.size()); put64(extra, at); }
            put32(dir, 0x02014b50); put16(dir, 45); put16(dir, 45); put16(dir, 0); put16(dir, method);
            put32(dir, 0); put32(dir, 0);
            put32(dir, zip64 ? 0xFFFFFFFFu : (uint32_t)data.size()); put32(dir, zip64 ? 0xFFFFFFFFu : (uint32_t)size);
            put16(dir, (uint16_t)name.size()); put16(dir, (uint16_t)extra.size()); put16(dir, 0); put16(dir, 0);
            put16(dir, 0); put32(dir, 0); put32(dir, zip64 ? 0xFFFFFFFFu : (uint32_t)at);
            dir += name + extra;
        };
        entry("Data\\Test\\plain.txt", 0, plain, plain.size(), false);
        entry("Data\\Localization\\english\\global.ini", 100, packed, ini.size(), true);
        const uint64_t dirAt = zip.size();
        zip += dir;
        const uint64_t end64At = zip.size();
        put32(zip, 0x06064b50); put64(zip, 44); put16(zip, 45); put16(zip, 45); put32(zip, 0); put32(zip, 0);
        put64(zip, 2); put64(zip, 2); put64(zip, dir.size()); put64(zip, dirAt);
        put32(zip, 0x07064b50); put32(zip, 0); put64(zip, end64At); put32(zip, 1);
        put32(zip, 0x06054b50); put16(zip, 0xFFFF); put16(zip, 0xFFFF); put16(zip, 0xFFFF); put16(zip, 0xFFFF);
        put32(zip, 0xFFFFFFFFu); put32(zip, 0xFFFFFFFFu); put16(zip, 0);
        const TempFolder p4k("p4k");
        const std::filesystem::path archive = p4k.path() / "Data.p4k";
        writeFile(archive, zip);
        std::string got, error;
        const bool readIni = SCMiner::P4kReader::read(archive, "data/localization/ENGLISH/global.ini", got, error);
        allPassed &= check(readIni && got == ini,
                           "a zstd entry comes out of a ZIP64 archive whole, found by any spelling of its name" +
                               (error.empty() ? std::string() : " (" + error + ")"));
        std::string stored;
        allPassed &= check(SCMiner::P4kReader::read(archive, "Data\\Test\\plain.txt", stored, error) && stored == plain,
                           "a stored entry comes out as it is");
        allPassed &= check(!SCMiner::P4kReader::read(archive, "Data\\missing.ini", stored, error),
                           "a name the archive does not have is said to be missing");
        std::error_code ec;

        // The whole write, in a game folder spelt the way Windows lets it be
        // and Linux tells apart: Bedrock's
        // file goes into the Data\localization there is, not into a second
        // data\Localization; USER.cfg is told english, no user.cfg is put
        // beside it; a pack in another spelling keeps Bedrock out; remove()
        // finds Bedrock's own in any spelling. Under Windows each spelling is
        // one file anyway, and the same checks hold.
        const TempFolder temp("LIVE");
        const std::filesystem::path& channel = temp.path();
        // the game's text a write keeps for the channel (GameTexts::keptText)
        // goes to a data folder of the check's own, not the player's
        const TempFolder kept("gametexts_data");
        const DataFolder ownData(kept.path());
        std::filesystem::create_directories(channel / "Data" / "localization", ec);
        writeFile(channel / "Data.p4k", zip);
        writeFile(channel / "USER.cfg", "r_displayinfo = 0\r\n");
        auto cfgFiles = [&channel]() {
            int n = 0;
            std::error_code e;
            for (std::filesystem::directory_iterator it(channel, e), end; !e && it != end; it.increment(e)) {
                std::string name = it->path().filename().string();
                for (auto& c : name) c = (char)std::tolower((unsigned char)c);
                if (name == "user.cfg") n++;
            }
            return n;
        };
        const std::vector<bool> none(SCMiner::CRAFT_BLUEPRINT_COUNT);
        const std::vector<std::string> steps = {"data", "Localization", "english", "global.ini"};
        const std::filesystem::path packPlace = channel / "Data" / "localization" / "english" / "global.ini";
        const GameTexts::Outcome wrote = GameTexts::write(channel, none);
        std::vector<std::filesystem::path> found = GameTexts::spellings(channel, steps);
        const std::string written = found.size() == 1 ? readFile(found[0]) : std::string();
        allPassed &= check(wrote.written && found.size() == 1 && found[0] == packPlace && GameTexts::isOurs(written) &&
                               written.find("=A contract <EM4>[BP") != std::string::npos &&
                               readFile(channel / "USER.cfg").find("g_language = english") != std::string::npos &&
                               cfgFiles() == 1,
                           "the file goes into the Data\\localization there is, USER.cfg is told english in its "
                           "own spelling (" + wrote.note + ")");
        allPassed &= check(std::filesystem::exists(kept.path() / "game_text_bedrock_selftest_LIVE.ini", ec),
                           "the game's text kept for the check's channel goes into the check's own data folder, not "
                           "the player's");

        const std::string pack = "\xEF\xBB\xBFsome_pack_key=Ein Paket\r\n";
        writeFile(packPlace, pack);
        const GameTexts::Outcome savedPack = GameTexts::write(channel, none);
        const std::filesystem::path packSaved = packPlace.string() + GameTexts::SAVED_PACK;
        const bool besideIt = readFile(packSaved) == pack && GameTexts::isOurs(readFile(packPlace));
        const GameTexts::Outcome packBack = GameTexts::remove(channel);
        allPassed &= check(savedPack.written && besideIt && readFile(packPlace) == pack &&
                               GameTexts::spellings(channel, steps).size() == 1 &&
                               !std::filesystem::exists(packSaved, ec),
                           "a pack in another spelling is seen, saved beside itself and put back (" + savedPack.note +
                               " / " + packBack.note + ")");
#ifndef _WIN32
        // Only Linux can hold both: Bedrock's beside the pack, in the other
        // spelling. The game would read one of them - the pack is saved
        // beside itself, Bedrock's stays, and the pack comes back after it.
        std::filesystem::create_directories(channel / "data" / "Localization" / "english", ec);
        writeFile(channel / "data" / "Localization" / "english" / "global.ini", written);
        const bool both = GameTexts::spellings(channel, steps).size() == 2;
        GameTexts::write(channel, none);
        found = GameTexts::spellings(channel, steps);
        const bool aside = found.size() == 1 && found[0] != packPlace && readFile(packSaved) == pack;
        GameTexts::remove(channel);
        found = GameTexts::spellings(channel, steps);
        allPassed &= check(both && aside && found.size() == 1 && found[0] == packPlace && readFile(packPlace) == pack,
                           "Bedrock's file beside a pack in another spelling stays, the pack saved beside itself and "
                           "put back after it");
        std::filesystem::remove_all(channel / "data", ec);
#endif

        writeFile(packPlace, written);
        const GameTexts::Outcome taken = GameTexts::remove(channel);
        allPassed &= check(GameTexts::spellings(channel, steps).empty() && taken.note.rfind("Removed", 0) == 0,
                           "Bedrock's file is taken away in the spelling it has (" + taken.note + ")");
        checkGameTextPacks(allPassed, channel);

        writeFile(channel / "USER.cfg", "g_language = german_(germany)\r\n");
        const GameTexts::Outcome german = GameTexts::write(channel, none);
        allPassed &= check(!german.written && german.note.find("german_(germany)") != std::string::npos &&
                               GameTexts::spellings(channel, steps).empty() && cfgFiles() == 1,
                           "a USER.cfg set to another language is read in its spelling, and nothing is written");

        // A patch after Bedrock's file was written: the channel's Data.p4k
        // newer than the file, and still for a while since - the file stands
        // on the old build and says so. Not while the archive is still being
        // written, not when the file is the newer, not for anyone else's. The
        // channels beside one are the folders with a Data.p4k of their own.
        {
            const TempFolder channels("channels");
            const std::filesystem::path& root = channels.path();
            const std::filesystem::path live = root / "LIVE", ptu = root / "PTU";
            for (const auto& d : {live, ptu}) {
                std::filesystem::create_directories(d / "data" / "Localization" / "english", ec);
                writeFile(d / "Data.p4k", "p4k");
            }
            std::filesystem::create_directories(root / "Screenshots", ec);
            const std::filesystem::path ptuFile = ptu / "data" / "Localization" / "english" / "global.ini";
            writeFile(ptuFile, std::string("a=b\r\n") + GameTexts::MARKER_KEY + "=Written by Bedrock\r\n");
            const auto now = std::filesystem::file_time_type::clock::now();
            const auto minutes2 = std::chrono::minutes(2);
            std::filesystem::last_write_time(ptuFile, now - std::chrono::hours(48), ec);
            std::filesystem::last_write_time(ptu / "Data.p4k", now - std::chrono::hours(3), ec);
            const bool patched = GameTexts::outdatedSince(ptu, minutes2) != 0;
            std::filesystem::last_write_time(ptu / "Data.p4k", now - std::chrono::seconds(20), ec);
            const bool patching = GameTexts::outdatedSince(ptu, minutes2) != 0;
            std::filesystem::last_write_time(ptu / "Data.p4k", now - std::chrono::hours(72), ec);
            const bool older = GameTexts::outdatedSince(ptu, minutes2) != 0;
            std::filesystem::last_write_time(ptu / "Data.p4k", now - std::chrono::hours(3), ec);
            writeFile(ptuFile, "a=b\r\n");
            std::filesystem::last_write_time(ptuFile, now - std::chrono::hours(48), ec);
            const bool foreign = GameTexts::outdatedSince(ptu, minutes2) != 0;
            const std::vector<std::filesystem::path> beside = GameTexts::channelsBeside(live);
            allPassed &= check(patched && !patching && !older && !foreign && beside.size() == 2 && beside[0] == live &&
                                   beside[1] == ptu,
                               "Bedrock's file under a game patched since is found out - not while the patch runs, "
                               "not for anyone else's file; the channels beside LIVE are those with a Data.p4k");
        }
        checkGameTextTerms(allPassed);
    }
}

}  // namespace selftest_detail
