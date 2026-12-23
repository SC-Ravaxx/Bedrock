// The self-test of the game's texts: the marks filled in, the file put together, whose
// file it is, user.cfg, and a file out of an archive like Data.p4k.
#include "SelfTestSupport.h"
#include "TextTools.h"

namespace selftest_detail {

namespace {

// Someone else's global.ini while Bedrock's file is ticked on and off, in the channel folder checkGameTexts made (its
// Data.p4k, user.cfg set to english, no global.ini): copied in its own folder to global.ini.before-bedrock and back;
// the newest one copied; never one over another; nothing written where it cannot be copied; a game in a language with
// no texts left alone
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
    const std::string stands = readFile(place);
    const bool packSaved = readFile(saved) == pack && GameTexts::isOurs(stands) &&
                           stands.compare(0, pack.size(), pack) == 0;
    writeFile(place, newer);   // the pack's updater, while Bedrock's file is on
    GameTexts::write(channel, none);
    const bool newestSaved = readFile(saved) == newer && GameTexts::isOurs(readFile(place));
    const GameTexts::Outcome unticked = GameTexts::remove(channel);
    allPassed &= check(ticked.written && packSaved && newestSaved && readFile(place) == newer && !there(saved),
                       "a language file is copied to global.ini.before-bedrock byte for byte and keeps its lines in "
                       "the game, the newest one after its update, and is put back when unticked (" + ticked.note +
                           " / " + unticked.note + ")");

    // each case below on files of its own: a probe that breaks one rule flips its check alone
    writeFile(place, newer);
    writeFile(saved, pack);   // a saved pack, and another put in place meanwhile
    const GameTexts::Outcome both = GameTexts::remove(channel);
    allPassed &= check(readFile(place) == newer && readFile(saved) == pack &&
                           both.note.find("Saved copy kept too") != std::string::npos,
                       "unticked with another pack in place and a saved one, both stay (" + both.note + ")");
    std::filesystem::remove(saved, ec);

    // a copy that cannot be made: a folder where it would go
    writeFile(place, newer);
    std::filesystem::create_directories(saved / "in the way", ec);
    const GameTexts::Outcome refused = GameTexts::write(channel, none);
    const std::vector<std::string> steps = {"data", "Localization", "english", "global.ini"};
    allPassed &= check(!refused.written && readFile(place) == newer &&
                           GameTexts::spellings(channel, steps).size() == 1 &&
                           !there(saved.string() + ".new") && refused.note.rfind("Pack unchanged - ", 0) == 0,
                       "a pack that cannot be copied stays as it is, and nothing is written (" + refused.note + ")");
    std::filesystem::remove_all(saved, ec);

