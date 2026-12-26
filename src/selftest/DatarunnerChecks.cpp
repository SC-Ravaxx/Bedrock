// The self-test of UEX Datarunner: the commodity terminal's card and lines, and
// the report as UEX wants it - pages, sending, answers, the five minutes.
#include "SelfTestSupport.h"

namespace {

// A name as the checks compare it: its letters and figures alone, upper case
std::string lettersOf(const std::string& s) {
    std::string out;
    for (unsigned char c : s) {
        if (std::isalnum(c)) out += (char)std::toupper(c);
    }
    return out;
}

}  // namespace

namespace selftest_detail {

void checkDatarunnerCard(bool& allPassed) {
    // --- UEX Datarunner: the commodity terminal's card, its lines as the
    //     reader takes them - the stock's level in the game's words, the
    //     stock, the price of a SCU or of one cargo box, the name with its
    //     figures exact ---
    {
        bool unitA = true, unitB = false, unitC = true, unitD = true;
        int exact = -1, slipped = -1, margin = 0, slippedAside = -1, marginAside = 0;
        const bool levels =
            SCMiner::commodityLevelIn("MAX INVENTORY", &exact) == 7 && exact == 0 &&
            // a slip in the word that tells the levels apart leaves another
            // level near; one in INVENTORY does not
            SCMiner::commodityLevelIn("HAX INVENTORY", &slipped, &margin) == 7 && slipped == 1 && margin == 2 &&
            SCMiner::commodityLevelIn("MAX INVENTOR", &slippedAside, &marginAside) == 7 && slippedAside == 1 &&
            marginAside >= 3 &&
            SCMiner::commodityLevelIn("VERY LOV INVENTORY") == 2 && SCMiner::commodityLevelIn("Low Inventory") == 3 &&
            SCMiner::commodityLevelIn("HEDIUN INVENTORY") == 4 && SCMiner::commodityLevelIn("Very High Inventory") == 6 &&
            SCMiner::commodityLevelIn("Out of Stock") == 1 && SCMiner::commodityLevelIn("No Inventory") == 1 &&
            SCMiner::commodityLevelIn("Inventory Updating") == 0 && SCMiner::commodityLevelIn("NOW INVENTORY") == -1 &&
            SCMiner::commodityLevelIn("INVENTORY") == -1 && SCMiner::commodityLevelIn("NAX INVENTORY") == 7 &&
            SCMiner::commodityLevelIn("SHOP QUANTITY") == -1 &&
            std::string(SCMiner::commodityLevelWords(7)) == "MAX INVENTORY" &&
            std::string(SCMiner::commodityLevelWords(1)) == "OUT OF STOCK" &&
            std::string(SCMiner::commodityLevelWords(0)).empty();
        allPassed &= check(levels, "a commodity card's level in the game's words, exactly or with a slip, on UEX's scale");
        const bool figures =
            SCMiner::parseShopQuantity("24,000 SCU") == 24000 && SCMiner::parseShopQuantity("4SCU") == 4 &&
            SCMiner::parseShopQuantity("OSCU") == 0 && SCMiner::parseShopQuantity("0 SCU") == 0 &&
            SCMiner::parseShopQuantity("lOSCU") == 10 && SCMiner::parseShopQuantity("MAXSCU") == -1 &&
            SCMiner::parseShopQuantity("1,O5O SCU") == 1050 && SCMiner::parseShopQuantity("24,00 SCU") == -1 &&
            SCMiner::parseShopQuantity("SHOP QUANTITY") == -1 && SCMiner::parseShopQuantity("1050 SCU") == -1 &&
            SCMiner::parseShopQuantity("000 SCU") == -1 && SCMiner::parseShopQuantity("0 SCU") == 0 &&
            SCMiner::parseCommodityPrice("4.167/SCU", unitA) == 4167 && !unitA &&
            SCMiner::parseCommodityPrice("02.850/SCU", unitA) == -1 &&
            SCMiner::parseCommodityPrice("\xC2\xA4" "1,879/Units", unitB) == 1879 && unitB &&
            SCMiner::parseCommodityPrice("316/SCU", unitC) == 316 && !unitC &&
            SCMiner::parseCommodityPrice("1,108", unitC) == -1 && SCMiner::parseCommodityPrice("1316/SCU", unitC) == -1 &&
            // the currency sign is no figure: the 6,705 after it is 6,705
            // (another tool took the sign for a 9, and sent 96,705)
            SCMiner::parseCommodityPrice("\xC2\xA4" "6,705/SCU", unitD) == 6705 && !unitD &&
            SCMiner::parseCommodityPrice("96705/SCU", unitD) == -1;
        allPassed &= check(figures, "a commodity card's stock and price: thousands set off by commas, no nought in front, "
                                    "the currency sign no figure, a price per SCU or per cargo box");
        const bool totals = SCMiner::parseCargoTotal("Total: 1 SCU") == 1 && SCMiner::parseCargoTotal("Total: 8 SCU") == 8 &&
                            SCMiner::parseCargoTotal("Total:16SCU") == 16 && SCMiner::parseCargoTotal("TOTAL 1,024 SCU") == 1024 &&
                            SCMiner::parseCargoTotal("Total: l SCU") == 1 && SCMiner::parseCargoTotal("Tatal: 1 SCU") == 1 &&
                            SCMiner::parseCargoTotal("Total:L SCU") == 1 && SCMiner::parseCargoTotal("Total: B SCU") == 8 &&
                            SCMiner::parseCargoTotal("Total: LOW SCU") == -1 &&
                            SCMiner::parseCargoTotal("Est. Loading Time 00:02:00") == -1 &&
                            SCMiner::parseCargoTotal("1 UNITS") == -1 && SCMiner::parseCargoTotal("Total:") == -1 &&
                            SCMiner::parseCargoTotal("Total: 1") == -1 && SCMiner::parseCargoTotal("") == -1;
        allPassed &= check(totals, "the foot of a card opened for buying: \"Total: 8 SCU\", the box picked times the units");
        const bool named = SCMiner::commodityNamed("SHIP AMMUNITION SIZE 1", "Ship Ammunition - Size 1") &&
                           !SCMiner::commodityNamed("SHIP AMMUNITION SIZE 2", "Ship Ammunition - Size 1") &&
                           SCMiner::commodityNamed("Ship Ammunition- Sizel", "Ship Ammunition - Size 1") &&
                           SCMiner::commodityNamed("HEPHAESTANITE", "Hephaestanite") &&
                           SCMiner::commodityNamed("Agricultural Supplies", "Agricultural Supplies") &&
                           !SCMiner::commodityNamed("IRON", "Tin");
        allPassed &= check(named, "a commodity card's name: the letters with a slip or two, the figures exact");
        // ...and how sure each value is: two readings that agree, the
        // game's words exactly; a box's price none for UEX
        SCMiner::CommodityCard card;
        card.level = 7;
        card.levelSlips = 0;
        card.stock = 1050;
        card.stockReads = 2;
        card.price = 4167;
        card.priceReads = 2;
        SCMiner::CommodityCard slip = card;
        slip.levelSlips = 1;
        slip.levelMargin = 3;
        SCMiner::CommodityCard once = card;
        once.levelSlips = 1;
        once.levelMargin = 2;
        once.stockReads = 1;
        once.priceReads = 1;
        SCMiner::CommodityCard box = card;
        box.perUnit = true;
        SCMiner::CommodityCard empty = card;
        empty.level = 1;
        using SCMiner::Certainty;
        const bool sure = card.levelSure() == Certainty::Sure && card.stockSure() == Certainty::Sure &&
                          card.priceSure() == Certainty::Sure && slip.levelSure() == Certainty::Sure &&
                          once.levelSure() == Certainty::Check &&
                          once.stockSure() == Certainty::Check && once.priceSure() == Certainty::Check &&
                          box.priceSure() == Certainty::Missing && empty.stockSure() == Certainty::Check &&
                          SCMiner::CommodityCard().levelSure() == Certainty::Missing &&
                          SCMiner::CommodityCard().stockSure() == Certainty::Missing &&
                          SCMiner::CommodityCard().priceSure() == Certainty::Missing;
        allPassed &= check(sure, "how sure a card's values are: sure where two readings agree or the words are the "
                                 "game's, to check where read once, missing where a cargo box is picked");
        // ...but one unit of the 1 SCU box is a SCU: its price stands, where
        // "Total: 1 SCU" was made out at both sizes - not once, not 8 SCU
        SCMiner::CommodityCard oneBox = box;
        oneBox.totalScu = 1;
        oneBox.totalReads = 2;
        SCMiner::CommodityCard oneBoxOnce = oneBox;
        oneBoxOnce.totalReads = 1;
        SCMiner::CommodityCard eightBox = oneBox;
        eightBox.totalScu = 8;
        const bool oneScu = oneBox.oneScuBox() && oneBox.priceSure() == Certainty::Sure && !oneBoxOnce.oneScuBox() &&
                            oneBoxOnce.priceSure() == Certainty::Missing && !eightBox.oneScuBox() &&
                            eightBox.priceSure() == Certainty::Missing && !box.oneScuBox() && !card.oneScuBox();
        allPassed &= check(oneScu, "a card opened on the 1 SCU box, one unit of it: its price per unit is the price per "
                                   "SCU, where \"Total: 1 SCU\" was read twice");
    }
}

void checkDatarunnerReport(bool& allPassed) {
    // --- UEX Datarunner: the report as UEX's documentation writes it - one
    //     side of the list, the cargo box sizes per row where the log has
    //     them, the game version, the picture's date, the picture -, UEX's
    //     answers, the terminal the log saw fill, and the five minutes kept
    //     over a restart ---
    {
        namespace R = SCMiner::UexReports;
        namespace D = SCMiner::Datarunner;
        SCMiner::UexPriceRow argon, iron;
        argon.commodity = 111;
        argon.price = 316;
        argon.stock = 24000;
        argon.level = 7;
        argon.boxes = "1,2,4,8,16,24,32";
        iron.commodity = 44;
        iron.price = 2850;
        iron.stock = 4;
        iron.level = 2;
        const std::string bought = R::priceReport(252, false, {argon, iron}, 1791700000, "4.10.2", "QUJD", true);
        SCMiner::UexPriceRow waste;
        waste.commodity = 192;
        waste.price = 229.5;
        waste.stock = 0;
        waste.level = 1;
        waste.boxes = "8\",\"x";
        const std::string sold = R::priceReport(436, true, {waste}, 0, "", "", false);
        const bool bodies =
            bought == "{\"id_terminal\":252,\"type\":\"commodity\",\"is_production\":1,\"prices\":["
                      "{\"id_commodity\":111,\"price_buy\":316,\"scu_buy\":24000,\"status_buy\":7,"
                      "\"container_sizes\":\"1,2,4,8,16,24,32\"},"
                      "{\"id_commodity\":44,\"price_buy\":2850,\"scu_buy\":4,\"status_buy\":2}],"
                      "\"game_version\":\"4.10.2\",\"date_added\":1791700000,\"screenshot\":\"QUJD\"}" &&
            sold == "{\"id_terminal\":436,\"type\":\"commodity\",\"is_production\":0,\"prices\":["
                    "{\"id_commodity\":192,\"price_sell\":229.5,\"scu_sell\":0,\"status_sell\":1}]}" &&
            bought.find("_sell") == std::string::npos && sold.find("_buy") == std::string::npos &&
            R::base64((const unsigned char*)"Man", 3) == "TWFu" && R::base64((const unsigned char*)"Ma", 2) == "TWE=" &&
            R::base64((const unsigned char*)"M", 1) == "TQ==";
        allPassed &= check(bodies, "a Datarunner report as UEX's documentation writes it: one side of the list, the "
                                   "box sizes per row where known, the game version, the date and the picture where "
                                   "there is one, and nothing else");
        std::string user;
        const std::vector<std::string> ids = R::reportIds(
            "{\"status\":\"ok\",\"http_code\":200,\"data\":{\"ids_reports\":[\"964307\",\"964311\"],\"date_added\":"
            "\"1787083440\",\"username\":\"Runner\"},\"message\":\"\"}");
        auto said = [](const char* status) { return R::verdict(400, std::string("{\"status\":\"") + status + "\"}"); };
        const bool answers =
            R::verdict(200, "{\"status\":\"ok\",\"data\":{\"ids_reports\":[\"964307\"],\"username\":\"Runner\"}}", &user)
                .empty() &&
            user == "Runner" && ids == std::vector<std::string>{"964307", "964311"} &&
            R::reportIds("{\"status\":\"ok\",\"data\":{\"ids_reports\":[0]}}") == std::vector<std::string>{"0"} &&
            R::reportIds("{\"status\":\"duplicated_report\"}").empty() &&
            said("duplicated_report") == "Already reported in the last 5 minutes" &&
            said("screenshot_required").find("screenshot") != std::string::npos &&
            said("screenshot_length_exceeds_limit").find("10 MB") != std::string::npos &&
            said("invalid_game_version").find("game version") != std::string::npos &&
            said("ptu_reports_not_allowed").find("PTU") != std::string::npos &&
            said("too_many_reports").find("30 minutes") != std::string::npos &&
            said("max_rows_exceeded").find("500") != std::string::npos &&
            said("user_not_allowed").find("this account") != std::string::npos &&
            said("user_disabled").find("blocked") != std::string::npos &&
            said("invalid_date").find("date") != std::string::npos &&
            said("terminal_not_found").find("Terminal") != std::string::npos &&
            said("has_both_price_buy_and_price_sell") == "UEX responded: has both price buy and price sell" &&
            R::accountTrouble(400, "{\"status\":\"user_not_allowed\"}") == "datarunner" &&
            R::duplicateNamed("{\"status\":\"duplicated_report\",\"report\":\"44\"}") == "44" &&
            R::duplicateNamed("{\"status\":\"duplicated_report\",\"data\":{\"report\":{\"id_commodity\":44}}}") == "44" &&
            R::duplicateNamed("{\"status\":\"duplicated_report\"}").empty() &&
            R::duplicateNamed("{\"status\":\"ok\",\"report\":\"44\"}").empty();
        allPassed &= check(answers, "UEX's answers to a Datarunner report: its ids, each refusal in the window's words, "
                                    "the row a duplicate stopped at");

        // the channel of a screenshot folder: HOTFIX is LIVE's servers
        const bool channels = D::channelOf("C:/Games/StarCitizen/LIVE/ScreenShots") == "LIVE" &&
                              D::channelOf("C:/Games/StarCitizen/HOTFIX/ScreenShots") == "LIVE" &&
                              D::channelOf("C:/Games/StarCitizen/PTU/ScreenShots") == "PTU" &&
                              D::channelOf("C:/Games/StarCitizen/EPTU/ScreenShots") == "PTU" &&
                              D::channelOf("C:/Games/StarCitizen/TECH-PREVIEW/ScreenShots") == "PTU" &&
                              D::channelOf("C:/Games/StarCitizen/LIVE") == "LIVE" &&
                              D::channelOf("D:/Pictures").empty() &&
                              D::screenshotsBeside("C:/Games/StarCitizen/LIVE/Game.log") ==
                                  std::filesystem::path("C:/Games/StarCitizen/LIVE") / "ScreenShots" &&
                              D::screenshotsBeside("").empty();
        allPassed &= check(channels, "a screenshot folder's channel: LIVE and HOTFIX are LIVE, PTU, EPTU and "
                                     "TECH-PREVIEW are PTU, any other folder neither");

        // the terminal the log saw fill - its shop, the place, the sizes of
        // what it sells; the player's own boxes in lines of the same name
        // are no list (Everus Harbor's admin office, 11 October 2026)
        SCMiner::TradeBook book;
        const std::string filling = "<2026-10-11T21:48:41.127Z> [Notice] <CEntityComponentCommodityUIProvider::"
                                    "LoadShopInventoryData::<lambda_1>::operator ()> AddingCommodityBox - "
                                    "playerId[1] shopId[863685056484] shopName[SCShop_Admin_lt_base_g] "
                                    "commodityName[ResourceType.";
        const std::string team = " [Team_CoreGameplayFeatures][Shops][UI]\r";
        book.live("<2026-10-11T21:40:00.000Z> [Notice] <RequestLocationInventory> Player[Someone] requested inventory "
                  "for Location[RR_JP_StantonPyro] [Team_CoreGameplayFeatures][Inventory]");
        book.live(filling + "Titanium] Available Box Sizes:  boxSize[8] boxSize[16] boxSize[24] boxSize[32]" + team);
        book.live(filling + "ShipAmmoSize4] Available Box Sizes:  boxSize[1] boxSize[2] boxSize[4] boxSize[8] "
                            "boxSize[16] boxSize[24] boxSize[32]" + team);
        book.live(filling + "RMC] Available Box Sizes:  boxSize[1] boxSize[3] boxSize[64]" + team);
        book.live("<2026-10-11T21:48:44.000Z> [Notice] <CEntityComponentCommodityUIProvider::AddPlayerCommodityItem> "
                  "AddingCommodityBox - playerId[1] shopId[863685056484] shopName[SCShop_Admin_lt_base_g] "
                  "commodityName[] Cargo Box Data:  [2 | unitAmount[62]]" + team);
        book.live("<2026-10-11T21:55:00.000Z> [Notice] <CEntityComponentCommodityUIProvider::LoadShopInventoryData::"
                  "<lambda_1>::operator ()> AddingCommodityBox - playerId[1] shopId[111] "
                  "shopName[SCShop_Trdpst_Warehouse_OTLW_Int_A] commodityName[ResourceType.Scrap] Available Box "
                  "Sizes:  boxSize[1] boxSize[2]" + team);
        const long long at = SCMiner::TradeBook::millisOf("2026-10-11T21:48:41.127");
        const SCMiner::TradeBook::TerminalFill* first = book.terminalAt(at + 60000, 30 * 60000);
        const SCMiner::TradeBook::TerminalFill* second = book.terminalAt(at + 10 * 60000, 30 * 60000);
        std::string resource, sizes;
        const bool fills =
            book.terminalFills().size() == 2 && first && first->ms == at && first->shop == "SCShop_Admin_lt_base_g" &&
            first->place == "Pyro Gateway (Stanton)" && first->boxes.size() == 3 &&
            first->boxes.at("Titanium") == "8,16,24,32" && first->boxes.at("ShipAmmoSize4") == "1,2,4,8,16,24,32" &&
            first->boxes.at("RMC") == "1,3,64" && second && second->boxes.size() == 1 &&
            second->boxes.at("Scrap") == "1,2" && !book.terminalAt(at - 1000, 30 * 60000) &&
            !book.terminalAt(at + 120 * 60000, 30 * 60000) &&
            !SCMiner::TradeBook::parseBoxes("<2026-10-11T21:48:44.000Z> AddingCommodityBox - commodityName[] Cargo Box "
                                            "Data:  [2 | unitAmount[62]]", resource, sizes) &&
            at == 1791755321127LL && SCMiner::TradeBook::millisOf("noon") == -1 &&
            D::boxesUexTakes("8,16,24,32") && !D::boxesUexTakes("1,3,64") && !D::boxesUexTakes("");
        // ...and a terminal in use: the last line of one, whatever it lists
        const bool used = book.terminalUsedMs() == SCMiner::TradeBook::millisOf("2026-10-11T21:55:00.000") &&
                          book.terminalUsedShop() == "SCShop_Trdpst_Warehouse_OTLW_Int_A" &&
                          SCMiner::TradeBook().terminalUsedMs() == 0;
        allPassed &= check(used, "a commodity terminal in use, from the game's log: the time and the shop of its last line");
        allPassed &= check(fills, "a terminal's list filling, from the game's log: its shop, the place, the box sizes of "
                                  "what it sells - the one filled last before a picture, within half an hour");
        const bool resources = SCMiner::TradeBook::resourceIs("ShipAmmoSize4", "Ship Ammunition - Size 4") &&
                               !SCMiner::TradeBook::resourceIs("ShipAmmoSize4", "Ship Ammunition - Size 1") &&
                               SCMiner::TradeBook::resourceIs("RMC", "Recycled Material Composite") &&
                               SCMiner::TradeBook::resourceIs("PlasmaFuel", "Hydrogen Fuel") &&
                               !SCMiner::TradeBook::resourceIs("Hydrogen", "Hydrogen Fuel") &&
                               SCMiner::TradeBook::resourceIs("ShipCountermeasuresDecoy", "Ship Decoy Countermeasures") &&
                               SCMiner::TradeBook::resourceIs("Etam", "E'tam") &&
                               SCMiner::TradeBook::resourceIs("LifeCureMedsticks", "LifeCure Medsticks") &&
                               SCMiner::TradeBook::resourceIs("CK13SeedBlend", "CK13-GID Seed Blend") &&
                               SCMiner::TradeBook::resourceIs("Titanium", "Titanium") &&
                               !SCMiner::TradeBook::resourceIs("Titanium", "Titanium (Ore)");
        allPassed &= check(resources, "a resource's name in the game's records read as the commodity UEX writes so");

        // a picture's rows matched to UEX's commodities and its terminal:
        // a name letter for letter is sure, one with a slip to check, the
        // log's list first; the box sizes for the BUY list only, and only
        // where UEX takes them all
        SCMiner::UexDirectory uex;
        std::string why;
        const bool uexRead = uex.read(
            "{\"status\":\"ok\",\"data\":[{\"id\":252,\"type\":\"commodity\",\"name\":\"Admin - Pyro Gateway "
            "(Stanton)\",\"nickname\":\"Pyro Gateway (Stanton)\",\"space_station_name\":\"Pyro Gateway (Stanton)\","
            "\"is_available\":1},{\"id\":18,\"type\":\"commodity\",\"name\":\"CBD - Central Business District - "
            "Lorville\",\"nickname\":\"CBD Lorville\",\"city_name\":\"Lorville\",\"is_available\":1},{\"id\":51,"
            "\"type\":\"commodity\",\"name\":\"Admin - L19 Residences - Metro Center - Lorville\",\"nickname\":"
            "\"Lorville L19\",\"city_name\":\"Lorville\",\"is_available\":1}]}",
            "{\"status\":\"ok\",\"data\":[{\"id\":234,\"name\":\"Titanium\"},{\"id\":204,\"name\":\"Ship Ammunition - "
            "Size 4\"},{\"id\":201,\"name\":\"Ship Ammunition - Size 1\"},{\"id\":151,\"name\":\"Recycled Material "
            "Composite\"},{\"id\":30,\"name\":\"Gold\"},{\"id\":31,\"name\":\"Gald\"}]}",
            "{\"status\":\"ok\",\"data\":[]}", why);
        D::Shot shot;
        shot.side = 1;
        auto rowOf = [](const char* name) {
            D::Row row;
            row.read = name;
            return row;
        };
        shot.rows = {rowOf("TITANIUM"), rowOf("SHIP AMMUNITION - SIZE 4"), rowOf("RECYCLED MATERIAL COMPOSITE"),
                     rowOf("Ship Ammunition- Sizel"), rowOf("GXLD"), rowOf("UNOBTAINIUM")};
        D::match(shot, uex, first);
        D::Shot selling = shot;
        selling.side = 2;
        D::match(selling, uex, first);
        D::Shot lorville;
        SCMiner::TradeBook::TerminalFill city;
        city.shop = "SCShop_Admin_hur_cbd";
        city.place = "Lorville";
        D::match(lorville, uex, &city);
        using SCMiner::Certainty;
        std::string named;
        Certainty how = Certainty::Sure;
        const bool matched =
            uexRead && shot.terminal == 252 && shot.terminals.size() == 1 && shot.rows[0].commodity == 234 &&
            shot.rows[0].nameSure == Certainty::Sure && shot.rows[0].boxes == "8,16,24,32" &&
            shot.rows[1].commodity == 204 && shot.rows[1].name == "Ship Ammunition - Size 4" &&
            shot.rows[1].boxes == "1,2,4,8,16,24,32" && shot.rows[2].commodity == 151 && shot.rows[2].boxes.empty() &&
            shot.rows[3].commodity == 201 && shot.rows[3].nameSure == Certainty::Check &&
            shot.rows[4].commodity == 0 && shot.rows[4].nameSure == Certainty::Missing &&
            shot.rows[5].commodity == 0 && selling.rows[0].commodity == 234 && selling.rows[0].boxes.empty() &&
            selling.rows[1].commodity == 204 && selling.rows[1].boxes.empty() &&
            D::nearestCommodities("GXLD", uex.commodityNames(), 2) ==
                std::vector<std::pair<std::string, int>>{{"Gold", 30}, {"Gald", 31}} &&
            D::nearestCommodities("SHIP AMMUNITION", uex.commodityNames(), 1).front().second == 204 &&
            lorville.terminal == 0 && lorville.terminals.size() == 2 &&
            D::matchCommodity("GXLD", uex.commodityNames(), {30}, named, how) == 30 && how == Certainty::Check &&
            D::matchCommodity("", uex.commodityNames(), {}, named, how) == 0 && how == Certainty::Missing;
        // the 1 SCU box read as picked where the log lists none for the
        // commodity (Titanium: 8 to 32): "Total: 1 SCU" misread, the price
        // one box's after all - where it lists one, the price stands
        D::Shot picked;
        picked.side = 1;
        picked.rows = {rowOf("TITANIUM"), rowOf("SHIP AMMUNITION - SIZE 4")};
        for (D::Row& row : picked.rows) {
            row.oneScuBox = true;
            row.price = 7681;
            row.priceSure = Certainty::Sure;
        }
        D::match(picked, uex, first);
        const bool oneScuListed = picked.rows[0].perUnit && !picked.rows[0].oneScuBox &&
                                  picked.rows[0].priceSure == Certainty::Missing && !picked.rows[1].perUnit &&
                                  picked.rows[1].oneScuBox && picked.rows[1].priceSure == Certainty::Sure;
        allPassed &= check(oneScuListed, "the 1 SCU box read as picked stands only where the game's log lists one for the "
                                         "commodity");
        allPassed &= check(matched, "a Datarunner picture's rows matched to UEX: a name letter for letter sure, one with "
                                    "a slip to check, the log's list first, the nearest names to pick from; box sizes "
                                    "where UEX takes them all, the log's of what the terminal sells only; both of "
                                    "Lorville's terminals to pick from");

        // The raw materials at a refinery's ore sales, by the game's names and
        // by those of a language pack (StarStrings, ExoAE), as UEX lists them
        {
            const std::vector<std::pair<std::string, int>> raw = {
                {"Ice (Raw)", 1},           {"Pressurized Ice", 2}, {"Silicon", 3},        {"Silicon (Raw)", 4},
                {"Hephaestanite (Raw)", 5}, {"Hephaestanite", 6},   {"Ouratite (Raw)", 7}, {"Ouratite", 8}};
            auto sureOf = [&](const char* read) {
                std::string name;
                Certainty sure = Certainty::Missing;
                const int id = D::matchCommodity(read, raw, {}, name, sure);
                return sure == Certainty::Sure ? id : 0;
            };
            const bool byGame = sureOf("RAW ICE") == 1 && sureOf("RAW SILICON") == 4 && sureOf("HEPHAESTANITE (R)") == 5 &&
                                sureOf("RAW OURATITE") == 7;
            const bool byPack = sureOf("ICE (RAW)") == 1 && sureOf("SILICON (RAW)") == 4 && sureOf("HEPH (RAW)") == 5 &&
                                sureOf("OURATITE (RAW)") == 7;
            const bool refinedToo = sureOf("PRESSURIZED ICE") == 2 && sureOf("SILICON") == 3 &&
                                    sureOf("HEPHAESTANITE") == 6 && sureOf("OURATITE") == 8;
            allPassed &= check(byGame && byPack && refinedToo,
                               "a raw material on a commodity card is UEX's, by the game's name (RAW ICE, HEPHAESTANITE (R)) "
                               "and a language pack's (HEPH (RAW)), never the refined one");
        }

        // At a People's Service Station the log names the terminal by its
        // code, AsteroidClusterBase_Nyx_Social_Keeger_003 for Theta, and the
        // app's place is the Keeger Belt around it, which UEX has no terminal
        // by: the station picks the terminal (Theta's admin office, 5.0 PTU
        // 13238477, 20 November 2026). A code the app does not know leaves
        // no station behind.
        {
            SCMiner::TradeBook pss;
            auto request = [](const char* stamp, const char* code) {
                return std::string("<") + stamp + "> [Notice] <RequestLocationInventory> Player[Someone] requested "
                       "inventory for Location[" + code + "] [Team_CoreGameplayFeatures][Inventory]";
            };
            auto fillLine = [&](const char* stamp, const char* shopId) {
                return std::string("<") + stamp + "> [Notice] <CEntityComponentCommodityUIProvider::"
                       "LoadShopInventoryData::<lambda_1>::operator ()> AddingCommodityBox - playerId[1] shopId[" +
                       shopId + "] shopName[SCShop_AdminOffice_Nyx_SocialStation] commodityName[ResourceType."
                       "CompBoard] Available Box Sizes:  boxSize[1] boxSize[2] boxSize[4] boxSize[8]" + team;
            };
            pss.live(request("2026-11-20T06:30:23.558Z", "AsteroidClusterBase_Nyx_Social_Keeger_003"));
            pss.live(fillLine("2026-11-20T06:33:02.098Z", "877246964072"));
            pss.live(request("2026-11-20T07:10:00.000Z", "AsteroidClusterBase_Nyx_Social_Keeger_001"));
            pss.live(fillLine("2026-11-20T07:12:00.000Z", "877246964999"));
            pss.live(request("2026-11-20T07:40:00.000Z", "Some_Outpost_Nobody_Knows"));
            pss.live(fillLine("2026-11-20T07:41:00.000Z", "877246965000"));
            auto fillAt = [&](const char* stamp) {
                return pss.terminalAt(SCMiner::TradeBook::millisOf(stamp) + 1000, 30 * 60000);
            };
            const SCMiner::TradeBook::TerminalFill* theta = fillAt("2026-11-20T06:33:02.098");
            const SCMiner::TradeBook::TerminalFill* alpha = fillAt("2026-11-20T07:12:00.000");
            const SCMiner::TradeBook::TerminalFill* unknown = fillAt("2026-11-20T07:41:00.000");
            auto station = [](int id, const char* name) {
                return "{\"id\":" + std::to_string(id) + ",\"type\":\"commodity\",\"name\":\"Admin - " +
                       std::string(name) + "\",\"nickname\":\"" + name + "\",\"space_station_name\":\"" + name +
                       "\",\"orbit_name\":\"" + name + "\",\"is_available\":1}";
            };
            SCMiner::UexDirectory stations;
            std::string whyNot;
            const bool stationsRead = stations.read(
                "{\"status\":\"ok\",\"data\":[" + station(830, "People's Service Station Alpha") + "," +
                    station(839, "People's Service Station Theta") + "," +
                    station(843, "People's Service Station Lambda") + "," +
                    station(855, "People's Service Station Delta") + "]}",
                "{\"status\":\"ok\",\"data\":[{\"id\":42,\"name\":\"Compboard\"}]}", "{\"status\":\"ok\",\"data\":[]}",
                whyNot);
            D::Shot atTheta, atAlpha, atUnknown;
            atTheta.side = atAlpha.side = atUnknown.side = 2;
            if (theta) D::match(atTheta, stations, theta);
            if (alpha) D::match(atAlpha, stations, alpha);
            if (unknown) D::match(atUnknown, stations, unknown);
            const bool byStation =
                stationsRead && theta && alpha && unknown && theta->place == "Keeger Belt" &&
                theta->station == "People's Service Station Theta" && atTheta.terminal == 839 &&
                atTheta.terminals.size() == 1 && atTheta.place == "People's Service Station Theta" &&
                alpha->station == "People's Service Station Alpha" && atAlpha.terminal == 830 &&
                unknown->station.empty() && atUnknown.terminal == 0 && atUnknown.terminals.empty() &&
                SCMiner::stationByLocationCode("asteroidclusterbase_nyx_social_keeger_004") ==
                    "People's Service Station Lambda" &&
                SCMiner::stationByLocationCode("AsteroidClusterBase_Nyx_Social_Keeger_002") ==
                    "People's Service Station Delta" &&
                SCMiner::stationByLocationCode("Nyx_Levski").empty();
            allPassed &= check(byStation, "a People's Service Station's terminal by the station its code names "
                                          "(Keeger_003 = Theta), not by the Keeger Belt around it - and no station "
                                          "left behind by a code the app does not know");
        }

        // what stands in the way of Send, and the five minutes - kept over a
        // restart in the record of what went
        const long long now = 1791754800;
        D::Shot ready;
        ready.terminal = 252;
        ready.side = 1;
        ready.channel = "LIVE";
        ready.taken = now - 120;
        D::Row good;
        good.commodity = 234;
        good.level = 7;
        good.stock = 6000;
        good.price = 7681;
        good.nameSure = good.levelSure = good.stockSure = good.priceSure = Certainty::Sure;
        D::Row unsure = good;
        unsure.commodity = 204;
        unsure.priceSure = Certainty::Check;
        ready.rows = {good, unsure};
        D::Shot checked = ready;
        checked.rows[1].priceSure = Certainty::Sure;
        D::Shot boxPrice = checked;
        boxPrice.rows[1].perUnit = true;
        boxPrice.rows[1].name = "Ship Ammunition - Size 4";
        D::Shot noTerminal = checked;
        noTerminal.terminal = 0;
        D::Shot old = checked;
        old.taken = now - 31ll * 24 * 3600;
        D::Shot allGone = checked;
        allGone.rows[0].removed = allGone.rows[1].removed = true;
        namespace fs = std::filesystem;
        std::error_code ec;
        std::vector<D::Sent> record;   // read back as after a restart
        {
            const TempFolder temp("datarunner");
            const fs::path& folder = temp.made();
            {
                // sent a minute ago, off a picture taken under five minutes
                // before this one
                D::Sent went;
                went.terminal = 252;
                went.side = 1;
                went.commodity = 234;
                went.sent = now - 60;
                went.taken = now - 400;
                std::ofstream out(folder / "reported.txt");
                out << "refinery|Levski|1|1791000000\n" << D::sentKey(went) << "\nprice|252|3|234|1|2\n";
            }
            {
                std::ifstream in(folder / "reported.txt");
                std::string line;
                while (std::getline(in, line)) {
                    D::Sent s;
                    if (D::readSentKey(line, s)) record.push_back(s);
                }
            }
        }
        D::Shot later = checked;
        later.taken = now - 10;       // a new look, six and a half minutes after the one that went
        long long wait = 0;
        const D::Hold heldLater = D::holdOf(later, later.rows[0], record, now, &wait);
        const bool sendable =
            D::whyNotSend(checked, {}, now).empty() &&
            D::whyNotSend(ready, {}, now) == "1 value to check - Compare with the picture, then click Confirm" &&
            D::whyNotSend(boxPrice, {}, now) == "Ship Ammunition - Size 4 shows a price per unit - Remove its row, or take "
                                                "the picture again with nothing selected" &&
            D::whyNotSend(noTerminal, {}, now).rfind("Terminal not known", 0) == 0 &&
            D::whyNotSend(old, {}, now).rfind("Picture older than 30 days", 0) == 0 &&
            D::whyNotSend(allGone, {}, now).rfind("Nothing to send", 0) == 0 &&
            record.size() == 1 && D::sentKey(record[0]) == "price|252|1|234|" + std::to_string(now - 60) + "|" +
                                                               std::to_string(now - 400) &&
            D::holdOf(checked, checked.rows[0], record, now) == D::Hold::Sent &&
            D::rowsToSend(checked, record, now).size() == 1 && heldLater == D::Hold::Wait && wait == 240 &&
            D::whyNotSend(later, record, now) == "Reported less than 5 minutes ago - Send in 4 min" &&
            D::holdOf(later, later.rows[1], record, now) == D::Hold::None &&
            D::whyNotSend(later, record, now + 240).empty();
        allPassed &= check(sendable, "Send waits for every value sure, a terminal, a list and a date UEX takes; a row "
                                     "another picture of the same moment carried is left out, and the same commodity "
                                     "waits UEX's five minutes - over a restart too");
        // Bedrock's own looks at a terminal in use: the rows two looks in a
        // row show alike, on the same list of the same shop, however the
        // list moved around them, make a picture - those of them no picture
        // of that shop's list from the last half hour has; a row the player
        // took out counts as had, an opened card's and a half-read one are
        // no rows for it
        {
            auto whole = [](const char* read, int level, int stock, int price) {
                D::Row row;
                row.read = read;
                row.level = level;
                row.stock = stock;
                row.price = price;
                row.levelSure = row.stockSure = row.priceSure = Certainty::Sure;
                return row;
            };
            D::Shot look;
            look.side = 1;
            look.shop = "SCShop_Trdpst_Warehouse_OTLW_Int_A";
            look.taken = now;
            look.rows = {whole("Neon", 2, 23, 15449), whole("E'tam", 2, 5, 16295),
                         whole("LifeCure Medsticks", 7, 1600, 574)};
            const D::Shot again = look;
            D::Shot moved = look;            // a sale: E'tam's stock went down
            moved.rows[1].stock = 4;
            D::Shot scrolled = look;         // a row further down the list
            scrolled.rows = {whole("E'tam", 2, 5, 16295), whole("LifeCure Medsticks", 7, 1600, 574),
                             whole("Gold", 4, 300, 29000)};
            D::Shot sold = look;
            sold.side = 2;
            D::Shot otherShop = look;
            otherShop.shop = "SCShop_Admin_lt_base_g";
            D::Row opened = whole("Carbon", 7, 24000, 1879);
            opened.perUnit = true;
            D::Row half = whole("Gold", 4, 300, -1);
            half.priceSure = Certainty::Missing;
            D::Shot rest = look;
            rest.rows = {opened, half};
            auto had = std::make_shared<D::Shot>(look);
            had->rows = {whole("[NEON", 2, 23, 15449)};
            auto out = std::make_shared<D::Shot>(*had);
            out->rows = {whole("E'tam", 2, 5, 16295)};
            out->rows[0].removed = true;
            auto elsewhere = std::make_shared<D::Shot>(*had);
            elsewhere->shop = "SCShop_Admin_lt_base_g";
            elsewhere->rows = {whole("LifeCure Medsticks", 7, 1600, 574)};
            auto older = std::make_shared<D::Shot>(*had);
            older->taken = now - 3600;
            older->rows = {whole("LifeCure Medsticks", 7, 1600, 574)};
            const D::Shot fresh = D::newRowsOf(look, {had, out, elsewhere, older}, now - 1800);
            const D::Shot alongTheList = D::steadyRowsOf(scrolled, look);
            const D::Shot afterSale = D::steadyRowsOf(moved, look);
            D::Shot restAgain = rest;
            const bool looks = D::steadyRowsOf(again, look).rows.size() == 3 && afterSale.rows.size() == 2 &&
                               afterSale.rows[0].read == "Neon" && afterSale.rows[1].read == "LifeCure Medsticks" &&
                               alongTheList.rows.size() == 2 && alongTheList.rows[0].read == "E'tam" &&
                               D::steadyRowsOf(sold, look).rows.empty() && D::steadyRowsOf(otherShop, look).rows.empty() &&
                               D::steadyRowsOf(restAgain, rest).rows.empty() &&
                               D::newRowsOf(look, {}, now - 1800).rows.size() == 3 && fresh.rows.size() == 1 &&
                               fresh.rows[0].read == "LifeCure Medsticks" && fresh.shop == look.shop &&
                               fresh.taken == now && fresh.side == 1 && D::newRowsOf(rest, {}, now - 1800).rows.empty() &&
                               D::newRowsOf(sold, {had, out}, now - 1800).rows.size() == 3;
            allPassed &= check(looks, "Bedrock's own looks at a terminal in use: the rows two looks show alike make a "
                                      "picture, however the list moved - those no picture of that shop's list from the "
                                      "last half hour has");
        }
        // ...UEX's commodity decides where both rows have one: a name read
        // another way, or its second line missed, is the same; a list not
        // made out may be either; a list sent or put away at the terminal is
        // read no more there, one not made out with it
        {
            auto whole = [](const char* read, int commodity) {
                D::Row row;
                row.read = read;
                row.commodity = commodity;
                row.level = 7;
                row.stock = 12000;
                row.price = 8585;
                row.levelSure = row.stockSure = row.priceSure = Certainty::Sure;
                return row;
            };
            D::Shot look;
            look.side = 1;
            look.shop = "SCShop_Pyro_RestStop_Rund_Admin";
            look.taken = now;
            look.rows = {whole("Ship Noise", 209), whole("Quantum Fuel", 0), whole("Hydrogen Fuel", 104)};
            auto sent = std::make_shared<D::Shot>(look);
            sent->rows = {whole("Ship Noise Countermeasures", 209), whole("QuantumFuel", 87), whole("Hydrogen", 41)};
            const D::Shot after = D::newRowsOf(look, {sent}, now - 1800);
            D::Shot unknown = look;
            unknown.side = 0;
            D::Shot twice = look;            // LOCAL MARKET VALUE: SELLABLE CARGO over IN DEMAND
            twice.side = 2;
            twice.rows = {whole("Elespo", 0), whole("Elespo", 0), whole("Stims", 70)};
            const std::vector<std::pair<std::string, int>> done = {{"SCShop_Pyro_RestStop_Rund_Admin", 1}};
            const bool byCommodity = after.rows.size() == 1 && after.rows[0].read == "Hydrogen Fuel" &&
                                     D::newRowsOf(unknown, {sent}, now - 1800).rows.size() == 1 &&
                                     D::newRowsOf(twice, {}, now - 1800).rows.size() == 2 &&
                                     D::listDone(done, look.shop, 1) && D::listDone(done, look.shop, 0) &&
                                     !D::listDone(done, look.shop, 2) &&
                                     !D::listDone(done, "SCShop_Admin_lt_base_g", 1) && !D::listDone({}, look.shop, 1);
            allPassed &= check(byCommodity, "Bedrock's own looks: a row UEX's commodity of which was offered is not "
                                            "offered again, read however; a list sent or put away at the terminal is "
                                            "read no more there");
        }
        // The foot of the main window while Bedrock reads a terminal: the
        // rows in the picture of the list being read, out of the length the
        // game's log gives the BUY list (Levski's cargo office, 29 October
        // 2026: 4 of 14) - more rows than that, or no length, the rows
        // alone; once he has left, the one picture waiting with its rows
        {
            using SCMiner::MinerGUI;
            const std::wstring dot = L"  \u00B7  ";
            const std::wstring atTerminal = L"Reading the terminal" + dot;
            const std::wstring scroll = dot + L"Scroll down, then hold still";
            const bool whileReading =
                MinerGUI::datarunnerFootWords(true, 0, 0, 0) == atTerminal + L"Hold the list still for a moment" &&
                MinerGUI::datarunnerFootWords(true, 1, 0, 14) == atTerminal + L"Hold the list still for a moment" &&
                MinerGUI::datarunnerFootWords(true, 1, 4, 14) == atTerminal + L"4 of 14 rows" + scroll &&
                MinerGUI::datarunnerFootWords(true, 1, 24, 0) == atTerminal + L"24 rows" + scroll &&
                MinerGUI::datarunnerFootWords(true, 1, 1, 0) == atTerminal + L"1 row" + scroll &&
                MinerGUI::datarunnerFootWords(true, 1, 14, 14) == atTerminal + L"14 of 14 rows" + dot + L"Click to open" &&
                MinerGUI::datarunnerFootWords(true, 1, 16, 14) == atTerminal + L"16 rows" + scroll &&
                MinerGUI::datarunnerFootWords(true, 3, 4, 14) == atTerminal + L"4 of 14 rows" + scroll;
            allPassed &= check(whileReading, "the foot while a terminal is read: the rows of its list so far, out of the "
                                             "BUY list's length - more than that or no length, the rows alone; the "
                                             "list whole, the way to it");
            const std::wstring oneWaiting = L"1 terminal to check" + dot;
            const bool afterwards =
                MinerGUI::datarunnerFootWords(false, 1, 4, 14) == oneWaiting + L"4 of 14 rows" + dot + L"Click to open" &&
                MinerGUI::datarunnerFootWords(false, 1, 24, 0) == oneWaiting + L"24 rows" + dot + L"Click to open" &&
                MinerGUI::datarunnerFootWords(false, 1, 0, 0) == oneWaiting + L"Click to open" &&
                MinerGUI::datarunnerFootWords(false, 2, 4, 14) == L"2 terminals to check" + dot + L"Click to open" &&
                MinerGUI::datarunnerFootWords(false, 0, 0, 0).empty();
            allPassed &= check(afterwards, "the foot once the terminal is left: the one visit to a terminal waiting, "
                                           "with the rows of its pictures - two or more counted");
            // ...and the card's READY line: the rows its Send reports, of
            // every picture of the visit
            allPassed &= check(MinerGUI::datarunnerReadyWords(13) == L"READY - Click Send to report 13 rows to UEX" &&
                                   MinerGUI::datarunnerReadyWords(1) == L"READY - Click Send to report 1 row to UEX",
                               "the card's READY line: the rows Send reports");
            // the length: the fill of the picture's shop, its BUY list only
            D::Shot buyList;
            buyList.side = 1;
            buyList.shop = "SCShop_Admin_lt_base_g";
            D::Shot otherShop = buyList;
            otherShop.shop = "SCShop_Trdpst_Warehouse_OTLW_Int_A";
            D::Shot noShop = buyList;
            noShop.shop.clear();
            D::Shot market = buyList;
            market.side = 2;
            D::Shot unknown = buyList;
            unknown.side = 0;
            const bool lengths = D::listLength(buyList, first) == 3 && D::listLength(otherShop, first) == 0 &&
                                 D::listLength(noShop, first) == 0 && D::listLength(market, first) == 0 &&
                                 D::listLength(unknown, first) == 0 && D::listLength(buyList, nullptr) == 0;
            allPassed &= check(lengths, "a list's length from the game's log: the wares listed for that shop, its BUY "
                                        "list only");
        }
        // A report UEX stopped at its second row, a duplicate: the first row
        // went, the second is on UEX from the player's report of the last
        // five minutes - both held as sent, so Send goes on with the third
        // and only that. A picture whose report went whole is done.
        {
            D::Shot partly = checked;
            D::Row third = good;
            third.commodity = 30;
            partly.rows.push_back(third);
            partly.state = D::Shot::State::Partly;
            std::vector<D::Sent> onUex;
            for (int i = 0; i < 2; i++) {
                D::Sent s;
                s.terminal = partly.terminal;
                s.side = partly.side;
                s.commodity = partly.rows[i].commodity;
                s.sent = now;
                s.taken = partly.taken;
                onUex.push_back(s);
            }
            const std::vector<const D::Row*> rest = D::rowsToSend(partly, onUex, now);
            D::Shot allThere = partly;
            allThere.rows.pop_back();
            D::Shot done = checked;
            done.state = D::Shot::State::Sent;
            allPassed &= check(rest.size() == 1 && rest[0]->commodity == 30 && D::whyNotSend(partly, onUex, now).empty() &&
                                   D::whyNotSend(allThere, onUex, now).rfind("Nothing to send", 0) == 0 &&
                                   D::whyNotSend(done, {}, now).rfind("Sent - ", 0) == 0,
                               "a report UEX stopped at a duplicate: the rows before it and the duplicate held as "
                               "sent, the rows after it still to go");
        }
        // ...and what goes: the rows as checked, the BUY list's box sizes,
        // the picture's date, a picture at most 1080 tall under UEX's 10 MB
        cv::Mat wide(1440, 5120, CV_8UC3, cv::Scalar(40, 60, 80));
        for (int x = 0; x < wide.cols; x += 64) {
            cv::putText(wide, "15,960", cv::Point(x, 700), cv::FONT_HERSHEY_SIMPLEX, 0.8, cv::Scalar(230, 230, 230), 2);
        }
        checked.jpeg = D::pictureForUex(wide);
        checked.rows[0].boxes = "8,16,24,32";
        const cv::Mat back = cv::imdecode(checked.jpeg, cv::IMREAD_COLOR);
        const std::string body = D::reportBody(checked, {}, now, "4.10.2", false);
        D::Shot sellSide = checked;
        sellSide.side = 2;
        const std::string sellBody = D::reportBody(sellSide, {}, now, "4.10.2", false);
        const bool goes = back.cols == 3840 && back.rows == 1080 && checked.jpeg.size() / 3 * 4 < 10u * 1024 * 1024 &&
                          D::pictureForUex(cv::Mat()).empty() &&
                          body.rfind("{\"id_terminal\":252,\"type\":\"commodity\",\"is_production\":0,\"prices\":["
                                     "{\"id_commodity\":234,\"price_buy\":7681,\"scu_buy\":6000,\"status_buy\":7,"
                                     "\"container_sizes\":\"8,16,24,32\"},{\"id_commodity\":204,\"price_buy\":7681,",
                                     0) == 0 &&
                          body.find("\"game_version\":\"4.10.2\",\"date_added\":" + std::to_string(now - 120) +
                                    ",\"screenshot\":\"/9j/") != std::string::npos &&
                          sellBody.find("container_sizes") == std::string::npos &&
                          sellBody.find("\"price_sell\":7681") != std::string::npos;
        allPassed &= check(goes, "a Datarunner report carries the rows as checked, box sizes on the BUY list only, the "
                                 "picture's date, and the very picture - at most 1080 tall, under UEX's 10 MB");
        // Bedrock's own pictures of a list are pages: each one look of the
        // terminal as it was, cut to the terminal, its report the rows whole
        // on it; the list's open page turns to a newer look that shows all of
        // its rows whole, else the look's new rows start a page of their own.
        // A look at 5120x1440, made up: the terminal's frame bright, from 2.8
        // card widths left of the list to 0.3 right of it (the widest of his
        // terminals), the list's cards in it, card k a shade of its own
        const int listX = 2900, listW = 560, cardsFrom = 300, cardPitch = 150, cardH = 138;
        auto madeLook = [&](int count, int first, std::vector<cv::Rect>& wholes) {
            cv::Mat look(1440, 5120, CV_8UC3, cv::Scalar(14, 12, 10));
            cv::rectangle(look, cv::Rect(listX - listW * 28 / 10, 120, listW * 28 / 10 + listW + listW * 3 / 10, 1200),
                          cv::Scalar(200, 200, 200), 4);
            wholes.clear();
            for (int i = 0; i < count; i++) {
                const cv::Rect whole(listX, cardsFrom + i * cardPitch, listW, cardH);
                const int k = first + i;
                cv::rectangle(look, whole, cv::Scalar(30 + k % 40 * 5, 60 + k / 40 * 40, 120), cv::FILLED);
                wholes.push_back(whole);
            }
            return look;
        };
        // ...as the reader has it: every card whole but the `cut` lowest
        auto madeShot = [&](int count, int first, int cut = 0) {
            D::Shot shot;
            std::vector<cv::Rect> wholes;
            shot.look = madeLook(count, first, wholes);
            shot.automatic = true;
            shot.side = 1;
            shot.shop = "SCShop_Trdpst_Warehouse_OTLW_Int_A";
            shot.taken = 1000 + first;
            for (int i = 0; i < count; i++) {
                D::Row row;
                row.read = "Card " + std::to_string(first + i);
                row.level = 5;
                row.stock = 100 + first + i;
                row.price = 1000 + first + i;
                row.levelSure = row.stockSure = row.priceSure = SCMiner::Certainty::Sure;
                row.whole = row.card = wholes[i];
                row.closed = i < count - cut;
                shot.rows.push_back(row);
            }
            return shot;
        };
        // the look's own pixels in the picture UEX gets: a patch of it beside
        // the same patch of the look, cut and brought to 1080 the same way
        auto sameAsLook = [&](const std::vector<unsigned char>& jpeg, const cv::Mat& look, const cv::Rect& cut,
                              const cv::Rect& patch) {
            const cv::Mat picture = cv::imdecode(jpeg, cv::IMREAD_COLOR);
            if (picture.empty() || cut.area() <= 0 || picture.rows != 1080) return false;
            cv::Mat scaled;
            cv::resize(look(cut), scaled, picture.size(), 0, 0, cv::INTER_AREA);
            const cv::Rect at = patch & cv::Rect(0, 0, picture.cols, picture.rows);
            if (at.area() <= 0) return false;
            cv::Mat diff;
            cv::absdiff(picture(at), scaled(at), diff);
            const cv::Scalar mean = cv::mean(diff);
            return mean[0] + mean[1] + mean[2] < 12;
        };
        [&] {
            D::Shot look = madeShot(7, 0);
            D::Shot fresh = look;
            std::vector<cv::Rect> wholes;
            for (const D::Row& row : look.rows) wholes.push_back(row.whole);
            const cv::Rect crop = D::terminalOf(look.look.size(), wholes);
            cv::Mat kiosk;
            cv::inRange(look.look, cv::Scalar(190, 190, 190), cv::Scalar(255, 255, 255), kiosk);
            const int kioskInk = cv::countNonZero(kiosk);
            const bool own = !D::takeLook(nullptr, fresh, look);
            const cv::Mat uex = cv::imdecode(fresh.jpeg, cv::IMREAD_COLOR);
            const int cropW = listW * 29 / 10 + listW + listW * 2 / 5;
            const bool page =
                own && kioskInk > 0 && crop.area() > 0 && cv::countNonZero(kiosk(crop)) == kioskInk &&
                crop == cv::Rect(listX - listW * 29 / 10, 0, cropW, 1440) && fresh.cut == crop &&
                fresh.rows.size() == 7 && fresh.look.empty() && uex.rows == 1080 &&
                std::abs(uex.cols - cropW * 3 / 4) <= 1 && sameAsLook(fresh.jpeg, look.look, crop, cv::Rect(0, 0, 1700, 1080));
            allPassed &= check(page, "an automatic page: one look of the terminal as it was, cut to it - the kiosk's "
                                     "screen whole, the look's whole height -, its pixels the look's own, 1080 tall "
                                     "as UEX gets it");
        }();
        [&] {
            // the first look shows four cards; a later one, the list shown
            // taller, all four whole and three more: the page turns to it
            D::Shot first = madeShot(4, 0);
            D::Shot page = first;
            D::takeLook(nullptr, page, first);
            page.id = 1;
            const std::vector<unsigned char> before = page.jpeg;
            const D::Shot later = madeShot(7, 0);
            D::Shot fresh = later;
            fresh.rows.assign(later.rows.begin() + 4, later.rows.end());
            const bool turned = D::takeLook(&page, fresh, later);
            std::vector<cv::Rect> wholes;
            for (const D::Row& row : later.rows) wholes.push_back(row.whole);
            const cv::Rect crop = D::terminalOf(later.look.size(), wholes);
            // card 5 stands only on the later look
            const cv::Rect card5((listX - crop.x) * 3 / 4, (cardsFrom + 5 * cardPitch) * 3 / 4, listW * 3 / 4,
                                 cardH * 3 / 4);
            bool ok = turned && fresh.rows.empty() && page.rows.size() == 7 && page.cut == crop &&
                      page.jpeg != before && page.taken == later.taken &&
                      sameAsLook(page.jpeg, later.look, crop, cv::Rect(0, 0, 1700, 1080)) &&
                      !sameAsLook(page.jpeg, first.look, D::terminalOf(first.look.size(), {first.rows[0].whole}), card5);
            for (const D::Row& row : page.rows) ok &= row.closed && (row.whole & page.cut) == row.whole;
            allPassed &= check(ok, "a look that shows all of the open page's rows whole and new ones: the page turns "
                                   "to that look, the new rows join its one report");
        }();
        [&] {
            // the next look down shows cards 4 to 10: no longer 0 to 3 of the
            // open page - its new rows start a page of their own, its picture
            // that look, and the open page stays as it was
            D::Shot first = madeShot(7, 0);
            D::Shot page = first;
            D::takeLook(nullptr, page, first);
            page.id = 1;
            const std::vector<unsigned char> before = page.jpeg;
            const D::Shot next = madeShot(7, 4);
            D::Shot fresh = next;
            fresh.rows.assign(next.rows.begin() + 3, next.rows.end());
            const bool turned = D::takeLook(&page, fresh, next);
            std::vector<cv::Rect> wholes;
            for (const D::Row& row : next.rows) wholes.push_back(row.whole);
            const cv::Rect crop = D::terminalOf(next.look.size(), wholes);
            const bool own = !turned && page.rows.size() == 7 && page.jpeg == before && fresh.rows.size() == 4 &&
                             fresh.rows.front().read == "Card 7" && fresh.cut == crop &&
                             sameAsLook(fresh.jpeg, next.look, crop, cv::Rect(0, 0, 1700, 1080)) &&
                             !D::showsAll(next, page) && D::showsAll(first, page);
            allPassed &= check(own, "a look that no longer shows all of the open page's rows starts a page and a "
                                    "report of its own, its picture that look");
        }();
        [&] {
            // a long list scrolled three cards a look, the lowest card cut by
            // the list's edge on each: page after page, every row whole inside
            // its page's cut, none in two reports, each card in one
            std::vector<std::shared_ptr<D::Shot>> pages;
            std::vector<std::shared_ptr<D::Shot>> looks;
            for (int k = 0; k < 20; k++) {
                auto look = std::make_shared<D::Shot>(madeShot(7, 3 * k, k < 19 ? 1 : 0));
                looks.push_back(look);
                D::Shot fresh = D::newRowsOf(D::wholeRowsOf(*look), pages, 0);
                if (fresh.rows.empty()) continue;
                D::Shot* open = pages.empty() ? nullptr : pages.back().get();
                if (D::takeLook(open, fresh, *look)) {
                    open->look = look->look;   // kept here to look at its pixels
                    continue;
                }
                fresh.id = (int)pages.size() + 1;
                fresh.look = look->look;
                pages.push_back(std::make_shared<D::Shot>(std::move(fresh)));
            }
            std::map<std::string, int> seen;
            bool whole = pages.size() >= 5;
            for (const auto& page : pages) {
                const cv::Mat uex = cv::imdecode(page->jpeg, cv::IMREAD_COLOR);
                whole &= uex.rows == 1080 && sameAsLook(page->jpeg, page->look, page->cut, cv::Rect(0, 0, 1700, 1080));
                for (const D::Row& row : page->rows) {
                    seen[row.read]++;
                    // inside the cut, and the card itself there on the page's look
                    const cv::Vec3b shade = page->look.at<cv::Vec3b>(row.whole.y + 5, row.whole.x + 5);
                    const int k = std::atoi(row.read.c_str() + 5);
                    whole &= row.closed && (row.whole & page->cut) == row.whole &&
                             shade == cv::Vec3b((uchar)(30 + k % 40 * 5), (uchar)(60 + k / 40 * 40), 120);
                }
            }
            for (int k = 0; k < 3 * 19 + 7; k++) whole &= seen["Card " + std::to_string(k)] == 1;
            whole &= (int)seen.size() == 3 * 19 + 7;
            allPassed &= check(whole, "a long list read look after look: every row of a page whole inside its cut, "
                                      "each card in one report, none in two");
        }();
        [&] {
            // A BUY list of his at 1080 (terminal 778, 29 Oct), its column of
            // cards alone, on a black screen where it stood: under each
            // card's price AVAILABLE CARGO SIZE (SCU) and its row of boxes.
            // Each card's frame takes them whole, its icon too, and nothing
            // of the card before or after it: SHOP QUANTITY at 331, 485, 645
            // and 796, rows of boxes ending at 452, 611 and 764, the icons
            // from x 2176, the right column to 2583. The fourth card is cut
            // under its AVAILABLE CARGO SIZE (SCU), its boxes gone: not whole.
            const cv::Mat cut = testPicture("datarunner/buy_cards_1080.png", L"SELFTEST_DATARUNNER_BUY");
            SCMiner::TextLineReader* const lines = panelLines();
            bool boxed = !cut.empty() && cut.cols == 520 && cut.rows == 609 && lines;
            int found = 0, cutOff = 0;
            if (boxed) {
                cv::Mat screen = onBlackScreen(cut, 2120, 296, cv::Size(3840, 1080));
                const D::Shot read = D::readPicture(screen, *lines);
                const struct {
                    const char* name;
                    int top, before, boxes, next;
                } cards[] = {{"AGRICIUM", 331, 300, 452, 485},
                             {"CONSTRUCTIONMATERIALS", 485, 452, 611, 645},
                             {"CORUNDUM", 645, 611, 764, 796}};
                for (const auto& card : cards) {
                    for (const D::Row& row : read.rows) {
                        if (lettersOf(row.read) != card.name) continue;
                        found++;
                        const cv::Rect& w = row.whole;
                        boxed &= row.closed && w.y > card.before && w.y < card.top && w.y + w.height > card.boxes &&
                                 w.y + w.height <= card.next && w.x <= 2176 && w.x + w.width >= 2584;
                    }
                }
                for (const D::Row& row : read.rows) {
                    if (row.card.y > 780 && row.card.y < 810) cutOff += row.closed ? 100 : 1;
                }
            }
            allPassed &= check(boxed && found == 3 && cutOff == 1,
                               "a BUY card's frame on his picture: the card whole - its icon, and under the price "
                               "AVAILABLE CARGO SIZE (SCU) with its row of boxes - and nothing of the next card; one "
                               "the picture's edge cuts under that label is not whole");
        }();
        [&] {
            // ...and one at terminal 511 (27 Oct), Ship Ammunition - Size 3:
            // its name on two lines, the level's word under them, and
            // AVAILABLE CARGO SIZE (SCU) under that, lower than a price's
            // line away - its row of boxes 776 to 799, the card's frame from
            // 642, the icon from x 2230, the right column to 2631
            const cv::Mat cut =
                testPicture("datarunner/buy_card_two_lines_1080.png", L"SELFTEST_DATARUNNER_BUY_TWO_LINES");
            SCMiner::TextLineReader* const lines = panelLines();
            bool boxed = !cut.empty() && cut.cols == 560 && cut.rows == 230 && lines;
            int found = 0;
            if (boxed) {
                cv::Mat screen = onBlackScreen(cut, 2140, 600, cv::Size(3840, 1080));
                const D::Shot read = D::readPicture(screen, *lines);
                for (const D::Row& row : read.rows) {
                    if ((row.card & cv::Rect(2282, 646, 349, 50)).area() <= 0) continue;
                    found++;
                    const cv::Rect& w = row.whole;
                    boxed &= row.closed && w.y > 600 && w.y <= 642 && w.y + w.height >= 800 &&
                             w.y + w.height <= 860 && w.x <= 2230 && w.x + w.width >= 2632;
                }
            }
            allPassed &= check(boxed && found == 1, "a BUY card whose name takes two lines: its frame has the row of "
                                                    "boxes too, under the level's word, and it stands whole");
        }();
        [&] {
            // ...and 5.0's LOCAL MARKET VALUE at Theta's admin office (PTU,
            // 20 Nov 2026, at 1440): AUDIO-VISUAL EQUIPMENT runs up to its
            // 0 SCU, past the left edge of the wider price under it, a word's
            // gap off the stock. Its name whole and its stock 0, as IRON's
            // above it - before, neither was read and the row never went.
            const cv::Mat cut = testPicture("datarunner/lmv_long_name_1440.png", L"SELFTEST_DATARUNNER_LMV_LONG_NAME");
            SCMiner::TextLineReader* const lines = panelLines();
            bool whole = !cut.empty() && cut.cols == 610 && cut.rows == 362 && lines;
            int found = 0;
            if (whole) {
                cv::Mat screen = onBlackScreen(cut, 2880, 596);
                const D::Shot read = D::readPicture(screen, *lines);
                for (const D::Row& row : read.rows) {
                    const bool outOfStock = row.level == 1 && row.stock == 0 && row.stockSure == SCMiner::Certainty::Sure;
                    if (lettersOf(row.read) == "AUDIOVISUALEQUIPMENT" && outOfStock && row.price == 37000) found += 10;
                    if (lettersOf(row.read) == "IRON" && outOfStock && row.price == 3500) found += 1;
                }
            }
            allPassed &= check(whole && found == 11, "a long name in 5.0's LOCAL MARKET VALUE, up to its stock past the "
                                                     "price's edge: AUDIO-VISUAL EQUIPMENT read whole, its stock 0, as "
                                                     "IRON's above it");
        }();
        [&] {
            // ...and 5.0's BUY list there: its cards without boxes, and under
            // the last one IN STOCK the heading OUT OF STOCK - SUNSET BERRIES
            // whole as the three above it, which the card under each closes.
            // Cut off under its frame, nothing under it: not whole.
            const cv::Mat cut = testPicture("datarunner/buy_compact_1440.png", L"SELFTEST_DATARUNNER_BUY_COMPACT");
            SCMiner::TextLineReader* const lines = panelLines();
            bool ok = !cut.empty() && cut.cols == 700 && cut.rows == 600 && lines;
            if (ok) {
                // the rows read whole, by name
                auto wholeOf = [&](int high) {
                    cv::Mat screen = onBlackScreen(cut(cv::Rect(0, 0, cut.cols, high)), 2860, 400);
                    std::string out;
                    for (const D::Row& row : D::readPicture(screen, *lines).rows) {
                        out += lettersOf(row.read) + (row.closed ? "+" : "-");
                    }
                    return out;
                };
                ok = wholeOf(600) == "COMPBOARD+DYMANTIUM+DEGNOUSROOT+SUNSETBERRIES+" &&
                     wholeOf(490) == "COMPBOARD+DYMANTIUM+DEGNOUSROOT+SUNSETBERRIES-";
            }
            allPassed &= check(ok, "5.0's BUY list, its cards without boxes: the last one IN STOCK whole by the heading "
                                   "OUT OF STOCK under it, as the others by the card under each - with nothing under "
                                   "it, not whole");
        }();
        {
            // Bedrock's own pages take the rows UEX has a commodity for: a
            // name misread ("MDICAL S") is none, and makes no page
            D::Shot look;
            look.side = 2;
            look.shop = "SCShop_AdminOffice_Nyx_SocialStation";
            for (int commodity : {51, 0, 43}) {
                D::Row row;
                row.read = commodity == 51 ? "MEDICAL SUPPLIES" : commodity == 43 ? "IODINE" : "MDICAL S";
                row.commodity = commodity;
                look.rows.push_back(row);
            }
            const D::Shot named = D::namedRowsOf(look);
            allPassed &= check(named.rows.size() == 2 && named.rows[0].commodity == 51 && named.rows[1].commodity == 43 &&
                                   named.side == 2 && named.shop == look.shop,
                               "Bedrock's own pages take the rows UEX has a commodity for - a name misread is none");
        }
        // Pages that go to UEX without a click: final and sure, through the
        // Send click's own path - here a hook that only marks them sending
        const long long clock0 = 1795000000;
        auto surePage = [&](int id, int commodity, const std::string& channel = "LIVE") {
            auto page = std::make_shared<D::Shot>();
            page->id = id;
            page->automatic = true;
            page->matched = true;
            page->terminal = 511;
            page->side = 1;
            page->sideSure = true;
            page->channel = channel;
            page->shop = "shop " + std::to_string(id);
            page->taken = clock0 - 60;
            page->jpeg = {1, 2, 3};
            page->clear = true;   // its look: nothing over the terminal
            for (int i = 0; i < 2; i++) {
                D::Row row;
                row.read = row.name = "Commodity " + std::to_string(commodity + i);
                row.commodity = commodity + i;
                row.level = 5;
                row.stock = 100;
                row.price = 1000;
                row.closed = true;
                row.nameSure = row.levelSure = row.stockSure = row.priceSure = SCMiner::Certainty::Sure;
                page->rows.push_back(row);
            }
            page->grewMs = 5000;
            page->quietMs = 5000 + D::QUIET_MS;   // 15 s of steady looks, nothing new
            return page;
        };
        // ...pages 1 to n, and the same with each one's stock for the player
        // to check
        auto surePages = [&](int n) {
            std::vector<std::shared_ptr<D::Shot>> pages;
            for (int i = 1; i <= n; i++) pages.push_back(surePage(i, 10 * i));
            return pages;
        };
        auto checkedPages = [&](int n) {
            std::vector<std::shared_ptr<D::Shot>> pages = surePages(n);
            for (const auto& page : pages) page->rows[0].stockSure = SCMiner::Certainty::Check;
            return pages;
        };
        struct Hook {
            std::vector<int> ids;
            bool operator()(D::Shot& page) {
                ids.push_back(page.id);
                page.state = D::Shot::State::Sending;
                return true;
            }
        };
        auto sendRound = [&](std::vector<std::shared_ptr<D::Shot>>& pages, D::AutoSend& guard, long long at,
                         bool looking = true, bool accountFine = true) {
            Hook hook;
            D::sendFinalPages(pages, guard, {}, at, !looking, "4.3.2-LIVE.1", "4.4.0-PTU.1", accountFine,
                              [&](D::Shot& page) { return hook(page); });
            return hook.ids;
        };
        // ...sending without a click switched on, as the checks up to the
        // switch's own have it: off until the player turns it on
        auto switchedOn = [] {
            D::AutoSend guard;
            guard.on = true;
            return guard;
        };
        [&] {
            std::vector<std::shared_ptr<D::Shot>> pages = {surePage(1, 10), surePage(2, 20), surePage(3, 30),
                                                           surePage(4, 40), surePage(5, 50)};
            pages[1]->rows[1].priceSure = SCMiner::Certainty::Check;   // a value to check: unsure
            pages[2]->quietMs = pages[2]->grewMs + D::QUIET_MS - 1;   // not final yet
            pages[3]->matched = false;                                 // UEX's lists not asked yet
            pages[4]->rows[0].commodity = 0;                           // not UEX's commodity
            D::AutoSend guard = switchedOn();
            const std::vector<int> first = sendRound(pages, guard, clock0);
            // the page not final yet: final once a newer page of its list has
            // begun, or once the looking has ended
            auto newer = surePage(9, 90);
            newer->shop = pages[2]->shop;
            newer->rows[0].stockSure = SCMiner::Certainty::Check;
            pages.push_back(newer);
            const std::vector<int> second = sendRound(pages, guard, clock0 + 1);
            std::vector<std::shared_ptr<D::Shot>> alone = {surePage(6, 60)};
            alone[0]->quietMs = alone[0]->grewMs;
            const bool waits = sendRound(alone, guard, clock0 + 2).empty();
            const std::vector<int> ended = sendRound(alone, guard, clock0 + 3, false);
            const bool ok = first == std::vector<int>{1} && second == std::vector<int>{3} && waits &&
                            ended == std::vector<int>{6} && pages[0]->autoTries == 1 && pages[0]->autoLast &&
                            pages[1]->state == D::Shot::State::Check && pages[4]->state == D::Shot::State::Check &&
                            !D::pageSure(*pages[1], {}, clock0, "4.3.2-LIVE.1", true) &&
                            !D::pageSure(*surePage(7, 70), {}, clock0, "", true) &&
                            !D::pageSure(*surePage(8, 80), {}, clock0, "4.3.2-LIVE.1", false);
            allPassed &= check(ok, "a page of Bedrock's own goes to UEX without a click once final and sure; one "
                                   "unsure, not matched or not final yet waits");
        }();
        [&] {
            // (a) taken: done; a duplicate: its entry held as sent, the page
            // not sent again by itself
            std::vector<std::shared_ptr<D::Shot>> pages = {surePage(1, 10), surePage(2, 20)};
            D::AutoSend guard = switchedOn();
            const bool went = sendRound(pages, guard, clock0) == std::vector<int>{1, 2};
            const D::Answer taken = D::answerOf(true, 200, "ok", "", false, "");
            const D::Answer duplicate =
                D::answerOf(true, 200, "duplicated_report", "Duplicate report - Commodity 20 was reported", false, "");
            pages[0]->state = D::Shot::State::Sent;
            guard.answered(*pages[0], taken, clock0 + 5);
            pages[1]->state = D::Shot::State::Refused;
            guard.answered(*pages[1], duplicate, clock0 + 5);
            const bool ok = went && taken == D::Answer::Taken && duplicate == D::Answer::Duplicate &&
                            sendRound(pages, guard, clock0 + 3600 * 2).empty() && pages[1]->autoAgainAt == 0;
            allPassed &= check(ok, "a page sent by itself: taken, it is done; a duplicate, it is not sent again by "
                                   "itself");
        }();
        [&] {
            // (b) turned down for something on the page: it waits for the
            // player with UEX's words, the others go on without a click
            std::vector<std::shared_ptr<D::Shot>> pages = {surePage(1, 10)};
            D::AutoSend guard = switchedOn();
            const bool went = sendRound(pages, guard, clock0) == std::vector<int>{1};
            const D::Answer about = D::answerOf(true, 200, "invalid_price", "UEX did not take a price", false, "");
            pages[0]->state = D::Shot::State::Refused;
            pages[0]->note = "UEX did not take a price";
            guard.answered(*pages[0], about, clock0 + 5);
            pages.push_back(surePage(2, 20));
            const std::vector<int> later = sendRound(pages, guard, clock0 + 11 * 60);
            const bool ok = went && about == D::Answer::AboutPage && later == std::vector<int>{2} &&
                            sendRound(pages, guard, clock0 + 5 * 3600).empty() &&
                            pages[0]->state == D::Shot::State::Refused && !pages[0]->note.empty();
            allPassed &= check(ok, "a page UEX turned down for itself is never sent again by itself; it waits with "
                                   "UEX's words, the other pages still go");
        }();
        [&] {
            // (c) an answer that turns every report down: the account (until
            // UEX takes it again), PTU reports closed (an hour) - the pages
            // wait, the page that met it goes once more afterwards
            std::vector<std::shared_ptr<D::Shot>> pages = {surePage(1, 10)};
            D::AutoSend guard = switchedOn();
            bool ok = sendRound(pages, guard, clock0) == std::vector<int>{1};
            const D::Answer account =
                D::answerOf(true, 403, "user_not_allowed", "Sign up as a UEX Datarunner", false, "datarunner");
            pages[0]->state = D::Shot::State::Refused;
            guard.answered(*pages[0], account, clock0 + 5);
            pages.push_back(surePage(2, 20));
            ok &= account == D::Answer::Account && sendRound(pages, guard, clock0 + 11 * 60, true, false).empty();
            ok &= sendRound(pages, guard, clock0 + 12 * 60) == std::vector<int>{1, 2};
            // PTU closed: PTU pages wait an hour, LIVE ones go
            std::vector<std::shared_ptr<D::Shot>> ptu = {surePage(3, 30, "PTU")};
            ok &= sendRound(ptu, guard, clock0 + 20 * 60) == std::vector<int>{3};
            const D::Answer closed =
                D::answerOf(true, 200, "ptu_reports_not_allowed", "UEX does not take PTU reports at the moment", false, "");
            ptu[0]->state = D::Shot::State::Refused;
            guard.answered(*ptu[0], closed, clock0 + 20 * 60);
            ptu.push_back(surePage(4, 40, "PTU"));
            ptu.push_back(surePage(5, 50));
            ok &= closed == D::Answer::PtuClosed && sendRound(ptu, guard, clock0 + 50 * 60) == std::vector<int>{5};
            ok &= sendRound(ptu, guard, clock0 + 81 * 60) == std::vector<int>{3, 4};
            ok &= D::answerOf(true, 401, "invalid_secret_key", "UEX did not accept this key", true, "") == D::Answer::Account;
            allPassed &= check(ok, "an answer that turns every report down - the account, the key, PTU closed - "
                                   "makes the pages wait, nothing switched off; the page that met it goes once more");
        }();
        [&] {
            // (d) no answer - no connection, HTTP 5xx, too many requests:
            // once more, ten minutes later at the earliest, then it waits
            std::vector<std::shared_ptr<D::Shot>> pages = {surePage(1, 10)};
            D::AutoSend guard = switchedOn();
            bool ok = sendRound(pages, guard, clock0) == std::vector<int>{1};
            const D::Answer none = D::answerOf(false, 0, "", "", false, "");
            ok &= none == D::Answer::None && D::answerOf(true, 503, "", "Not sent", false, "") == D::Answer::None &&
                  D::answerOf(true, 429, "", "Too many requests", false, "") == D::Answer::None;
            pages[0]->state = D::Shot::State::Failed;
            guard.answered(*pages[0], none, clock0 + 5);
            ok &= sendRound(pages, guard, clock0 + 9 * 60).empty() &&
                  sendRound(pages, guard, clock0 + 10 * 60 + 5) == std::vector<int>{1};
            pages[0]->state = D::Shot::State::Failed;
            guard.answered(*pages[0], none, clock0 + 11 * 60);
            ok &= pages[0]->autoTries == 2 && sendRound(pages, guard, clock0 + 2 * 3600).empty();
            allPassed &= check(ok, "a page without an answer goes once more by itself, ten minutes later at the "
                                   "earliest, then waits for the player");
        }();
        [&] {
            // (e) at most 8 a visit and 30 an hour: the rest wait, nothing is
            // switched off
            std::vector<std::shared_ptr<D::Shot>> pages = surePages(10);
            D::AutoSend guard = switchedOn();
            bool ok = sendRound(pages, guard, clock0).size() == 8 && sendRound(pages, guard, clock0 + 60).empty();
            guard.newVisit();
            ok &= sendRound(pages, guard, clock0 + 120) == std::vector<int>{9, 10};
            D::AutoSend hour = switchedOn();
            for (int i = 0; i < D::AutoSend::PER_HOUR; i++) hour.lastHour.push_back(clock0 - 1800 + i);
            std::vector<std::shared_ptr<D::Shot>> more = {surePage(20, 200)};
            ok &= sendRound(more, hour, clock0).empty() && sendRound(more, hour, clock0 + 1800) == std::vector<int>{20};
            allPassed &= check(ok, "pages that go by themselves: at most 8 a visit to a terminal and 30 an hour - the "
                                   "rest wait, and go once the visit or the hour allows");
        }();
        [&] {
            // Nothing over the terminal where the look is cut: a window above
            // the game in the z-order that meets the cut covers it - visible,
            // not minimised, not cloaked, Bedrock's own too -, one beside the
            // cut does not, and with no z-order to go by it is not known
            const cv::Rect cut(1276, 0, 2408, 1440);
            D::OverWindow dialog, overlay, hidden, minimised, cloaked, elsewhere;
            dialog.rect = cv::Rect(1837, 230, 236, 200);   // a dialog over the kiosk, as at 511 on 27 Oct
            overlay.rect = cv::Rect(cut.x + cut.width, 40, 900, 600);   // Bedrock's overlay right beside the cut
            hidden.rect = minimised.rect = cloaked.rect = cv::Rect(2000, 300, 400, 300);
            hidden.visible = false;
            minimised.minimised = true;
            cloaked.cloaked = true;
            elsewhere.rect = cv::Rect(-2560, 0, 2560, 1440);   // on another screen
            const bool views = D::viewOf(true, {overlay, hidden, minimised, cloaked, elsewhere}, cut) == D::View::Clear &&
                               D::viewOf(true, {overlay, dialog}, cut) == D::View::Covered &&
                               D::viewOf(true, {}, cut) == D::View::Clear &&
                               D::viewOf(false, {}, cut) == D::View::Unknown;
            // ...and a page goes without a click only off a look nothing lay
            // over; one covered or not known waits for the player
            std::vector<std::shared_ptr<D::Shot>> pages = {surePage(1, 10), surePage(2, 20)};
            pages[1]->clear = false;
            D::AutoSend guard = switchedOn();
            const bool went = sendRound(pages, guard, clock0) == std::vector<int>{1} &&
                              pages[1]->state == D::Shot::State::Check;
            allPassed &= check(views && went, "a window over the game where a look is cut to the terminal covers it - "
                                              "Bedrock's own too, one beside the cut not -; only a page off a look "
                                              "nothing lay over goes without a click");
        }();
        [&] {
            // The note beside a sent report's picture: where, which list,
            // each row as it went, when (local and UTC), the game version, by
            // a click or not, and UEX's ids with their pages
            D::Shot shot;
            shot.terminal = 511;
            shot.side = 1;
            shot.taken = 1793104843;   // 27 Oct 2026 12:40:43 UTC
            for (const auto& [id, name, price, stock] : std::vector<std::tuple<int, std::string, int, int>>{
                     {41, "Hydrogen", 708, 12000}, {27, "Distilled Spirits", 1312, 6000}, {97, "Human Food Bars", 416, 6000}}) {
                D::Row row;
                row.commodity = id;
                row.name = row.read = name;
                row.price = price;
                row.stock = stock;
                row.level = 7;
                shot.rows.push_back(row);
            }
            shot.rows[2].removed = true;
            std::vector<D::Sent> went(2);
            went[0].commodity = 41;
            went[1].commodity = 27;
            const std::string text =
                D::sentNote(shot, went, {"2456781", "2456782"}, "Admin - Ruin Station", "4.3.2-LIVE.10404207", 1793104850, false);
            const bool ok =
                text.find("terminal: 511 Admin - Ruin Station\n") != std::string::npos &&
                text.find("list: buy (side 1)\n") != std::string::npos &&
                text.find("game version: 4.3.2-LIVE.10404207\n") != std::string::npos &&
                text.find("sent: by a click\n") != std::string::npos &&
                text.find(" local, 2026-10-27 12:40:43 UTC\n") != std::string::npos &&
                text.find("report sent: ") != std::string::npos && text.find(" local, 2026-10-27 12:40:50 UTC\n") != std::string::npos &&
                text.find("  commodity 41 Hydrogen: price 708 aUEC/SCU, stock 12000 SCU, level 7 (MAX INVENTORY), report 2456781\n") !=
                    std::string::npos &&
                text.find("  commodity 27 Distilled Spirits: price 1312 aUEC/SCU, stock 6000 SCU, level 7 (MAX INVENTORY), report "
                          "2456782\n") != std::string::npos &&
                text.find("Human Food Bars") == std::string::npos &&
                text.find("  2456781  https://uexcorp.space/data/info/id/2456781/\n") != std::string::npos &&
                text.find("  2456782  https://uexcorp.space/data/info/id/2456782/\n") != std::string::npos &&
                D::sentNote(shot, went, {}, "", "", 1793104850, true).find("sent: without a click\n") != std::string::npos;
            allPassed &= check(ok, "the note beside a sent report's picture: terminal, list, each row as it went, when "
                                   "(local and UTC), the game version, by a click or not, UEX's ids with their pages");
        }();
        // The list of pictures waiting for the player, with pages going to
        // UEX by themselves: what UEX has leaves it, what waits for him counts
        const std::string liveVersion = "4.3.2-LIVE.1", ptuVersion = "4.4.0-PTU.1";
        auto wentToUex = [](std::vector<D::Sent>& sent, const D::Shot& page, int commodity, long long at) {
            D::Sent row;
            row.terminal = page.terminal;
            row.side = page.side;
            row.commodity = commodity;
            row.sent = at;
            row.taken = page.taken;
            sent.push_back(row);
        };
        [&] {
            // (a) a page that went by itself and is on UEX leaves the list at
            // once - taken, or stopped at a duplicate with each of its rows on
            // UEX or held as sent -, kept without its pictures: its rows still
            // count among its list's, and it is still a newer page of its list.
            // Pages on their way by themselves - sending, sure - count neither
            std::vector<std::shared_ptr<D::Shot>> pages;
            for (int i = 1; i <= 5; i++) {
                pages.push_back(surePage(i, 10 * i));
                pages.back()->shop = "Admin - Ruin Station";
                pages.back()->quietMs = pages.back()->grewMs;   // none quiet for 15 s
            }
            pages[0]->rows[1].priceSure = SCMiner::Certainty::Check;   // 1: a value to check
            const std::shared_ptr<D::Shot> first = pages[0];
            D::AutoSend guard = switchedOn();
            // 2, 3, 4 final, as a newer page of their list has begun; 5, the
            // newest, not yet
            bool ok = sendRound(pages, guard, clock0) == std::vector<int>{2, 3, 4};
            const long long at = clock0 + 5;
            std::vector<D::Sent> sent;
            const D::Answer taken = D::answerOf(true, 200, "ok", "", false, "");
            const D::Answer duplicate =
                D::answerOf(true, 200, "duplicated_report", "Duplicate report - Commodity 31 was reported", false, "");
            pages[1]->rows[0].snippet = cv::Mat(8, 8, CV_8UC3, cv::Scalar(90, 90, 90));
            wentToUex(sent, *pages[1], 20, at);
            wentToUex(sent, *pages[1], 21, at);
            pages[1]->state = D::Shot::State::Sent;
            guard.answered(*pages[1], taken, at);
            wentToUex(sent, *pages[2], 30, at);   // stored
            wentToUex(sent, *pages[2], 31, at);   // ...and the entry UEX had: held as sent
            pages[2]->state = D::Shot::State::Partly;
            guard.answered(*pages[2], duplicate, at);
            std::vector<std::shared_ptr<D::Shot>> gone;
            ok &= D::leaveIfOnUex(pages, gone, 2, taken, sent, at) && D::leaveIfOnUex(pages, gone, 3, duplicate, sent, at);
            ok &= pages.size() == 3 && pages[0]->id == 1 && pages[1]->id == 4 && pages[2]->id == 5 && gone.size() == 2 &&
                  gone[0]->jpeg.empty() && gone[0]->rows.size() == 2 && gone[0]->rows[0].snippet.empty();
            // 1 waits for him; 4 is sending, 5 sure: on their way
            ok &= D::waitingForPlayer(pages, guard, sent, at, false, liveVersion, ptuVersion, true, gone) == 1;
            std::vector<std::shared_ptr<D::Shot>> list = pages;
            list.insert(list.end(), gone.begin(), gone.end());
            ok &= D::listRows(list, "Admin - Ruin Station", 1, clock0 - 30 * 60) == 10;
            // 1 checked by him: final, its newer pages gone or not
            first->rows[1].priceSure = SCMiner::Certainty::Sure;
            const std::vector<std::shared_ptr<D::Shot>> alone = {first};
            Hook hook;
            auto hookSend = [&](D::Shot& page) { return hook(page); };
            ok &= D::sendFinalPages(alone, guard, sent, at, false, liveVersion, ptuVersion, true, hookSend) == 0 &&
                  D::sendFinalPages(alone, guard, sent, at, false, liveVersion, ptuVersion, true, hookSend, gone) == 1 &&
                  hook.ids == std::vector<int>{1};
            allPassed &= check(ok, "a page gone to UEX by itself leaves the list once UEX has it - taken, or a duplicate "
                                   "held as sent -, its rows still counted among its list's; pages on their way by "
                                   "themselves do not wait for the player");
        }();
        [&] {
            // (b) one turned down stays for the player and waits: for itself,
            // with no answer (its one more try ahead), at a duplicate with a
            // row still to go - and as before, one sent by his click and a
            // Print Screen picture
            std::vector<std::shared_ptr<D::Shot>> pages = {surePage(1, 10), surePage(2, 20), surePage(3, 30),
                                                           surePage(4, 40)};
            D::AutoSend guard = switchedOn();
            bool ok = sendRound(pages, guard, clock0) == std::vector<int>{1, 2, 3, 4};
            const long long at = clock0 + 5;
            std::vector<D::Sent> sent;
            const D::Answer about = D::answerOf(true, 200, "invalid_price", "UEX did not take a price", false, "");
            const D::Answer none = D::answerOf(false, 0, "", "", false, "");
            const D::Answer duplicate =
                D::answerOf(true, 200, "duplicated_report", "Duplicate report - Commodity 30 was reported", false, "");
            const D::Answer taken = D::answerOf(true, 200, "ok", "", false, "");
            pages[0]->state = D::Shot::State::Refused;
            guard.answered(*pages[0], about, at);
            pages[1]->state = D::Shot::State::Failed;
            guard.answered(*pages[1], none, at);
            wentToUex(sent, *pages[2], 30, at);   // the entry UEX had; 31 after it not stored
            pages[2]->state = D::Shot::State::Refused;
            guard.answered(*pages[2], duplicate, at);
            pages[3]->autoLast = false;   // sent again by his click, and taken
            wentToUex(sent, *pages[3], 40, at);
            wentToUex(sent, *pages[3], 41, at);
            pages[3]->state = D::Shot::State::Sent;
            guard.answered(*pages[3], taken, at);
            auto printScreen = std::make_shared<D::Shot>(*surePage(5, 50));
            printScreen->automatic = false;
            pages.push_back(printScreen);
            std::vector<std::shared_ptr<D::Shot>> gone;
            const D::Answer answers[] = {about, none, duplicate, taken};
            for (int id = 1; id <= 3; id++) ok &= !D::leaveIfOnUex(pages, gone, id, answers[id - 1], sent, at);
            ok &= pages.size() == 5 && gone.empty() && pages[1]->autoAgainAt > 0 &&
                  D::waitingForPlayer(pages, guard, sent, at, false, liveVersion, ptuVersion, true) == 5;
            // ...one sent by his click and on UEX leaves as one sent without
            // does - a Print Screen picture too, kept out of a list's rows
            ok &= D::leaveIfOnUex(pages, gone, 4, taken, sent, at) && pages.size() == 4 && gone.size() == 1 &&
                  D::waitingForPlayer(pages, guard, sent, at, false, liveVersion, ptuVersion, true) == 4;
            printScreen->state = D::Shot::State::Sent;
            wentToUex(sent, *printScreen, 50, at);
            wentToUex(sent, *printScreen, 51, at);
            ok &= D::leaveIfOnUex(pages, gone, 5, taken, sent, at) && pages.size() == 3 && gone.size() == 2 &&
                  !gone[1]->automatic && D::listRows(gone, printScreen->shop, 1, clock0 - 30 * 60) == 0;
            allPassed &= check(ok, "a page UEX turned down stays and waits for the player - as do one waiting for its "
                                   "one more try, one stopped at a duplicate with a row still to go, a Print Screen "
                                   "picture not sent; one sent by a click leaves once on UEX, as one sent without");
        }();
        [&] {
            // The pictures of one visit to a terminal are one report on the
            // card: its BUY page and its SELL pages, one not matched yet by
            // the game's shop at the place. Another terminal there - with a
            // page of it not matched yet -, the same one three hours later,
            // another game, the same shop at another place: each a visit of
            // its own.
            std::vector<std::shared_ptr<D::Shot>> pictures;
            for (int i = 1; i <= 8; i++) {
                pictures.push_back(surePage(i, 10 * i));
                pictures.back()->taken = clock0 - 600 + 10 * i;
                pictures.back()->shop = "SCShop_AdminOffice_Nyx_SocialStation";
                pictures.back()->place = "People's Service Station Theta";
            }
            pictures[1]->side = 2;                          // 2: its SELL list
            pictures[2]->terminal = 0;                      // 3: not matched yet
            pictures[3]->terminal = 859;                    // 4: another terminal there
            pictures[3]->shop = "SCShop_OreSales";
            pictures[4]->taken += 3 * 3600;                 // 5: three hours later
            pictures[5]->channel = "PTU";                   // 6: another game
            pictures[6]->terminal = 0;                      // 7: a page of 4's not matched yet
            pictures[6]->shop = "SCShop_OreSales";
            pictures[7]->terminal = 0;                      // 8: another place
            pictures[7]->place = "People's Service Station Alpha";
            const auto visits = D::visitsOf(D::shotsOf(pictures));
            const std::vector<std::vector<size_t>> expected = {{0, 1, 2}, {3, 6}, {4}, {5}, {7}};
            const bool ok = visits == expected && D::visitOf(D::shotsOf(pictures), 1) == expected[0] &&
                            D::visitOf(D::shotsOf(pictures), 9).empty();
            allPassed &= check(ok, "the pictures of one visit to a terminal are one report on the card - its lists' "
                                   "pages, one not matched yet by the shop at the place; another terminal there, the "
                                   "same one hours later, another game or place, each one of its own");
        }();
        [&] {
            // One Send on the card sends the visit: each picture its own
            // report, oldest first, one with nothing left to send put away
            // with them - nothing while one of it has something in the way
            // or is on its way; another visit's pictures stay
            auto visitOfFour = [&] {
                std::vector<std::shared_ptr<D::Shot>> pictures;
                for (int i = 1; i <= 4; i++) {
                    pictures.push_back(surePage(i, 10 * i));
                    pictures.back()->taken = clock0 - 300 + 10 * i;
                }
                pictures[1]->side = 2;                      // 2: its SELL list
                for (D::Row& row : pictures[2]->rows) row.removed = true;   // 3: every row taken out
                pictures[3]->terminal = 839;                // 4: another terminal
                return pictures;
            };
            auto sends = [&](const std::vector<std::shared_ptr<D::Shot>>& pictures, int shown,
                             const std::string& ptu, std::vector<int> send, std::vector<int> drop) {
                const D::VisitSend go = D::visitToSend(pictures, shown, {}, clock0, liveVersion, ptu);
                return go.send == send && go.drop == drop;
            };
            auto all = visitOfFour();
            bool ok = sends(all, 2, ptuVersion, {1, 2}, {3}) && sends(all, 4, ptuVersion, {4}, {});
            all[1]->rows[0].price = -1;                     // a value missing
            all[1]->rows[0].priceSure = SCMiner::Certainty::Missing;
            ok &= sends(all, 1, ptuVersion, {}, {});
            all = visitOfFour();
            all[0]->state = D::Shot::State::Sending;        // one on its way
            ok &= sends(all, 2, ptuVersion, {}, {});
            all[0]->state = D::Shot::State::Sent;           // ...on UEX
            ok &= sends(all, 2, ptuVersion, {2}, {3});
            all = visitOfFour();
            all[0]->state = D::Shot::State::Refused;        // turned down by UEX, seen on the card
            ok &= sends(all, 2, ptuVersion, {1, 2}, {3});
            all[1]->matched = false;                        // UEX's lists not in yet
            ok &= sends(all, 1, ptuVersion, {}, {});
            all = visitOfFour();
            for (const auto& picture : all) picture->channel = "PTU";
            ok &= sends(all, 1, "", {}, {}) && sends(all, 1, ptuVersion, {1, 2}, {3});
            for (D::Row& row : all[0]->rows) row.removed = true;   // nothing left to send at all
            for (D::Row& row : all[1]->rows) row.removed = true;
            ok &= sends(all, 1, ptuVersion, {}, {});
            allPassed &= check(ok, "one Send sends the visit on the card, each picture its own report, one with "
                                   "nothing left to send put away with them - nothing while one of it has something "
                                   "in the way or is on its way; another visit's stay");
        }();
        [&] {
            // (c) 20 pictures waiting for the player stop the reading: no
            // other picture read, no page made or turned - sure pages, one
            // sending and one still being read leave room; at the terminal,
            // the foot says so
            std::vector<std::shared_ptr<D::Shot>> pages = checkedPages(D::KEPT - 1);
            for (int i = 0; i < 6; i++) pages.push_back(surePage(100 + i, 1000 + 10 * i));
            pages.back()->state = D::Shot::State::Sending;
            pages.back()->autoLast = true;
            auto reading = surePage(150, 1500);
            reading->rows[0].stockSure = SCMiner::Certainty::Check;
            reading->quietMs = reading->grewMs;   // its list's newest page, not quiet for 15 s yet
            pages.push_back(reading);
            const D::AutoSend on = switchedOn();
            const bool room =
                D::waitingForPlayer(pages, on, {}, clock0, false, liveVersion, ptuVersion, true) == D::KEPT - 1;
            auto turnedDown = surePage(200, 2000);
            turnedDown->autoTries = 1;
            turnedDown->autoLast = true;
            turnedDown->state = D::Shot::State::Refused;
            pages.push_back(turnedDown);
            const bool full =
                D::KEPT == 20 && D::waitingForPlayer(pages, on, {}, clock0, false, liveVersion, ptuVersion, true) == D::KEPT &&
                D::waitingForPlayer(pages, on, {}, clock0, true, liveVersion, ptuVersion, true) == D::KEPT + 1;
            const std::wstring dot = L"  \u00B7  ";
            const bool foot =
                SCMiner::MinerGUI::datarunnerFootWords(true, 25, 4, 14, true) ==
                    L"Reading paused" + dot + L"25 terminals to check" + dot + L"Click to open" &&
                SCMiner::MinerGUI::datarunnerFootWords(true, 25, 4, 14) ==
                    L"Reading the terminal" + dot + L"4 of 14 rows" + dot + L"Scroll down, then hold still";
            allPassed &= check(room && full && foot, "20 pictures waiting for the player stop the reading - pages still "
                                                     "read or on their way to UEX by themselves leave room; the foot says "
                                                     "it paused");
        }();
        // Sending without a click has a switch of its own on the UEX card, off
        // until the player turns it on. Off, no page goes by itself: one
        // final and sure waits for his Send like an unsure one and counts
        // toward the 20. On, everything as above.
        [&] {
            // off where nothing says on: a fresh switch, as the app starts
            // with, and one read from a region_config.txt of before the
            // switch - the Datarunner on, no line of the switch's
            D::AutoSend fresh;
            bool on = fresh.on;
            int lines = 0;
            for (const char* line : {"uexreport=0", "uexoffered=1", "datarunner=1795000000", "datarunnerintro=1"}) {
                lines += D::readAutoSendLine(line, on) ? 1 : 0;
            }
            allPassed &= check(!fresh.on && !on && lines == 0,
                               "sending without a click is off until the player switches it on - also where "
                               "region_config.txt has no line of it, the Datarunner on");
        }();
        [&] {
            // off: final and sure, a page does not go - not while the looking
            // goes on, not once it has ended, not an hour later
            std::vector<std::shared_ptr<D::Shot>> pages = {surePage(1, 10), surePage(2, 20)};
            D::AutoSend off;
            const bool would =
                D::pageFinal(*pages[0], pages, false) && D::pageSure(*pages[0], {}, clock0, liveVersion, true);
            const bool none = sendRound(pages, off, clock0).empty() && sendRound(pages, off, clock0 + 1, false).empty() &&
                              sendRound(pages, off, clock0 + 3600, false).empty();
            const bool ok = would && none && pages[0]->state == D::Shot::State::Check && pages[0]->autoTries == 0 &&
                            !pages[0]->autoLast && off.visit == 0 && off.lastHour.empty();
            allPassed &= check(ok, "sending without a click off: a page of Bedrock's own, final and sure, does not go "
                                   "by itself - it waits for Send");
        }();
        [&] {
            // off: it counts toward the 20 - nineteen unsure pages and one
            // sure leave no room; on, the sure one is on its way and leaves
            // room as before
            std::vector<std::shared_ptr<D::Shot>> pages = checkedPages(D::KEPT - 1);
            pages.push_back(surePage(100, 1000));
            D::AutoSend off;
            const D::AutoSend on = switchedOn();
            const bool ok =
                D::waitingForPlayer(pages, off, {}, clock0, false, liveVersion, ptuVersion, true) == D::KEPT &&
                D::waitingForPlayer(pages, on, {}, clock0, false, liveVersion, ptuVersion, true) == D::KEPT - 1;
            allPassed &= check(ok, "sending without a click off: a final, sure page waits for the player and counts "
                                   "toward the 20 - on, it leaves room as before");
        }();
        [&] {
            // off: the player's Send reports it as it always has - nothing in
            // its way, every row in the report -, and what UEX answers leaves
            // it with him: not off the list, no try once more by itself
            std::vector<std::shared_ptr<D::Shot>> pages = {surePage(1, 10)};
            D::AutoSend off;
            bool ok = sendRound(pages, off, clock0, false).empty();
            D::Shot& page = *pages[0];
            const std::string body = D::reportBody(page, {}, clock0, liveVersion, false);
            ok &= page.state == D::Shot::State::Check && D::whyNotSend(page, {}, clock0).empty() &&
                  D::rowsToSend(page, {}, clock0).size() == 2 &&
                  body.find("\"id_terminal\":511,") != std::string::npos &&
                  body.find("{\"id_commodity\":10,\"price_buy\":1000,") != std::string::npos &&
                  body.find("{\"id_commodity\":11,\"price_buy\":1000,") != std::string::npos;
            // ...sent by his click (Application::sendDatarunner, not without a
            // click), no answer: it waits for him, no try once more by itself;
            // taken, it leaves the list as a page sent without a click does -
            // one Send for all, then a Close for each, would undo the click
            page.autoLast = false;
            page.state = D::Shot::State::Failed;
            off.answered(page, D::answerOf(false, 0, "", "", false, ""), clock0 + 5);
            ok &= page.autoAgainAt == 0 && sendRound(pages, off, clock0 + 3600, false).empty();
            std::vector<D::Sent> sent;
            wentToUex(sent, page, 10, clock0 + 3700);
            wentToUex(sent, page, 11, clock0 + 3700);
            page.state = D::Shot::State::Sent;
            std::vector<std::shared_ptr<D::Shot>> gone;
            ok &= D::leaveIfOnUex(pages, gone, 1, D::Answer::Taken, sent, clock0 + 3700) && pages.empty() &&
                  gone.size() == 1;
            allPassed &= check(ok, "sending without a click off: Send reports a final, sure page as before, every row "
                                   "in the report - no answer, it waits for the player, no try once more by itself; on "
                                   "UEX, it leaves the list");
        }();
        [&] {
            // on: as before the switch - final and sure, a page goes once;
            // an unsure one waits
            std::vector<std::shared_ptr<D::Shot>> pages = {surePage(1, 10), surePage(2, 20)};
            pages[1]->rows[0].priceSure = SCMiner::Certainty::Check;
            D::AutoSend on = switchedOn();
            const bool ok = sendRound(pages, on, clock0) == std::vector<int>{1} &&
                            sendRound(pages, on, clock0 + 1).empty() && pages[0]->autoLast &&
                            pages[0]->autoTries == 1 && on.visit == 1 && pages[1]->state == D::Shot::State::Check;
            allPassed &= check(ok, "sending without a click on: a final, sure page goes by itself as before, once; an "
                                   "unsure one waits");
        }();
        [&] {
            // The switch in region_config.txt, beside the Datarunner's own
            // datarunner=: written as the app writes the file, read back as
            // it reads it - on stays on, off stays off
            const TempFolder temp("datarunner_auto");
            const std::filesystem::path& folder = temp.made();
            const std::filesystem::path file = folder / "region_config.txt";
            bool ok = D::autoSendLine(true) == "datarunner_auto=1" && D::autoSendLine(false) == "datarunner_auto=0";
            for (const bool was : {true, false}) {
                {
                    std::ofstream out(file, std::ios::trunc);
                    out << "uexreport=0" << std::endl
                        << "datarunner=1795000000" << std::endl
                        << D::autoSendLine(was) << std::endl
                        << "datarunnerintro=1" << std::endl;
                }
                D::AutoSend read;
                read.on = !was;
                std::ifstream in(file);
                int lines = 0;
                for (std::string line; std::getline(in, line);) lines += D::readAutoSendLine(line, read.on) ? 1 : 0;
                ok &= lines == 1 && read.on == was;
            }
            allPassed &= check(ok, "sending without a click survives a save and a load of region_config.txt: "
                                   "datarunner_auto=1 on, 0 off");
        }();
        [&] {
            // Switched off while pages are on their way without a click: one
            // whose report still waits in the app's queue comes back to the
            // player - waiting, counted, and nothing goes by itself while off;
            // one gone already is left to UEX's answer. Switched on again, it
            // may go
            std::vector<std::shared_ptr<D::Shot>> pages = {surePage(1, 10), surePage(2, 20)};
            D::AutoSend guard = switchedOn();
            bool ok = sendRound(pages, guard, clock0) == std::vector<int>{1, 2} && guard.visit == 2;
            guard.on = false;
            // 1's report has gone, 2's is still queued
            ok &= guard.takeBack(*pages[1]) && !guard.takeBack(*pages[1]) &&
                  pages[1]->state == D::Shot::State::Check && !pages[1]->autoLast && pages[1]->autoTries == 0 &&
                  guard.visit == 1 && guard.lastHour.size() == 1;
            ok &= D::waitingForPlayer(pages, guard, {}, clock0 + 1, false, liveVersion, ptuVersion, true) == 1 &&
                  sendRound(pages, guard, clock0 + 60, false).empty();
            guard.on = true;
            ok &= sendRound(pages, guard, clock0 + 120, false) == std::vector<int>{2};
            allPassed &= check(ok, "sending without a click switched off on the way: a page whose report has not gone "
                                   "yet waits for the player again, counted; switched on, it may go");
        }();
        [&] {
            // ...and switched on with pages waiting final and sure: they go
            // from then on, within the caps - 8 of 10 this visit
            std::vector<std::shared_ptr<D::Shot>> pages = surePages(10);
            D::AutoSend guard;
            bool ok = sendRound(pages, guard, clock0, false).empty() &&
                      D::waitingForPlayer(pages, guard, {}, clock0, false, liveVersion, ptuVersion, true) == 10;
            guard.on = true;
            ok &= (int)sendRound(pages, guard, clock0 + 60, false).size() == D::AutoSend::PER_VISIT &&
                  D::waitingForPlayer(pages, guard, {}, clock0 + 60, false, liveVersion, ptuVersion, true) == 0;
            allPassed &= check(ok, "sending without a click switched on: the pages waiting final and sure go from then "
                                   "on, within the caps");
        }();
#ifdef _WIN32
        [&] {
            // Win32's z-order over a stand-in for the game where no screen
            // shows it: a window shown above it is found and covers it - and
            // the walk's time, once a look
            const wchar_t* const overClass = L"BedrockSelfTestOver";
            WNDCLASSW wc{};
            wc.lpfnWndProc = DefWindowProcW;
            wc.hInstance = GetModuleHandleW(nullptr);
            wc.lpszClassName = overClass;
            RegisterClassW(&wc);
            HWND game = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, overClass, L"", WS_POPUP, -32000, -32000,
                                        640, 480, nullptr, nullptr, wc.hInstance, nullptr);
            HWND over = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, overClass, L"", WS_POPUP, -31900, -31900,
                                        200, 100, nullptr, nullptr, wc.hInstance, nullptr);
            BOOL still = TRUE;
            for (HWND w : {game, over}) {
                if (!w) continue;
                DwmSetWindowAttribute(w, DWMWA_TRANSITIONS_FORCEDISABLED, &still, sizeof(still));
                ShowWindow(w, SW_SHOWNOACTIVATE);
            }
            if (over) SetWindowPos(over, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            std::vector<D::OverWindow> aboveGame, aboveOver;
            const bool known = game && over && D::windowsOver(game, aboveGame) && D::windowsOver(over, aboveOver);
            RECT g{};
            if (game) GetWindowRect(game, &g);
            const cv::Rect gameRect(g.left, g.top, g.right - g.left, g.bottom - g.top);
            const bool covered = known && aboveGame.size() >= aboveOver.size() + 1 &&
                                 D::viewOf(true, aboveGame, gameRect) == D::View::Covered &&
                                 D::viewOf(true, aboveOver, gameRect) == D::View::Clear;
            const auto from = std::chrono::steady_clock::now();
            for (int i = 0; i < 20; i++) D::windowsOver(game, aboveGame);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count() / 20;
            std::cout << "  (the z-order over the game, " << aboveGame.size() << " windows above it: " << ms
                      << " ms a look)" << std::endl;
            for (HWND w : {over, game}) {
                if (w) DestroyWindow(w);
            }
            UnregisterClassW(overClass, wc.hInstance);
            std::vector<D::OverWindow> none;
            allPassed &= check(covered && !D::windowsOver(nullptr, none),
                               "the windows over the game from Win32's z-order: one shown above it covers it, the "
                               "same seen from that window does not; no game window, nothing known");
        }();
#endif
        // Star Citizen can save its screenshots black (seen with HDR on): then
        // the picture Bedrock took the moment the game's came is read instead
        // - only then, and only where it took one. A dark scene is no black one.
        {
            namespace fs = std::filesystem;
            const TempFolder temp("datarunner_black");
            const fs::path& folder = temp.made();
            const cv::Mat black(1440, 5120, CV_8UC3, cv::Scalar(0, 0, 0));
            cv::Mat dark(720, 1280, CV_8UC3, cv::Scalar(6, 6, 6));
            cv::putText(dark, "SHOP INVENTORY", cv::Point(200, 300), cv::FONT_HERSHEY_SIMPLEX, 1.0,
                        cv::Scalar(40, 60, 200), 2);
            const fs::path blackFile = folder / "ScreenShot-black.jpg";
            const fs::path darkFile = folder / "ScreenShot-dark.jpg";
            const bool written = cv::imwrite(blackFile.string(), black) && cv::imwrite(darkFile.string(), dark);
            SCMiner::TextLineReader lines;
            lines.loadEmbedded();
            const D::Shot fromBlack = D::readPicture(blackFile, lines, dark);
            const D::Shot noneTaken = D::readPicture(blackFile, lines);
            const D::Shot fromDark = D::readPicture(darkFile, lines, dark);
            const bool blackSeen = D::blackPicture(cv::imread(blackFile.string(), cv::IMREAD_COLOR));
            allPassed &= check(written && blackSeen && D::blackPicture(black) && !D::blackPicture(dark) &&
                                   !D::blackPicture(cv::Mat()) && fromBlack.own && fromBlack.file == blackFile &&
                                   !fromBlack.black && fromBlack.width == 1280 && !noneTaken.own &&
                                   noneTaken.black && noneTaken.width == 5120 && !fromDark.own && !fromDark.black,
                               "a screenshot the game saved black (seen with HDR on): Bedrock's own picture of the "
                               "moment is read instead, a dark one is read as it is");
        }
    }
}

// The Datarunner page's status line: a light's word and the sentence
void checkDatarunnerPage(bool& allPassed) {
    using SCMiner::MinerGUI;
    const auto ready = MinerGUI::datarunnerStatusParts(L"READY - Click Send to report 7 rows to UEX - now");
    const auto plain = MinerGUI::datarunnerStatusParts(L"Select the terminal");
    allPassed &= check(ready.first == L"READY" && ready.second == L"Click Send to report 7 rows to UEX - now" &&
                           plain.first.empty() && plain.second == L"Select the terminal",
                       "the Datarunner's status is its light's word and the sentence after the first dash");
}

}  // namespace selftest_detail
