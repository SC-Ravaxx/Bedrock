// Shots of the Shops page, over UEX's lists of 25 December 2026 as cut down for
// the self-test (tests/shops), the player at Checkmate in Pyro as in the Gear
// page's pictures.
#if defined(BEDROCK_DEV_TOOLS) || !defined(_WIN32)

#include "DevSwitch.h"
#include "EmbeddedData.h"
#include "MinerGUI.h"
#include "ShopSearch.h"
#include "ShotRun.h"

#include <Windows.h>

#include <iostream>

namespace SCMiner::dev_detail {

void ShotRun::shootShops() {
    const auto recorded = [](const char* name) {
        const unsigned char* bytes = nullptr;
        size_t size = 0;
        return embeddedResource(name, &bytes, &size) ? std::string((const char*)bytes, size) : std::string();
    };
    auto catalogue = std::make_shared<ShopCatalogue>();
    std::string why;
    if (!catalogue->read({recorded("SELFTEST_SHOPS_ITEMS"), recorded("SELFTEST_SHOPS_CATEGORIES"),
                          recorded("SELFTEST_SHOPS_TERMINALS"), recorded("SELFTEST_SHOPS_SHIP_PRICES"),
                          recorded("SELFTEST_SHOPS_VEHICLES")},
                         why)) {
        std::cout << "  the shops' lists: " << why << std::endl;
        return;
    }
    const auto type = [this](const wchar_t* letters) {
        for (const wchar_t* c = letters; *c; c++) SendMessageW(gui.windowHandle(), WM_CHAR, (WPARAM)*c, 0);
    };
    const auto picture = [this](const char* name) {
        pump();
        shoot(gui.windowHandle(), name);
    };
    // the pointer on a row or its pill, or a click there
    const auto point = [this](const char* item, bool pill, bool click) {
        const bool there = gui.pointShopsForShot(item, pill, click);
        pump();
        if (!there) std::cout << "  the Shops page: NOT THERE " << item << std::endl;
    };
    gui.setUexPrices(true, nullptr, 0, "");
    gui.setWhereAt("Checkmate", "Pyro");
    gui.railPickForShot(MinerGUI::RailItem::Shops);
    gui.shopsForShot(L"", 0);
    // the states: no lists yet, not to be had, UEX off
    gui.setShopCatalogue(nullptr, "");
    picture("main_page_shops_loading.png");
    gui.setShopCatalogue(nullptr, "Server responded 503");
    picture("main_page_shops_unreachable.png");
    gui.setUexPrices(false, nullptr, 0, "");
    gui.setShopCatalogue(nullptr, "");
    picture("main_page_shops_off.png");
    gui.setUexPrices(true, nullptr, 0, "");
    // ...the lists kept, with no fresh ones to be had
    gui.setShopCatalogue(catalogue, "Server responded 503");
    type(L"golem");
    picture("main_page_shops_kept.png");
    gui.setShopCatalogue(catalogue, "");
    gui.shopsForShot(L"", 0);
    picture("main_page_shops.png");
    // typed in as the player does
    type(L"p4-ar");
    picture("main_page_shops_p4ar.png");
    point("P4-AR \"Warhawk\" Rifle", true, false);
    picture("main_page_shops_blueprint_hover.png");
    point("", false, false);
    point("P4-AR Rifle", false, true);
    picture("main_page_shops_open.png");
    // ...folded by its Less, the last of its pieces
    point("P4-AR Rifle", false, true);
    // the pill opens the recipe in the Blueprints window, and unfolds nothing
    point("P4-AR Rifle", true, true);
    shoot(gui.craftingHandle(), "main_page_shops_blueprint_opened.png", true);
    gui.toggleCrafting();
    picture("main_page_shops_pill_clicked.png");
    gui.shopsForShot(L"", 0);
    type(L"golem");
    picture("main_page_shops_golem.png");
    point("Drake Golem", false, true);
    picture("main_page_shops_golem_open.png");
    // ...a long name beside its price, and one over its pill
    gui.shopsForShot(L"", 0);
    type(L"vanduul shipkiller");
    picture("main_page_shops_long_name.png");
    gui.shopsForShot(L"", 0);
    type(L"sniper rifle battery");
    picture("main_page_shops_long_pill.png");
    // ...and the ships alone, their list clicked
    gui.shopsForShot(L"", 0);
    type(L"drake");
    pump();
    const bool picked = gui.clickShopsForShot(3);
    std::cout << "  the Shops page's Ships: " << (picked ? "clicked" : "NO SEGMENT") << std::endl;
    picture("main_page_shops_ships.png");
    // ...and three notches of the wheel further down that list
    SendMessageW(gui.windowHandle(), WM_MOUSEWHEEL, MAKEWPARAM(0, (WORD)(short)(-3 * WHEEL_DELTA)), 0);
    picture("main_page_shops_scrolled.png");
    // the field: a letter taken back, Esc, and no more than it holds
    gui.shopsForShot(L"", 0);
    type(L"p4x\b");
    const std::string back = gui.shopsTypedForShot();
    SendMessageW(gui.windowHandle(), WM_KEYDOWN, VK_ESCAPE, 0);
    const std::string escaped = gui.shopsTypedForShot();
    type(std::wstring(70, L'a').c_str());
    std::cout << "  the Shops field: \"p4x\" and Backspace \"" << back << "\", Esc \"" << escaped << "\", 70 letters "
              << gui.shopsTypedForShot().size() << std::endl;
    gui.shopsForShot(L"", 0);
    gui.railPickForShot(MinerGUI::RailItem::Scan);
}

}  // namespace SCMiner::dev_detail

#endif  // BEDROCK_DEV_TOOLS || !_WIN32