    writeFile(place, newer);
    const std::string cfg = readFile(channel / "USER.cfg");
    writeFile(channel / "USER.cfg", "g_language = german_(germany)\r\n");
    const GameTexts::Outcome german = GameTexts::write(channel, none);
    allPassed &= check(!german.written && readFile(place) == newer && !there(saved),
                       "with the game in a language that has no texts the pack of another is not moved (" + german.note +
                           ")");
    writeFile(channel / "USER.cfg", cfg);
    std::filesystem::remove(place, ec);
}

// LIVE, HOTFIX and the PTU as folders of their own, each with the game of `zip` in it: LIVE's and HOTFIX's texts both
// carry the marks whichever is played, a pack in either kept, and the PTU's do not. (The texts Bedrock keeps go to the
// data folder checkGameTexts has set.)
void checkTextsOfHotfix(bool& allPassed, const std::string& zip) {
    using SCMiner::GameTexts;
    using Folders = std::vector<std::filesystem::path>;
    const TempFolder channels("hotfix");
    const std::filesystem::path live = channels.path() / "LIVE", hotfix = channels.path() / "HOTFIX",
                                ptu = channels.path() / "PTU";
    std::error_code ec;
    const auto patched = [&ec](const std::filesystem::path& folder, std::chrono::seconds ago) {
        const auto now = std::filesystem::file_time_type::clock::now();
        std::filesystem::last_write_time(folder / "Data.p4k", now - ago, ec);
    };
    for (const auto& folder : {live, hotfix, ptu}) {
        writeFile(folder / "Data.p4k", zip);
        patched(folder, std::chrono::hours(1));
    }
    const auto folders = [](const std::filesystem::path& followed) {
        return GameTexts::foldersOf(followed, GameTexts::PATCH_OVER);
    };
    const bool together = folders(live) == Folders{live, hotfix} && folders(hotfix) == Folders{hotfix, live} &&
                          folders(ptu) == Folders{ptu};
    patched(hotfix, std::chrono::seconds(20));
    const bool patching = folders(live) == Folders{live} && folders(hotfix) == Folders{hotfix, live};
    patched(hotfix, std::chrono::hours(1));
    allPassed &= check(together && patching,
                       "the marks go into LIVE's folder and HOTFIX's whichever is played, not into the PTU's beside "
                       "them, nor into one whose patch is still being written");

    const auto place = [](const std::filesystem::path& folder) {
        return folder / "data" / "Localization" / "english" / "global.ini";
    };
    const auto marked = [&](const std::filesystem::path& folder) {
        return readFile(place(folder)).find("=A contract <EM4>[BP") != std::string::npos;
    };
    const std::string pack = "\xEF\xBB\xBFsome_pack_key=Ein Paket\r\n";
    writeFile(place(hotfix), pack);
    const std::vector<bool> none(SCMiner::CRAFT_BLUEPRINT_COUNT);
    const std::vector<GameTexts::Outcome> wrote = GameTexts::writeEach(folders(live), none, true, false);
    const bool both = wrote.size() == 2 && wrote[0].written && wrote[1].written && marked(live) && marked(hotfix) &&
                      readFile(place(hotfix)).compare(0, pack.size(), pack) == 0 &&
                      !std::filesystem::exists(place(ptu), ec);
    for (const auto& folder : GameTexts::channelsBeside(live)) GameTexts::remove(folder);
    allPassed &= check(both && !std::filesystem::exists(place(live), ec) && readFile(place(hotfix)) == pack,
                       "one write marks the contracts in LIVE's texts and in HOTFIX's, a pack in one of them kept, and "
                       "unticked both are as they were");
#ifndef _WIN32
    std::filesystem::remove_all(hotfix, ec);
    std::filesystem::create_directory_symlink(live, hotfix, ec);
    allPassed &= check(!ec && folders(live) == Folders{live} && folders(hotfix) == Folders{hotfix},
                       "HOTFIX as a link to LIVE is one folder, and its texts are written once");
#endif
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

// Lines a pack has word for word as the game does: what makes it an English one
std::string sameWords(const std::string& end) {
    std::string text;
    for (int i = 0; i < 40; i++) text += "same" + std::to_string(i) + "=The game's words" + end;
    return text;
}

// The line of a key in a global.ini, without its end
std::string iniLine(const std::string& text, const std::string& key) {
    const std::string body = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? text.substr(3) : text;
    for (std::string line : SCMiner::TextTools::split(body, '\n')) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.compare(0, key.size() + 1, key + "=") == 0) return line;
    }
    return "no " + key;
}

