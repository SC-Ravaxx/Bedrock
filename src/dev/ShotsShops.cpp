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
    gui.setShopCatalogue(catalogue, "");
    gui.setWhereAt("Checkmate", "Pyro");
    gui.railPickForShot(MinerGUI::RailItem::Shops);
    gui.shopsForShot(L"", 0);
    pump();
    shoot(gui.windowHandle(), "main_page_shops.png");
    // typed in as the player does
    type(L"p4-ar");
    pump();
    shoot(gui.windowHandle(), "main_page_shops_p4ar.png");
    gui.shopsForShot(L"", 0);
    type(L"golem");
    pump();
    shoot(gui.windowHandle(), "main_page_shops_golem.png");
    // ...and the ships alone, their list clicked
    gui.shopsForShot(L"", 0);
    type(L"drake");
    pump();
    const bool picked = gui.clickShopsForShot(3);
    pump();
    std::cout << "  the Shops page's Ships: " << (picked ? "clicked" : "NO SEGMENT") << std::endl;
    shoot(gui.windowHandle(), "main_page_shops_ships.png");
    // ...and three notches of the wheel further down that list
    SendMessageW(gui.windowHandle(), WM_MOUSEWHEEL, MAKEWPARAM(0, (WORD)(short)(-3 * WHEEL_DELTA)), 0);
    pump();
    shoot(gui.windowHandle(), "main_page_shops_scrolled.png");
    gui.shopsForShot(L"", 0);
    gui.railPickForShot(MinerGUI::RailItem::Scan);
}

}  // namespace SCMiner::dev_detail

#endif  // BEDROCK_DEV_TOOLS || !_WIN32