// Bedrock's texts put into a translation: the pack's words stay, the marks behind them. title and withP as below.
void checkTranslationMerge(bool& allPassed, const std::string& title, const std::string& withP) {
    using SCMiner::GameTexts;
    const auto missing = [](int) { return false; };
    const std::string head = "=Item Type: Cooler\\nSize: 1\\nGrade: C\\nClass: Military\r\n";
    const std::string bracer = "item_NameCOOL_AEGS_S01_Bracer", tundra = "item_NameCOOL_JSPN_S01_Tundra",
                      polar = "item_NameCOOL_JSPN_S01_Polar", spark = "item_NameMISL_S01_CS_FSKI_Spark";
    const std::string lacking = SCMiner::GAME_TEXT_MARKS[SCMiner::GAME_TEXT_MARK_COUNT - 1].key;
    const std::string game = title + "=Suit Up\r\n" + withP + "=Text\r\n" + lacking + "=Another contract\r\n" + bracer +
                             "=Bracer\r\nitem_DescCOOL_AEGS_S01_Bracer" + head + tundra +
                             "=Tundra\r\nitem_DescCOOL_JSPN_S01_Tundra" + head + polar +
                             "=Polar\r\nitem_DescCOOL_JSPN_S01_Polar" + head + spark +
                             "=Spark I Missile\r\nitem_DescMISL_S01_CS_FSKI_Spark=Size: 1\\nTracking Signal: Cross "
                             "Section\r\nhud_word=Resistance:\r\n";
    const std::string shortP = withP.substr(0, withP.size() - 2);
    const std::string before = "hud_word=Widerstand:\n; ein Kommentar\n", after = "packs_own_key=Neu\n";
    const std::string pack = before + title + "=Zieh dich an <EM4>[BP]</EM4>\n" + shortP + "=Der Text\n" + bracer +
                             "=Klammer\n" + tundra + "=Tundra S1 Milit\xC3\xA4r C\n" + polar + "=[MIL-S1-C] Polar\n" + spark +
                             "=Funke I Rakete\n" + after;
    std::string merged, own;
    int named = 0;
    const int marked = GameTexts::merge(pack, game, missing, merged, true, true, &named);
    GameTexts::compose(game, missing, own, true, true);
    // what Bedrock puts behind the game's words, it puts behind the pack's
    const std::string behindTitle = iniLine(own, title).substr(title.size() + 8);
    const std::string behindText = iniLine(own, withP).substr(withP.size() + 5);
    allPassed &= check(behindTitle.rfind(" <EM4>[BP", 0) == 0 && behindText.find("BLUEPRINTS") != std::string::npos &&
                           iniLine(merged, title) == title + "=Zieh dich an" + behindTitle &&
                           iniLine(merged, shortP) == shortP + "=Der Text" + behindText,
                       "in a translation a contract keeps the pack's words, Bedrock's mark behind them, and a [BP] of the "
                       "pack's own goes (" + iniLine(merged, title) + ")");
    allPassed &= check(iniLine(merged, bracer) == bracer + "=Mil/1/C Klammer" &&
                           iniLine(merged, spark) == spark + "=[CS1] Funke Rakete" &&
                           iniLine(merged, tundra) == iniLine(pack, tundra) &&
                           iniLine(merged, polar) == iniLine(pack, polar) && named == 2,
                       "...and an item's name has Bedrock's prefix before the pack's, but for one that says its size or "
                       "grade itself (" + iniLine(merged, bracer) + ")");
    const std::string last = iniLine(own, GameTexts::MARKER_KEY);
    allPassed &= check(marked == 3 && merged.compare(0, before.size(), before) == 0 &&
                           merged.substr(merged.size() - std::min(merged.size(), (after + iniLine(own, lacking) + "\n" +
                                                                                  last).size())) ==
                               after + iniLine(own, lacking) + "\n" + last,
                       "...every other line is the pack's byte for byte, and what it lacks comes behind its last one");
}

// Bedrock's texts put into an English pack (GameTexts::merge), text in and text out: one owner a text. What is
// Bedrock's is held against its own file of the same game text (compose), so the marks' wording is free to change.
// title: a contract's title Bedrock marks; withP: a description it marks, whose key carries ',P'
void checkTextMerge(bool& allPassed, const std::string& title, const std::string& withP) {
    using SCMiner::GameTexts;
    const auto missing = [](int) { return false; };
    const std::string bom = "\xEF\xBB\xBF", head = "=Item Type: Cooler\\nSize: 1\\nGrade: C\\nClass: Military\r\n";
    const std::string bracer = "item_NameCOOL_AEGS_S01_Bracer", tundra = "item_NameCOOL_JSPN_S01_Tundra",
                      polar = "item_NameCOOL_JSPN_S01_Polar";
    const std::string lacking = SCMiner::GAME_TEXT_MARKS[SCMiner::GAME_TEXT_MARK_COUNT - 1].key;
    const std::string game = bom + title + "=Suit Up\r\n" + withP + "=Text\r\n" + lacking + "=Another contract\r\n" +
                             bracer + "=Bracer \r\nitem_DescCOOL_AEGS_S01_Bracer" + head + tundra +
                             "=Tundra\r\nitem_DescCOOL_JSPN_S01_Tundra" + head + polar +
                             "=Polar\r\nitem_DescCOOL_JSPN_S01_Polar" + head + "hud_word=Resistance:\r\n" +
                             sameWords("\r\n");
    // LF, an order of its own, a comment, an empty line, no line end at the end, and its own marks on the contracts
    const std::string shortP = withP.substr(0, withP.size() - 2);
    const std::string pack = bom + "; A pack's comment = kept\n" + sameWords("\n") + tundra + "=M1C Tundra\n" + bracer +
                             "=Bracer\n\n" + title + "=Suit Up <EM4>[10 Rep] [BP]</EM4>\n" + shortP +
                             "=Text\\n\\n<EM4>Potential Blueprints</EM4>\\n- A\nhud_word=Res:\npacks_own_key=Added";
    std::string merged, own;
    int named = 0;
    const int marked = GameTexts::merge(pack, game, missing, merged, true, true, &named);
    GameTexts::compose(game, missing, own, true, true);
    own.erase(std::remove(own.begin(), own.end(), '\r'), own.end());

    const auto linesOf = [&bom](std::string text) {
        if (text.compare(0, bom.size(), bom) == 0) text.erase(0, bom.size());
        return SCMiner::TextTools::split(text, '\n');
    };
    const auto lineOf = [&linesOf](const std::string& text, const std::string& key) {
        for (const std::string& line : linesOf(text)) {
            if (line.compare(0, key.size() + 1, key + "=") == 0) return line;
        }
        return "no " + key;
    };
    // the lines of a file that are none of Bedrock's
    const auto rest = [&](const std::string& text) {
        std::string out;
        for (const std::string& line : linesOf(text)) {
            bool bedrocks = false;
            for (const std::string& key : {title, withP, shortP, lacking, bracer, tundra, polar}) {
                bedrocks = bedrocks || line.compare(0, key.size() + 1, key + "=") == 0;
            }
            if (!bedrocks) out += line + "\n";
        }
        return out;
    };
    const std::string last = lineOf(own, GameTexts::MARKER_KEY);
    allPassed &= check(merged.compare(0, bom.size(), bom) == 0 && merged.find('\r') == std::string::npos &&
                           rest(merged) == rest(pack) + last + "\n" && GameTexts::isOurs(merged),
                       "an English pack with Bedrock's texts in it keeps every other line byte for byte - a comment, a "
                       "word on the HUD, its line ends, its order - and Bedrock's line comes last");
    allPassed &= check(lineOf(merged, title) == lineOf(own, title) && lineOf(merged, withP) == lineOf(own, withP) &&
                           lineOf(own, title).find("=Suit Up <EM4>[BP") != std::string::npos &&
                           lineOf(merged, shortP) == "no " + shortP && merged.find("[10 Rep]") == std::string::npos &&
                           merged.find("Potential Blueprints") == std::string::npos,
                       "a contract Bedrock marks is the game's own text with Bedrock's mark, never a mark on the "
                       "pack's");
    allPassed &= check(lineOf(merged, tundra) == tundra + "=M1C Tundra" &&
                           lineOf(merged, bracer) == bracer + "=Mil/1/C Bracer ",
                       "an item's name is the pack's where the pack changed it, else the game's behind Bedrock's "
                       "prefix");
    allPassed &= check(marked == 3 && named == 2 && lineOf(merged, lacking) == lineOf(own, lacking) &&
                           lineOf(merged, polar) == polar + "=Mil/1/C Polar" &&
                           merged.find(lacking + "=") > merged.find("packs_own_key="),
                       "a contract or a name of Bedrock's that the pack lacks comes behind the pack's last line (" +
                           std::to_string(marked) + " marked, " + std::to_string(named) + " named)");

    // by the shares measured: an English pack keeps 96 of 100 values and more, a translation 33 at most
    const auto withSame = [&bom](int same) {
        std::string text = bom;
        for (int i = 0; i < 100; i++) {
            text += "k" + std::to_string(i) + (i < same ? "=The game's words\r\n" : "=Andere Worte\r\n");
        }
        return text;
    };
    const std::string english = withSame(100);
    allPassed &= check(GameTexts::isEnglish(withSame(96), english) && !GameTexts::isEnglish(withSame(33), english) &&
                           !GameTexts::isEnglish("other_key=The game's words\r\n", english) &&
                           !GameTexts::isEnglish(std::string(), english),
                       "a pack is English by the values it shares with the game's text, a translation is not");
    allPassed &= check(GameTexts::isVerseKits("Frontend_PU_Version,P=Alpha 5.0\\nVerseKit 5.13.1\r\n") &&
                           GameTexts::isVerseKits("d=Text\\nData from the game files \xC2\xB7 added by VerseKit\r\n") &&
                           GameTexts::isVerseKits("i=VERSEKIT: BLUEPRINT & CRAFTING\r\n") &&
                           !GameTexts::isVerseKits(pack),
                       "a file VerseKit writes into is known by its lines, a pack with [BP] of its own is not one");
}

// The game's text as a translation has it: a third of the values the game's still, the contract in its own words
std::string asTranslation(std::string text) {
    for (int i = 170; i < 500; i++) {
        const std::string key = "\r\nk" + std::to_string(i) + "=", words = "a line of text to squeeze";
        const size_t at = text.find(key + words);
        if (at != std::string::npos) text.replace(at + key.size(), words.size(), "eine Zeile Text");
    }
    const std::string contract = "=A contract\r\n";
    const size_t at = text.find(contract);
    return at == std::string::npos ? "no contract" : text.replace(at, contract.size(), "=Ein Auftrag\r\n");
}

// A game set to another language, in the channel folder of checkGameTexts: its Data.p4k has `game` in English and
// `french` for french_(france)
void checkOtherLanguages(bool& allPassed, const std::filesystem::path& channel, const std::string& game,
                         const std::string& french, const std::string& title) {
    using SCMiner::GameTexts;
    const std::filesystem::path root = channel / "Data" / "localization";
    const std::filesystem::path english = root / "english" / "global.ini", german = root / "german_(germany)" / "global.ini";
    const std::vector<bool> none(SCMiner::CRAFT_BLUEPRINT_COUNT);
    const std::string toGerman = "r_x = 1\r\ng_language = german_(germany)\r\n", pack = asTranslation(game);
    std::error_code ec;
    std::filesystem::create_directories(english.parent_path(), ec);
    std::filesystem::create_directories(german.parent_path(), ec);
    const auto marked = [&title](const std::filesystem::path& file, const char* words) {
        const std::string text = readFile(file);
        return GameTexts::isOurs(text) && iniLine(text, title).rfind(title + "=" + words + " <EM4>[BP", 0) == 0;
    };

    // English first, over a pack; then the player sets the game to German, where another pack stands
    writeFile(channel / "USER.cfg", "g_language = english\r\n");
    writeFile(english, game);
    const bool inEnglish = GameTexts::write(channel, none).written && marked(english, "A contract");
    writeFile(channel / "USER.cfg", toGerman);
    writeFile(german, pack);
    const GameTexts::Outcome switched = GameTexts::write(channel, none);
    allPassed &= check(switched.written && marked(german, "Ein Auftrag") &&
                           readFile(german.string() + GameTexts::SAVED_PACK) == pack &&
                           readFile(channel / "USER.cfg") == toGerman,
                       "a game set to another language has Bedrock's marks in the pack of its folder, and user.cfg stays "
                       "as it is (" + switched.note + ")");
    allPassed &= check(inEnglish && readFile(english) == game &&
                           !std::filesystem::exists(english.string() + GameTexts::SAVED_PACK, ec),
                       "Bedrock's file goes out of the folder of a language the player has left, the pack there back");
    writeFile(channel / "USER.cfg", "g_language = english\r\n");
    GameTexts::remove(channel);
    allPassed &= check(readFile(german) == pack && readFile(english) == game &&
                           !std::filesystem::exists(german.string() + GameTexts::SAVED_PACK, ec),
                       "unticked, Bedrock's file goes out of every language's folder");
    std::filesystem::remove_all(root, ec);

    // no pack: the archive's own text in that language, where it has one
    writeFile(channel / "USER.cfg", "g_language = french_(france)\r\n");
    const GameTexts::Outcome own = GameTexts::write(channel, none);
    const std::vector<std::filesystem::path> written =
        GameTexts::spellings(channel, {"data", "Localization", "french_(france)", "global.ini"});
    allPassed &= check(own.written && written.size() == 1 && marked(written.empty() ? root : written[0], "Un contrat") &&
                           iniLine(readFile(written.empty() ? root : written[0]), "k1") == iniLine(french, "k1"),
                       "with no pack in the folder of the game's language the marks go into the game's own text in it (" +
                           own.note + ")");
    GameTexts::remove(channel);
    std::filesystem::remove_all(root, ec);
}

// An English pack in the game's folder while Bedrock's boxes are ticked and unticked, in the channel folder of
// checkGameTexts: `game` is the text in its Data.p4k, `title` the one contract Bedrock knows there
void checkMarkedPack(bool& allPassed, const std::filesystem::path& channel, const std::string& game,
                     const std::string& title) {
    using SCMiner::GameTexts;
    const std::filesystem::path folder = channel / "Data" / "localization" / "english";
    const std::filesystem::path place = folder / "global.ini", fresh = folder / "global.ini.bedrock";
    const std::filesystem::path saved = folder / (std::string("global.ini") + GameTexts::SAVED_PACK);
    const std::vector<bool> none(SCMiner::CRAFT_BLUEPRINT_COUNT), all(SCMiner::CRAFT_BLUEPRINT_COUNT, true);
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    std::filesystem::remove(place, ec);
    writeFile(channel / "USER.cfg", "g_language = english\r\n");
    const auto filesThere = [&folder] {
        std::error_code e;
        return std::distance(std::filesystem::directory_iterator(folder, e), std::filesystem::directory_iterator());
    };
    // the game's text as a pack has it: LF, a contract with the pack's own mark, line 7 in words of its own
    const auto changed = [](std::string text, const std::string& from, const std::string& to) {
        const size_t at = text.find(from);
        return at == std::string::npos ? "not in the text: " + from : text.replace(at, from.size(), to);
    };
    std::string pack = game;
    pack.erase(std::remove(pack.begin(), pack.end(), '\r'), pack.end());
    pack = changed(changed(pack, "\nk7=a line of text to squeeze\n", "\nk7=The pack's words\n"), "=A contract\n",
                   "=A contract <EM4>[120 Rep] [BP]</EM4>\n");
    const std::string newer = changed(pack, "\nk7=The pack's words\n", "\nk7=The pack, updated\n");
    const auto shows = [&](const char* words, const char* tag) {
        const std::string now = readFile(place);
        return GameTexts::isOurs(now) && now.find("\nk7=" + std::string(words) + "\n") != std::string::npos &&
               now.find("\n" + title + "=A contract " + tag) != std::string::npos &&
               now.find("[120 Rep]") == std::string::npos;
    };

    writeFile(place, pack);
    const GameTexts::Outcome ticked = GameTexts::write(channel, none);
    const bool first = ticked.written && shows("The pack's words", "<EM4>[BP") && readFile(saved) == pack;
    const GameTexts::Outcome blueprint = GameTexts::write(channel, all);   // the last one missing has come in
    const bool again = blueprint.written && shows("The pack's words", "[BP") && readFile(saved) == pack;
    allPassed &= check(first && again && filesThere() == 2,
                       "an English pack stays in the game with Bedrock's marks in it, copied byte for byte to "
                       "global.ini.before-bedrock, and is written from that copy again after a new blueprint (" +
                           ticked.note + ")");
    writeFile(place, newer);   // the pack's updater, over Bedrock's file
    const bool updated = GameTexts::write(channel, all).written && shows("The pack, updated", "[BP") &&
                         readFile(saved) == newer;
    const GameTexts::Outcome unticked = GameTexts::remove(channel);
    allPassed &= check(updated && readFile(place) == newer && filesThere() == 1,
                       "a newer pack laid over Bedrock's file is the one written into, and comes back byte for byte "
                       "when unticked (" + unticked.note + ")");

    // a translation in the english folder: a third of its values the game's still
    const std::string german = asTranslation(game);
    writeFile(place, german);
    const GameTexts::Outcome into = GameTexts::write(channel, none);
    const std::string stands = readFile(place);
    const bool stays = into.written && readFile(saved) == german && GameTexts::isOurs(stands) &&
                       iniLine(stands, "k170") == "k170=eine Zeile Text" &&
                       iniLine(stands, title).rfind(title + "=Ein Auftrag <EM4>[BP", 0) == 0;
    GameTexts::remove(channel);
    allPassed &= check(stays && readFile(place) == german && filesThere() == 1,
                       "a translation in the english folder stays in the game with Bedrock's marks behind its words, and "
                       "comes back byte for byte (" + into.note + ")");

    // VerseKit's lines, in a pack and in Bedrock's own file
    const std::string menu = "Frontend_PU_Version,P=Alpha 5.0\\nVerseKit 5.13.1\n";
    std::string bedrocks;
    GameTexts::compose(game, [](int) { return false; }, bedrocks);
    bool alone = true;
    std::string said;
    for (const std::string& theirs : {pack + menu, "\xEF\xBB\xBF" + menu + bedrocks.substr(3)}) {
        writeFile(place, theirs);
        const GameTexts::Outcome left = GameTexts::write(channel, none);
        alone = alone && !left.written && readFile(place) == theirs && filesThere() == 1;
        said = left.note;
    }
    allPassed &= check(alone && said == "Not written - Another app edits the file",
                       "a file VerseKit writes into is left as it is (" + said + ")");
    // ...and one of its files put aside before it was left alone: Bedrock's file in the game, the copy beside it
    writeFile(place, bedrocks);
    writeFile(saved, pack + menu);
    const bool besideIt = GameTexts::write(channel, all).written && !GameTexts::isVerseKits(readFile(place)) &&
                          GameTexts::write(channel, all).written && readFile(saved) == pack + menu;
    GameTexts::remove(channel);
    allPassed &= check(besideIt && readFile(place) == pack + menu && filesThere() == 1,
                       "a copy with VerseKit's lines is not written into, Bedrock's file is kept up beside it, and the "
                       "copy comes back when unticked");

    // a folder where Bedrock's file is written before it goes into its place
    writeFile(place, pack);
    std::filesystem::create_directories(fresh / "in the way", ec);
    const GameTexts::Outcome unwritten = GameTexts::write(channel, none);
    allPassed &= check(!unwritten.written && readFile(place) == pack && !std::filesystem::exists(saved, ec) &&
                           unwritten.note.rfind("Pack unchanged - ", 0) == 0,
                       "where Bedrock's file cannot be written the pack stays in the game, with no copy beside it (" +
                           unwritten.note.substr(0, 40) + "...)");
    std::filesystem::remove_all(fresh, ec);
#ifdef _WIN32
    // Windows alone refuses to replace a file another program has open...
    {
        std::ifstream open(place, std::ios::binary);
        const GameTexts::Outcome held = GameTexts::write(channel, none);
        allPassed &= check(!held.written && readFile(place) == pack && filesThere() == 1,
                           "a pack another program has open is not written over (" + held.note + ")");
    }
    // ...and to open one it has for itself: Bedrock's file with the pack in it, then the pack's copy
    GameTexts::write(channel, none);
    const std::string merged = readFile(place);
    bool kept = GameTexts::isOurs(merged);
    for (const auto& one : {place, saved}) {
        const HANDLE itsOwn = CreateFileW(one.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        const GameTexts::Outcome unread = GameTexts::write(channel, all);
        const GameTexts::Outcome unremoved = GameTexts::remove(channel);
        CloseHandle(itsOwn);
        kept = kept && itsOwn != INVALID_HANDLE_VALUE && !unread.written && readFile(place) == merged &&
               readFile(saved) == pack;
        said = unread.note + " / " + unremoved.note;
    }
    allPassed &= check(kept, "where Bedrock's file or the pack's copy cannot be read, both stay as they are (" + said +
                                 ")");
    std::filesystem::remove(saved, ec);
#endif
    std::filesystem::remove(place, ec);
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
        // record names the ladder, not how much. And of those that share its
        // title only some pay a blueprint - [BP*], not [BP] -: the ones within
        // Stanton do not.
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
                                               " <EM4>[BP*]</EM4>\r\n") != std::string::npos &&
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

        std::string cfg;
        bool added = false;
        allPassed &= check(GameTexts::gameLanguage(cfg, added) == "english" && added && cfg == "g_language = english\r\n",
                           "an empty user.cfg is told g_language = english");
        cfg = "r_displayinfo = 0\r\ng_languageAudio = english";
        allPassed &= check(GameTexts::gameLanguage(cfg, added) == "english" && added &&
                               cfg == "r_displayinfo = 0\r\ng_languageAudio = english\r\ng_language = english\r\n",
                           "g_languageAudio is not g_language");
        cfg = "g_language = English\r\n";
        allPassed &= check(GameTexts::gameLanguage(cfg, added) == "english" && !added,
                           "a user.cfg that asks for english is left as it is");
        cfg = "g_language=german_(germany)\n";
        const std::string language = GameTexts::gameLanguage(cfg, added);
        allPassed &= check(!added && language == "german_(germany)" && cfg == "g_language=german_(germany)\n",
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
        std::string french = title + "=Un contrat\r\n";
        for (int i = 0; i < 9; i++) french += "k" + std::to_string(i) + "=une ligne\r\n";
        entry("Data\\Localization\\french_(france)\\global.ini", 0, french, french.size(), false);
        const uint64_t dirAt = zip.size();
        zip += dir;
        const uint64_t end64At = zip.size();
        put32(zip, 0x06064b50); put64(zip, 44); put16(zip, 45); put16(zip, 45); put32(zip, 0); put32(zip, 0);
        put64(zip, 3); put64(zip, 3); put64(zip, dir.size()); put64(zip, dirAt);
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
                           "a USER.cfg set to a language that has no texts is read in its spelling, and nothing is "
                           "written (" + german.note + ")");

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
        checkTextsOfHotfix(allPassed, zip);
        checkGameTextTerms(allPassed);
        checkTextMerge(allPassed, title, withP);
        checkTranslationMerge(allPassed, title, withP);
        checkMarkedPack(allPassed, channel, ini, title);
        checkOtherLanguages(allPassed, channel, ini, french, title);
    }
}

}  // namespace selftest_detail
