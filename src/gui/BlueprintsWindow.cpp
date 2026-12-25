// The Blueprints window: making, placing and painting it, the shopping
// list, the rows behind the list (blueprints, contracts, ranks), the cart
// picker and the window's messages. The list and one recipe have files of their own.
#include "GuiInternal.h"
#include "Lang.h"

namespace SCMiner {

#define TIMER_CARET        8

namespace {

// ...and a contract's outfit and name, folded once: the finders ask on
// every paint, three and a half thousand rows each time
static const std::wstring& foldedSource(int i) {
    static const std::vector<std::wstring> cache = [] {
        std::vector<std::wstring> out;
        out.reserve(CRAFT_SOURCE_COUNT);
        for (int k = 0; k < CRAFT_SOURCE_COUNT; k++) {
            // the two apart, so a word cannot run from one into the other
            out.push_back(foldForSearch(toW(CRAFT_SOURCES[k].faction)) + L"|" +
                          foldForSearch(contractTitle(CRAFT_SOURCES[k])));
        }
        return out;
    }();
    return cache[i];
}

// A recipe as the Blueprints finder reads it, folded once like the contracts:
// its name, its kind of item and the ores that go into it, each apart
static const std::wstring& foldedRecipe(int b) {
    static const std::vector<std::wstring> cache = [] {
        std::vector<std::wstring> out;
        out.reserve(CRAFT_BLUEPRINT_COUNT);
        for (int k = 0; k < CRAFT_BLUEPRINT_COUNT; k++) {
            const CraftBlueprint& bp = CRAFT_BLUEPRINTS[k];
            std::wstring all = foldForSearch(toW(bp.name)) + L"|" + foldForSearch(toW(CRAFT_TYPES[bp.type]));
            for (int s = 0; s < bp.count; s++) {
                all += L"|" + foldForSearch(toW(CRAFT_MATERIALS[CRAFT_SLOTS[bp.first + s].material].name));
            }
            out.push_back(std::move(all));
        }
        return out;
    }();
    return cache[b];
}

// Typing searches everything anyone would type: the item, the kind of item,
// the ore that goes into it - and who hands it out and for which contract,
// so "fox" keeps what Foxwell gives. Each word on its own, wherever in the
// recipe it stands: "defiance tactical" keeps the Defiance pieces named
// Tactical, though no name has the two words side by side
static bool hasEveryWord(int b, const std::vector<std::wstring>& words) {
    const CraftBlueprint& bp = CRAFT_BLUEPRINTS[b];
    for (const std::wstring& word : words) {
        bool found = foldedRecipe(b).find(word) != std::wstring::npos;
        for (int i = 0; !found && i < bp.srcCount; i++) {
            found = foldedSource(bp.srcFirst + i).find(word) != std::wstring::npos;
        }
        if (!found) return false;
    }
    return true;
}

}  // namespace

LRESULT CALLBACK MinerGUI::CraftingProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (g_guiInstance) return g_guiInstance->toolMessage(hwnd, uMsg, wParam, lParam, &MinerGUI::handleCraftingMessage);
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

bool MinerGUI::createCrafting() {
    if (crafting_) return true;
    // no taller than the screen the main window is on (ToolWindows.cpp)
    const DWORD style = TOOL_STYLE | WS_CLIPCHILDREN;
    const SIZE size = toolWindowSize(style, CRAFTING_WIDTH, CRAFTING_HEIGHT, 0, workAreaOf(hwnd_));
    crafting_ = CreateWindowExW(0, L"SCMinerCrafting", tr(L"Bedrock \u00B7 Blueprints"),
                                style, CW_USEDEFAULT, CW_USEDEFAULT, size.cx, size.cy,
                                hwnd_, nullptr, hInstance_, nullptr);
    if (!crafting_) {
        std::cerr << "[GUI] blueprint window failed: " << GetLastError() << std::endl;
        return false;
    }
    BOOL darkMode = TRUE;
    DwmSetWindowAttribute(crafting_, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &darkMode, sizeof(darkMode));
    addToolPage(crafting_, CRAFTING_WIDTH, CRAFTING_HEIGHT);
    placeCrafting();
    return true;
}

void MinerGUI::placeCrafting() {
    if (headless_) {
        SetWindowPos(crafting_, HWND_BOTTOM, -32000, -31000, 0, 0,
                     SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        return;
    }
    RECT main;
    GetWindowRect(hwnd_, &main);
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    GetMonitorInfo(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi);
    const SIZE size = fittedToolSize(crafting_, mi.rcWork);
    const int w = size.cx, h = size.cy;
    // To the right of the main window, so it can stand beside the ore finder
    int x = main.right + scale(8);
    if (x + w > mi.rcWork.right) x = (std::max)((int)mi.rcWork.left, (int)main.left - w - scale(8));
    int y = main.top;
    if (y + h > mi.rcWork.bottom) y = (std::max)((int)mi.rcWork.top, (int)mi.rcWork.bottom - h);
    SetWindowPos(crafting_, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
}

void MinerGUI::toggleCrafting() {
    if (!crafting_ && !createCrafting()) return;
    craftingVisible_ = !craftingVisible_;
    railRepaint();   // the rail shows it open or shut
    if (craftingVisible_) {
        // Opened without a pick of its own: start on the ore the scan is
        // showing. That is the question a miner actually has in front of a
        // rock - "this thing I am about to pull out, what is it for".
        if (!craftMaterialPicked_) {
            std::string ore = selectedMineral_.empty() && !currentResults_.empty()
                                  ? currentResults_.front().name
                                  : selectedMineral_;
            // A pair row is named "Silicon x4 + Riccite"; take its first ore
            const size_t cut = ore.find_first_of(" \xC3");
            if (cut != std::string::npos) ore = ore.substr(0, cut);
            const int index = materialIndex(ore);
            if (index >= 0) {
                craftMaterial_ = index;
                keepOfferedFilters();
            }
        }
        craftOpen_ = -1;
        caretOn_ = true;
        SetTimer(crafting_, TIMER_CARET, GetCaretBlinkTime(), nullptr);
        placeCrafting();
        if (!bringUpOverGame(crafting_)) ShowWindow(crafting_, headless_ ? SW_SHOWNOACTIVATE : SW_SHOW);
        InvalidateRect(crafting_, nullptr, TRUE);
    } else {
        ShowWindow(crafting_, SW_HIDE);
    }
}

void MinerGUI::paintCraftingTo(HDC hdc) {
    if (crafting_) paintCrafting(hdc);
}

// Is this ore mined anywhere in the system the finder is filtered to? The
// list on the left follows the filter, so Stanton does not offer
// Quantainium and answer with an empty column.
bool MinerGUI::oreInSystem(const std::string& mineral, const std::string& system) {
    if (system.empty() || system == "ALL") return true;
    for (const auto& row : ORE_LOCATIONS) {
        if (_stricmp(row.system, system.c_str()) != 0) continue;
        if (_stricmp(row.mineral, mineral.c_str()) == 0) return true;
    }
    return false;
}

// ...and the same for the two ground families, which are not single ores
bool MinerGUI::familyInSystem(int family, const std::string& system) {
    if (system.empty() || system == "ALL") return true;
    for (const auto& row : ORE_LOCATIONS) {
        if ((int)row.family == family && _stricmp(row.system, system.c_str()) == 0) return true;
    }
    return false;
}

// The item types the game hands out, by the names gen_crafting.py gives them, in
// the three groups a player thinks in: what hangs on the ship, what they wear,
// what they carry in their hands. The list on the left is written from this,
// and so is the group filter - clicking a heading asks for the whole of it,
// which is what "only armour" means. The self-test holds each type under one.

namespace {

const char* const GROUP_SHIP[] = {"Shield", "Power Plant", "Cooler", "Quantum Drive", "Radar",
                                  "Weapon Gun", "Mining Laser", "Mining Modifier",
                                  "Salvage Modifier", "Tractor Beam", "Fuel Nozzle", "Container"};
const char* const GROUP_ARMOR[] = {"Helmet (Armor)", "Torso (Armor)", "Arms (Armor)",
                                   "Legs (Armor)", "Backpack (Armor)", "Undersuit (Armor)",
                                   "Jacket", "Shirt", "Trousers", "Shoes"};
// Gadget: the mining gadgets set on a rock by hand; Misc: the two-handed
// carryables (Probe, TH-01 Propulsor, the Metamaterial Tests)
const char* const GROUP_HANDHELD[] = {"FPS Weapon", "Weapon Attachment", "Gadget", "Misc"};

}  // namespace

const MinerGUI::TypeGroup* MinerGUI::typeGroups() {
    static const TypeGroup groups[3] = {
        {TR_NOOP(L"SHIP"), GROUP_SHIP, (int)(sizeof(GROUP_SHIP) / sizeof(GROUP_SHIP[0]))},
        {TR_NOOP(L"ARMOR & CLOTHING"), GROUP_ARMOR, (int)(sizeof(GROUP_ARMOR) / sizeof(GROUP_ARMOR[0]))},
        {TR_NOOP(L"HANDHELD"), GROUP_HANDHELD, (int)(sizeof(GROUP_HANDHELD) / sizeof(GROUP_HANDHELD[0]))},
    };
    return groups;
}

bool MinerGUI::typeInGroup(int type, int group) {
    if (group < 0 || group >= 3 || type < 0 || type >= CRAFT_TYPE_COUNT) return false;
    const TypeGroup& gr = typeGroups()[group];
    for (int i = 0; i < gr.count; i++) {
        if (std::string(CRAFT_TYPES[type]) == gr.names[i]) return true;
    }
    return false;
}

// ---- the shopping list ---------------------------------------------------

// Basket, handle, two wheels, inside `box`. Everything is a fraction of
// the box so it holds up at 100 % and at 250 % alike.
void MinerGUI::drawTrolley(Gdiplus::Graphics& g, Gdiplus::RectF box, const Gdiplus::Color& ink) {
    const float s = (std::min)(box.Width, box.Height);
    const float x = box.X + (box.Width - s) / 2.0f;
    const float y = box.Y + (box.Height - s) / 2.0f;
    // Round ends and joins, the way the chevrons and the stepper's signs are
    // drawn: at this size a square end is a stray pixel, not a corner
    Gdiplus::Pen pen(ink, (std::max)(1.2f, s / 12.0f));
    pen.SetLineJoin(Gdiplus::LineJoinRound);
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    const Gdiplus::SmoothingMode was = g.GetSmoothingMode();
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    // the handle, up and over to the basket
    Gdiplus::PointF handle[3] = {
        {x + s * 0.08f, y + s * 0.20f},
        {x + s * 0.26f, y + s * 0.20f},
        {x + s * 0.34f, y + s * 0.62f},
    };
    g.DrawLines(&pen, handle, 3);
    // the basket, wider at the top the way a trolley is
    Gdiplus::PointF basket[4] = {
        {x + s * 0.26f, y + s * 0.34f},
        {x + s * 0.92f, y + s * 0.34f},
        {x + s * 0.80f, y + s * 0.62f},
        {x + s * 0.34f, y + s * 0.62f},
    };
    g.DrawPolygon(&pen, basket, 4);
    const float wheel = (std::max)(1.5f, s * 0.09f);
    Gdiplus::SolidBrush tyre(ink);
    g.FillEllipse(&tyre, x + s * 0.38f, y + s * 0.72f, wheel, wheel);
    g.FillEllipse(&tyre, x + s * 0.70f, y + s * 0.72f, wheel, wheel);
    g.SetSmoothingMode(was);
}

// "small" is a macro in the Windows headers - rpcndr.h makes it "char" - so
// the parameters here are named around it.
void MinerGUI::cartStepper(Gdiplus::Graphics& g, int blueprint, float x, float y, bool offer,
                           Gdiplus::Font& face, Gdiplus::Font& digits,
                           Gdiplus::StringFormat& middle) {
    const int have = cartCountOf(blueprint);
    // The plus is on every row, because one shown only under the pointer
    // is never found, but only LOUD where it is being used - a faint
    // outline at rest, the accent under the pointer or once there is a
    // number. Quiet is not the same as absent.
    //
    // Both are round, and their signs are drawn rather than typed, the way
    // the chevron is: a plus and a minus from one pen sit on the same centre
    // whatever the font makes of the two glyphs. The neutral faces are a
    // light laid over whatever is under them, so they read the same on a
    // row at rest and on the lit row the pointer is over.
    //
    // Inside the shopping list every row is on the list by definition, so
    // there the amber says nothing and would only compete with the totals
    // under it: the count is in plain ink, the plus wears the neutral
    // face until the pointer is on it, and there is no trolley. The recipe
    // rows are never drawn while the list is open, so that is the test.
    (void)face;
    const bool inCart = cartOpen_;
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    const float b = scaleF(20);
    auto sign = [&](const Gdiplus::RectF& r, bool cross, const Gdiplus::Color& ink) {
        Gdiplus::Pen pen(ink, scaleF(1.5f));
        pen.SetStartCap(Gdiplus::LineCapRound);
        pen.SetEndCap(Gdiplus::LineCapRound);
        const float cx = r.X + r.Width / 2.0f, cy = r.Y + r.Height / 2.0f, arm = scaleF(4);
        g.DrawLine(&pen, cx - arm, cy, cx + arm, cy);
        if (cross) g.DrawLine(&pen, cx, cy - arm, cx, cy + arm);
    };
    if (have > 0) {
        Gdiplus::RectF minus(x, y, b, b);
        const bool hot = isHot(hoverCraft_, minus);
        fillRoundRect(g, minus, b / 2.0f, tint(COL_TEXT, hot ? 26 : 12));
        strokeRoundRect(g, minus, b / 2.0f, tint(COL_TEXT, hot ? 60 : 30));
        sign(minus, false, hot ? COL_TEXT : COL_TEXT_DIM);
        craftHits_.push_back({minus, 20, blueprint});

        Gdiplus::RectF n(x + b, y, b, b);
        g.DrawString((L"\u00D7" + std::to_wstring(have)).c_str(), -1, &digits, n, &middle,
                     inCart ? &textBrush : &accentBrush);
    }
    Gdiplus::RectF plus(x + 2 * b, y, b, b);
    const bool lit = have > 0 || offer;
    // On a recipe that is on the list it wears the selection's amber;
    // under the pointer it shows what a click will make of it before the click
    const bool hot = isHot(hoverCraft_, plus);
    if (hot || (have > 0 && !inCart)) {
        fillRoundRect(g, plus, b / 2.0f, tint(COL_ACCENT, hot ? 48 : 30));
        strokeRoundRect(g, plus, b / 2.0f, tint(COL_ACCENT, 200));
        sign(plus, true, COL_ACCENT);
    } else if (offer || inCart) {
        fillRoundRect(g, plus, b / 2.0f, tint(COL_TEXT, 12));
        strokeRoundRect(g, plus, b / 2.0f, tint(COL_TEXT, 44));
        sign(plus, true, COL_TEXT);
    } else {
        strokeRoundRect(g, plus, b / 2.0f, tint(COL_TEXT, 24));
        sign(plus, true, tint(COL_TEXT, 76));
    }
    // A trolley beside it, so the plus says what it adds to. Only where
    // the row is being looked at: on every row it would be the wall of
    // buttons this was avoiding in the first place.
    if (lit && !inCart) {
        drawTrolley(g, Gdiplus::RectF(x + 3 * b + scaleF(2), y + scaleF(3),
                                      scaleF(14), scaleF(14)),
                    have ? COL_ACCENT : COL_TEXT_DIM);
    }
    craftHits_.push_back({plus, 21, blueprint});
}

void MinerGUI::cartAdd(int blueprint, int delta) {
    if (blueprint < 0 || blueprint >= CRAFT_BLUEPRINT_COUNT) return;
    for (size_t i = 0; i < cart_.size(); i++) {
        if (cart_[i].blueprint != blueprint) continue;
        cart_[i].count += delta;
        if (cart_[i].count <= 0) cart_.erase(cart_.begin() + (long)i);
        else if (cart_[i].count > 999) cart_[i].count = 999;
        saveCart();
        return;
    }
    if (delta > 0) cart_.push_back({blueprint, (std::min)(delta, 999)});
    saveCart();
}

void MinerGUI::loadCart() {
    cart_.clear();
    std::ifstream in(AppPaths::file(CART_FILE));
    if (!in.is_open()) return;
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        const size_t tab = line.find('\t');
        if (tab == std::string::npos) continue;
        const int count = std::atoi(line.substr(0, tab).c_str());
        std::string name = line.substr(tab + 1);
        while (!name.empty() && (name.back() == '\r' || name.back() == ' ')) name.pop_back();
        if (count <= 0 || name.empty()) continue;
        for (int b = 0; b < CRAFT_BLUEPRINT_COUNT; b++) {
            if (name == CRAFT_BLUEPRINTS[b].name) {
                cart_.push_back({b, (std::min)(count, 999)});
                break;
            }
        }
    }
}

void MinerGUI::saveCart() {
    std::ofstream out(AppPaths::file(CART_FILE), std::ios::trunc);
    if (!out.is_open()) return;
    out << "# Bedrock shopping list - what you mean to build at the bench.\n";
    out << "# One line each: how many, a tab, the recipe's name. Delete the\n";
    out << "# file to empty the list; edit it by hand if you would rather.\n";
    for (const auto& line : cart_) {
        if (line.blueprint < 0 || line.blueprint >= CRAFT_BLUEPRINT_COUNT) continue;
        out << line.count << "\t" << CRAFT_BLUEPRINTS[line.blueprint].name << "\n";
    }
}

// What a pick on the left leaves to choose between in the filter bar: the
// blueprints craftRows() starts from, before the bar's own filters
MinerGUI::CraftOffer MinerGUI::craftOffer(int material, int type, int group) {
    CraftOffer offer;
    for (int b = 0; b < CRAFT_BLUEPRINT_COUNT; b++) {
        const CraftBlueprint& c = CRAFT_BLUEPRINTS[b];
        if (type >= 0 && c.type != type) continue;
        if (group >= 0 && !typeInGroup(c.type, group)) continue;
        if (material >= 0) {
            bool uses = false;
            for (int s = 0; s < c.count; s++) {
                if (CRAFT_SLOTS[c.first + s].material == material) { uses = true; break; }
            }
            if (!uses) continue;
        }
        if (c.grade && std::find(offer.grades.begin(), offer.grades.end(), c.grade) == offer.grades.end()) {
            offer.grades.push_back(c.grade);
        }
        if (c.size >= 0 && std::find(offer.sizes.begin(), offer.sizes.end(), (int)c.size) == offer.sizes.end()) {
            offer.sizes.push_back(c.size);
        }
        if (c.itemClass >= 0 &&
            std::find(offer.classes.begin(), offer.classes.end(), (int)c.itemClass) == offer.classes.end()) {
            offer.classes.push_back(c.itemClass);
        }
        // ...how it splits on whether a contract hands the recipe out: the
        // switch is only worth showing when both kinds are in it, the same
        // rule the other groups follow...
        if (c.srcCount) offer.dropped++; else offer.undropped++;
        // ...and where it can be earned, and from whom. Counted per RECIPE,
        // not per contract: a chip saying 145 means 145 recipes to look
        // through, which is the number worth knowing. Templated contracts
        // repeat dozens of times and would say 759.
        std::vector<std::string> outfits;
        for (int i = 0; i < c.srcCount; i++) {
            const CraftSource& src = CRAFT_SOURCES[c.srcFirst + i];
            offer.systems |= craftSystemsOf(src);
            if (*src.faction && std::find(outfits.begin(), outfits.end(), src.faction) == outfits.end()) {
                outfits.push_back(src.faction);
            }
        }
        for (const auto& outfit : outfits) {
            auto it = std::find_if(offer.factions.begin(), offer.factions.end(),
                                   [&](const CraftOffer::Outfit& f) { return f.name == outfit; });
            if (it == offer.factions.end()) offer.factions.push_back({outfit, 1});
            else it->recipes++;
        }
    }
    std::sort(offer.grades.begin(), offer.grades.end());
    std::sort(offer.sizes.begin(), offer.sizes.end());
    std::sort(offer.classes.begin(), offer.classes.end());
    // Most recipes first: the outfit worth looking at is the one with
    // something to look at
    std::stable_sort(offer.factions.begin(), offer.factions.end(),
                     [](const CraftOffer::Outfit& a, const CraftOffer::Outfit& b) { return a.recipes > b.recipes; });
    return offer;
}

// Each filter as the bar draws it for the pick: a grade or a class among the
// pick's own, a size where it has more than one, the contract switch where
// some of its recipes come from a contract and some from none. Anything else
// goes back to Any. System and From are not touched: the bar keeps a picked
// one on show whatever the pick, so an empty list says so in plain sight.
MinerGUI::CraftFilters MinerGUI::craftFiltersKept(const CraftOffer& offer, CraftFilters filters) {
    auto has = [](const auto& list, int value) { return std::find(list.begin(), list.end(), value) != list.end(); };
    if (filters.grade && !has(offer.grades, filters.grade)) filters.grade = 0;
    if (filters.size >= 0 && !(offer.drawsSizes() && has(offer.sizes, filters.size))) filters.size = -1;
    if (filters.itemClass >= 0 && !has(offer.classes, filters.itemClass)) filters.itemClass = -1;
    if (filters.contract && !offer.drawsContract()) filters.contract = 0;
    return filters;
}

void MinerGUI::keepOfferedFilters() {
    CraftFilters now;
    now.grade = craftGrade_;
    now.size = craftSize_;
    now.itemClass = craftClass_;
    now.contract = craftContract_;
    const CraftFilters kept = craftFiltersKept(craftOffer(craftMaterial_, craftType_, craftGroup_), now);
    craftGrade_ = kept.grade;
    craftSize_ = kept.size;
    craftClass_ = kept.itemClass;
    craftContract_ = kept.contract;
}

// The blueprints left by the material pick and the typed name filter, in the
// order that answers the question being asked: with a material picked, the
// recipes that need least of it first - that is the one you can afford.
std::vector<int> MinerGUI::craftRows() const {
    const std::vector<std::wstring> words = searchWords(Chars::toWide(craftSearch_.text()));

    std::vector<int> rows;
    for (int b = 0; b < CRAFT_BLUEPRINT_COUNT; b++) {
        const CraftBlueprint& bp = CRAFT_BLUEPRINTS[b];
        if (craftMaterial_ >= 0) {
            bool uses = false;
            for (int s = 0; s < bp.count; s++) {
                if (CRAFT_SLOTS[bp.first + s].material == craftMaterial_) { uses = true; break; }
            }
            if (!uses) continue;
        }
        if (craftType_ >= 0 && bp.type != craftType_) continue;
        if (craftGroup_ >= 0 && !typeInGroup(bp.type, craftGroup_)) continue;
        if (craftGrade_ && bp.grade != craftGrade_) continue;
        if (craftSize_ >= 0 && bp.size != craftSize_) continue;
        if (craftClass_ >= 0 && bp.itemClass != craftClass_) continue;
        if (craftOwned_ == 1 && !isOwned(b)) continue;
        if (craftOwned_ == 2 && isOwned(b)) continue;
        if (craftContract_ == 1 && !bp.srcCount) continue;
        // Where it can be earned, and from whom. One contract has to satisfy
        // both: "in Pyro, from Shubin" asks for a Shubin contract that runs
        // in Pyro, not for a recipe Shubin gives somewhere and somebody else
        // gives in Pyro.
        if (craftSystem_ > 0 || !craftFactions_.empty()) {
            bool reachable = false;
            for (int i = 0; i < bp.srcCount && !reachable; i++) {
                const CraftSource& src = CRAFT_SOURCES[bp.srcFirst + i];
                if (craftSystem_ > 0 &&
                    !(craftSystemsOf(src) & (1u << (craftSystem_ - 1)))) {
                    continue;
                }
                // Any of the factions picked will do - they are alternatives,
                // not conditions: no contract comes from two outfits at once.
                if (!craftFactions_.empty() &&
                    std::find(craftFactions_.begin(), craftFactions_.end(), src.faction) ==
                        craftFactions_.end()) {
                    continue;
                }
                reachable = true;
            }
            if (!reachable) continue;
        }
        if (!hasEveryWord(b, words)) continue;
        rows.push_back(b);
    }

    if (craftMaterial_ >= 0) {
        auto amount = [&](int b) {
            const CraftBlueprint& bp = CRAFT_BLUEPRINTS[b];
            for (int s = 0; s < bp.count; s++) {
                const CraftSlot& in = CRAFT_SLOTS[bp.first + s];
                if (in.material == craftMaterial_) return in.scu > 0 ? in.scu : (float)in.units;
            }
            return 0.0f;
        };
        std::stable_sort(rows.begin(), rows.end(), [&](int a, int b) { return amount(a) < amount(b); });
    }
    return rows;
}

bool MinerGUI::craftFinds(int blueprint, const std::wstring& typed) {
    return blueprint >= 0 && blueprint < CRAFT_BLUEPRINT_COUNT && hasEveryWord(blueprint, searchWords(typed));
}

void MinerGUI::setOwnedBlueprints(std::vector<std::string> stamps, const std::string& note) {
    owned_ = std::move(stamps);
    ownedNote_ = note;
    // Both windows that count what you own work it out as they paint, so both
    // have to be told; otherwise the Grind Planner shows a recipe a contract
    // paid out only once it is reopened. A tick by hand in Blueprints comes
    // through here too, so it moves the planner as well.
    if (crafting_) InvalidateRect(crafting_, nullptr, TRUE);
    if (grind_) InvalidateRect(grind_, nullptr, TRUE);
}

void MinerGUI::setRanks(std::vector<Standing> standings, bool known, int fromVersion) {
    ranks_ = std::move(standings);
    ranksKnown_ = known;
    ranksFrom_ = fromVersion;
    if (grind_) InvalidateRect(grind_, nullptr, TRUE);
}

Standing MinerGUI::standingOn(int faction, int ladder) const {
    for (const Standing& s : ranks_) {
        if (s.faction == faction && s.ladder == ladder) return s;
    }
    Standing none;
    none.faction = faction;
    none.ladder = ladder;
    return none;
}

int MinerGUI::rungOpen(int source) const {
    if (!ranksKnown_ || source < 0 || source >= CRAFT_SOURCE_COUNT) return 0;
    const CraftSource& src = CRAFT_SOURCES[source];
    // a contract that asks for no rank is offered to everybody
    if (src.repFaction < 0 || src.repLadder < 0 || src.repRank < 0) return 1;
    const int rank = standingOn(src.repFaction, src.repLadder).rank;
    if (rank < src.repRank) return -1;
    if (src.repRankMax >= 0 && rank > src.repRankMax) return -2;
    return 1;
}

void MinerGUI::showBlueprint(int index) {
    if (!craftingVisible_) toggleCrafting();
    openBlueprint(index);
    if (crafting_) {
        SetForegroundWindow(crafting_);
        InvalidateRect(crafting_, nullptr, TRUE);
    }
}

void MinerGUI::openBlueprint(int index) {
    craftOpen_ = index;
    craftDrag_ = -1;
    craftSourceOpen_ = -1;
    craftQualityInfo_ = false;
    craftSourceScroll_ = 0;
    craftSourceSystem_.clear();
    if (index >= 0) {
        // Every slider starts where the bench starts it: 500, the quality at
        // which the item comes out exactly as the shop version
        const CraftBlueprint& bp = CRAFT_BLUEPRINTS[index];
        for (int s = 0; s < CRAFT_MAX_SLOTS; s++) {
            int q = (s < bp.count) ? (std::max)(500, (int)CRAFT_SLOTS[bp.first + s].minQuality) : 500;
            // ...unless the sliders are snapped, in which case 500 is a
            // number no rock carries and the nearest real band is honest
            if (craftSnap_ && s < bp.count) {
                const CraftSlot& sl = CRAFT_SLOTS[bp.first + s];
                q = (std::max)((int)sl.minQuality, snapToBand(CRAFT_MATERIALS[sl.material], q));
            }
            craftQuality_[s] = std::clamp(q, 1, (int)CRAFT_QUALITY_MAX);
        }
        craftSlider_ = 0;
    }
    if (crafting_) InvalidateRect(crafting_, nullptr, TRUE);
}

// A material in an open recipe answers "and where do I get that": the ore
// finder already knows, so it opens on that ore rather than repeating it here
void MinerGUI::showOreFinderFor(const std::string& material) {
    if (material.empty()) return;
    plannerPlace_.clear();   // back to the ore-first list (and below to the list of ores)
    // The finder lists ship ore by name; ROC and hand-mined gems live under
    // their own families, and it opens those on the gem
    if (locationsFor(material, MiningFamily::Ship).empty()) {
        if (!locationsFor(material, MiningFamily::ROC).empty()) {
            plannerMineral_ = TR_NOOP("ROC deposits");
            plannerGem_ = material;
            plannerSystem_ = "ALL";
            plannerByPlace_ = false;
            if (!plannerVisible_) togglePlanner();
            else if (planner_) { InvalidateRect(planner_, nullptr, TRUE); SetForegroundWindow(planner_); }
            return;
        }
        if (!locationsFor(material, MiningFamily::FPS).empty()) {
            plannerMineral_ = TR_NOOP("Hand minables");
            plannerGem_ = material;
            plannerSystem_ = "ALL";
            plannerByPlace_ = false;
            if (!plannerVisible_) togglePlanner();
            else if (planner_) { InvalidateRect(planner_, nullptr, TRUE); SetForegroundWindow(planner_); }
            return;
        }
        return;   // nothing known: leave the finder where it was
    }
    plannerMineral_ = material;
    plannerSystem_ = "ALL";
    plannerByPlace_ = false;
    if (!plannerVisible_) {
        togglePlanner();
    } else if (planner_) {
        InvalidateRect(planner_, nullptr, TRUE);
        SetForegroundWindow(planner_);
    }
}

void MinerGUI::openBlueprintForShot() {
    // A recipe with three slots and real stats on them, for the screenshot.
    // Any other one can be asked for, which is how a card is looked at
    // without starting the app: BEDROCK_SHOT_BLUEPRINT=DynaFlux
    const char* asked = DEV_ENV("BEDROCK_SHOT_BLUEPRINT");
    const std::string wanted = (asked && *asked) ? asked : "Omnisky III Cannon";
    for (int b = 0; b < CRAFT_BLUEPRINT_COUNT; b++) {
        if (std::string(CRAFT_BLUEPRINTS[b].name) == wanted) {
            openBlueprint(b);
            // a band above the start, on each material's own scale
            const CraftBlueprint& bp = CRAFT_BLUEPRINTS[b];
            for (int s = 0; s < 3 && s < bp.count; s++) {
                const CraftMaterial& m = CRAFT_MATERIALS[CRAFT_SLOTS[bp.first + s].material];
                craftQuality_[s] = snapToBand(m, 700);
            }
            return;
        }
    }
    if (CRAFT_BLUEPRINT_COUNT) openBlueprint(0);
}

void MinerGUI::openRecoilBlueprintForShot() {
    // A recipe whose slots run the other way (recoil: less is better), to
    // check that the colours follow the direction and not the arithmetic
    for (int b = 0; b < CRAFT_BLUEPRINT_COUNT; b++) {
        const CraftBlueprint& bp = CRAFT_BLUEPRINTS[b];
        bool lower = false, flat = false;
        for (int s = 0; s < bp.count; s++) {
            const CraftSlot& sl = CRAFT_SLOTS[bp.first + s];
            for (int k = 0; k < sl.effCount; k++) {
                const CraftEffect& e = CRAFT_EFFECTS[sl.effFirst + k];
                if (e.better == 1) lower = true;
                if (e.stat >= 0 && !effectMovesStat(e)) flat = true;
            }
        }
        if (lower && bp.count >= 3) {
            openBlueprint(b);
            for (int s = 0; s < bp.count && s < CRAFT_MAX_SLOTS; s++) {
                craftQuality_[s] = snapToBand(CRAFT_MATERIALS[CRAFT_SLOTS[bp.first + s].material], 820);
            }
            return;
        }
    }
}

void MinerGUI::openQualityForShot(const std::string& blueprint,
                                  const std::vector<std::pair<std::string, int>>& byMaterial) {
    // A blueprint opened at the qualities a player sent, by material; a
    // material not named stays at 500
    for (int b = 0; b < CRAFT_BLUEPRINT_COUNT; b++) {
        if (blueprint != CRAFT_BLUEPRINTS[b].name) continue;
        const CraftBlueprint& bp = CRAFT_BLUEPRINTS[b];
        openBlueprint(b);
        for (int s = 0; s < bp.count && s < CRAFT_MAX_SLOTS; s++) {
            const std::string mat = CRAFT_MATERIALS[CRAFT_SLOTS[bp.first + s].material].name;
            craftQuality_[s] = 500;
            for (const auto& [name, quality] : byMaterial) {
                if (name == mat) craftQuality_[s] = quality;
            }
        }
        return;
    }
}

void MinerGUI::showQualityInfoForShot(bool on) {
    craftQualityInfo_ = on;
    if (crafting_) InvalidateRect(crafting_, nullptr, TRUE);
}

bool MinerGUI::openCardForShot(const std::string& blueprint, const std::string& titleStart,
                               const std::string& system) {
    for (int b = 0; b < CRAFT_BLUEPRINT_COUNT; b++) {
        if (blueprint != CRAFT_BLUEPRINTS[b].name) continue;
        const CraftBlueprint& bp = CRAFT_BLUEPRINTS[b];
        for (int i = 0; i < bp.srcCount; i++) {
            const CraftSource& src = CRAFT_SOURCES[bp.srcFirst + i];
            if (std::string(src.title).rfind(titleStart, 0) != 0) continue;
            if (std::string(src.system).find(system) == std::string::npos) continue;
            openBlueprint(b);
            craftSourceOpen_ = i;
            craftSourceScroll_ = i;   // its row in view, in the accent colour
            if (crafting_) InvalidateRect(crafting_, nullptr, TRUE);
            return true;
        }
    }
    return false;
}

int MinerGUI::craftSearchCountForShot(const std::wstring& query) {
    // the search on its own: whatever the pictures before left in the bar
    // (a material, an outfit, a system) is put back afterwards
    const int material = craftMaterial_, type = craftType_, group = craftGroup_, size = craftSize_,
              cls = craftClass_, owned = craftOwned_, contract = craftContract_, system = craftSystem_;
    const char grade = craftGrade_;
    const std::vector<std::string> factions = craftFactions_;
    const TextField was = craftSearch_;
    craftMaterial_ = craftType_ = craftGroup_ = craftSize_ = craftClass_ = -1;
    craftOwned_ = craftContract_ = craftSystem_ = 0;
    craftGrade_ = 0;
    craftFactions_.clear();
    craftSearch_.set(Chars::fromWide(query));
    const int n = (int)craftRows().size();
    craftMaterial_ = material; craftType_ = type; craftGroup_ = group; craftSize_ = size;
    craftClass_ = cls; craftOwned_ = owned; craftContract_ = contract; craftSystem_ = system;
    craftGrade_ = grade;
    craftFactions_ = factions;
    craftSearch_ = was;
    return n;
}

int MinerGUI::clickUnderCardForShot() {
    if (!crafting_ || craftSourceOpen_ < 0) return -2;
    // paint first, so the hits are the ones on screen
    RedrawWindow(crafting_, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
    const size_t cardFrom = (std::min)(craftCardHitsFrom_, craftHits_.size());
    for (size_t k = 0; k < cardFrom; k++) {
        const auto& hit = craftHits_[k];
        // another contract's row, lying under the card
        if (hit.kind != 12 || hit.value == craftSourceOpen_) continue;
        const int x = (int)(hit.rect.X + hit.rect.Width / 2), y = (int)(hit.rect.Y + hit.rect.Height / 2);
        bool underCard = false;
        for (size_t c = cardFrom; c < craftHits_.size(); c++) {
            if (craftHits_[c].kind == 14 && craftHits_[c].rect.Contains((float)x, (float)y)) underCard = true;
        }
        if (!underCard) continue;
        SendMessageW(crafting_, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y));
        SendMessageW(crafting_, WM_LBUTTONUP, 0, MAKELPARAM(x, y));
        return craftSourceOpen_;
    }
    return -3;   // no row under the card to click - the check proves nothing then
}

void MinerGUI::openContractForShot(bool unfold) {
    // A recipe with contracts - the list of them, and then the first one
    // unfolded, for two screenshots
    for (int b = 0; b < CRAFT_BLUEPRINT_COUNT; b++) {
        // one whose contracts span more than one system, so the filter shows
        bool manySystems = false;
        {
            std::vector<std::string> seen;
            const CraftBlueprint& c = CRAFT_BLUEPRINTS[b];
            for (int i = 0; i < c.srcCount; i++) {
                const std::string w = CRAFT_SOURCES[c.srcFirst + i].system;
                for (const char* n : {"Stanton", "Pyro", "Nyx"}) {
                    if (w.find(n) != std::string::npos &&
                        std::find(seen.begin(), seen.end(), n) == seen.end()) seen.push_back(n);
                }
            }
            manySystems = seen.size() > 1;
        }
        if (CRAFT_BLUEPRINTS[b].srcCount >= 6 && CRAFT_BLUEPRINTS[b].count >= 3 &&
            (manySystems || CRAFT_BLUEPRINTS[b].srcCount >= 10)) {
            openBlueprint(b);
            craftSourceOpen_ = unfold ? 0 : -1;
            return;
        }
    }
}

void MinerGUI::showComponentsForShot() {
    craftOpen_ = -1;
    craftByComponent_ = true;
    craftFilterScroll_ = 0;
    craftMaterial_ = -1;
    craftType_ = -1;
    for (int t = 0; t < CRAFT_TYPE_COUNT; t++) {
        if (std::string(CRAFT_TYPES[t]) == "Shield") { craftType_ = t; break; }
    }
    craftScroll_ = 0;
    if (crafting_) InvalidateRect(crafting_, nullptr, TRUE);
}

void MinerGUI::paintCrafting(HDC hdc) {
    const PageView paged = pageView(crafting_);
    const int cw = paged.width, ch = paged.pageH;

    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBitmap = CreateCompatibleBitmap(hdc, cw, ch);
    HBITMAP oldBitmap = (HBITMAP)SelectObject(memDC, memBitmap);
    {
        Gdiplus::Graphics g(memDC);
        prepareGraphics(g);
        Gdiplus::SolidBrush bgBrush(COL_BG);
        g.FillRectangle(&bgBrush, 0, 0, cw, ch);
        craftHits_.clear();
        // A contract's card lies over the recipe as frosted glass, and a
        // picker's list over the list page: the page is drawn into a picture
        // first - without the card - and the glass shows its blurred copy.
        // While either is up nothing under it lights up: the hover point is
        // kept back for the glass alone, which also leaves the page the same
        // from one pointer move to the next, so its blur comes out of the
        // cache (frostCraft_).
        const bool card = craftOpen_ >= 0 && craftSourceOpen_ >= 0 &&
                          craftSourceOpen_ < CRAFT_BLUEPRINTS[craftOpen_].srcCount;
        const bool picker = craftOpen_ < 0 && cartPickOpen_ && cartOpen_;
        const POINT hover = hoverCraft_;
        if (card || cartPickOpen_) hoverCraft_ = {-1, -1};
        if (card || picker) {
            Gdiplus::Bitmap base(cw, ch, PixelFormat32bppPARGB);
            {
                Gdiplus::Graphics b(&base);
                prepareGraphics(b);
                b.FillRectangle(&bgBrush, 0, 0, cw, ch);
                if (card) {
                    craftCardApart_ = true;
                    paintCraftingDetail(b, cw, ch);
                    craftCardApart_ = false;
                } else {
                    paintCraftingList(b, cw, ch);
                }
            }
            FrostCache::Slot& frost = frostOf(frostCraft_, base, cw, ch);
            hoverCraft_ = hover;
            if (card) {
                frostBackdrop(g, *frost.blur, cw, ch);
                const CraftBlueprint& bp = CRAFT_BLUEPRINTS[craftOpen_];
                paintContractCard(g, cw, ch, CRAFT_SOURCES[bp.srcFirst + craftSourceOpen_]);
            } else {
                drawOneToOne(g, base, cw, ch);
                frost_ = frostBrush(frost);
                paintCartPickList(g, cw, ch);
                frost_ = nullptr;
            }
        } else {
            frostCraft_.clear();   // no glass up: its blur is not kept
            if (craftOpen_ >= 0) paintCraftingDetail(g, cw, ch);
            else paintCraftingList(g, cw, ch);
            hoverCraft_ = hover;
        }
    }
    showPage(hdc, memDC, paged);
    SelectObject(memDC, oldBitmap);
    DeleteObject(memBitmap);
    DeleteDC(memDC);
}

// ---- a picker's list, down over everything else ---------------------------
// The twenty stations in two columns with their system, or the nine methods
// with the game's rating and their three factors; the chosen one marked. Its
// hits go in last, and the click handler looks at them first for as long
// as the list is down.
void MinerGUI::paintCartPickList(Gdiplus::Graphics& g, int cw, int ch) {
    Gdiplus::Font rowFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font numFont(&numeralFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);
    Gdiplus::StringFormat leftMid;
    leftMid.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    leftMid.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    leftMid.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    Gdiplus::StringFormat rightMid;
    rightMid.SetAlignment(Gdiplus::StringAlignmentFar);
    rightMid.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    rightMid.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

    const float M = (float)scale(MARGIN);
    const float rowH = scaleF(22), pad = scaleF(6);
    const bool stations = cartPickOpen_ == 30;
    const int columns = stations ? 2 : 1;
    const int count = stations ? REFINERY_COUNT : REFINING_METHOD_COUNT;
    const int rows = (count + columns - 1) / columns;
    // A station column wide enough for the longest name whole, at GDI+'s
    // widths ("CRU-L1 Ambitious Dream Station"): at 200 px the long names
    // of the Stanton stations all ended in dots, and 250 still cut the
    // longest by a pixel in Windows
    float colW = stations ? scaleF(250) : scaleF(440);
    // a method's three factors, at the right of its row
    auto factorsOf = [](const RefiningMethod& m) {
        std::wstringstream fac;
        fac << std::fixed << std::setprecision(2) << tr(L"Yield \u00D7") << m.yield << tr(L"  Time \u00D7") << m.time
            << tr(L"  Cost \u00D7") << m.cost;
        return fac.str();
    };
    if (stations) {
        for (int i = 0; i < REFINERY_COUNT; i++) {
            colW = (std::max)(colW, lineWidth(g, toW(REFINERIES[i].name), rowFont) + scaleF(64) + scaleF(4) + scaleF(4));
        }
    } else {
        // ...and the methods' wide enough for the longest rating between
        // the name and the factors
        float rating = 0, factors = 0;
        for (int i = 0; i < REFINING_METHOD_COUNT; i++) {
            rating = (std::max)(rating, lineWidth(g, toW(REFINING_METHODS[i].rating), subFont));
            factors = (std::max)(factors, lineWidth(g, factorsOf(REFINING_METHODS[i]), numFont));
        }
        colW = (std::max)(colW, scaleF(150) + rating + scaleF(10) + factors + scaleF(10) + scaleF(4) + scaleF(4));
    }
    Gdiplus::RectF list(cartPickAnchor_.X, cartPickAnchor_.Y + cartPickAnchor_.Height + scaleF(4),
                        colW * columns + 2 * pad, rows * rowH + 2 * pad);
    // Inside the window, whatever the field's place
    if (list.X + list.Width > (float)cw - M) list.X = (std::max)(M, (float)cw - M - list.Width);
    if (list.Y + list.Height > (float)ch - M) list.Y = (std::max)(M, cartPickAnchor_.Y - list.Height - scaleF(4));
    // A pane of frosted glass: the page under it shows through, blurred
    // (paintCrafting takes the picture of it)
    glassPane(g, list, scaleF(R_CARD), scaleF(12), frost_);
    for (int i = 0; i < count; i++) {
        const int c = i / rows, r = i % rows;
        // The whole pitch takes the click; what lights up is a pixel short
        // of it at either edge, so a lit row never touches its neighbour
        const Gdiplus::RectF slot(list.X + pad + c * colW, list.Y + pad + r * rowH, colW - scaleF(4), rowH);
        const Gdiplus::RectF row(slot.X, slot.Y + scaleF(1), slot.Width, slot.Height - scaleF(2));
        const bool on = stations ? (std::clamp(cartStation_, 0, REFINERY_COUNT - 1) == i) : (refineryMethod_ == i);
        const bool hot = isHot(hoverCraft_, slot);
        if (on) selectionFrame(g, row, scaleF(R_CONTROL));
        else if (hot) fillRoundRect(g, row, scaleF(R_CONTROL), COL_HOVER);
        Gdiplus::SolidBrush* nameInk = on ? &accentBrush : (hot ? &textBrush : &dimBrush);
        if (stations) {
            const Refinery& st = REFINERIES[i];
            Gdiplus::RectF nameRect(row.X + scaleF(10), row.Y, row.Width - scaleF(64), row.Height);
            g.DrawString(toW(st.name).c_str(), -1, &rowFont, nameRect, &leftMid, nameInk);
            Gdiplus::RectF sysRect(row.X, row.Y, row.Width - scaleF(10), row.Height);
            g.DrawString(toW(st.system).c_str(), -1, &subFont, sysRect, &rightMid, &faintBrush);
            craftHits_.push_back({slot, 33, i});
        } else {
            const RefiningMethod& m = REFINING_METHODS[i];
            Gdiplus::RectF nameRect(row.X + scaleF(10), row.Y, scaleF(140), row.Height);
            g.DrawString(toW(m.name).c_str(), -1, &rowFont, nameRect, &leftMid, nameInk);
            const std::wstring fac = factorsOf(m);
            const float rateW = (std::max)(scaleF(150), row.Width - scaleF(150) - scaleF(10) - lineWidth(g, fac, numFont) -
                                                            scaleF(10));
            Gdiplus::RectF rateRect(row.X + scaleF(150), row.Y, rateW, row.Height);
            g.DrawString(toW(m.rating).c_str(), -1, &subFont, rateRect, &leftMid, &faintBrush);
            Gdiplus::RectF facRect(row.X, row.Y, row.Width - scaleF(10), row.Height);
            g.DrawString(fac.c_str(), -1, &numFont, facRect, &rightMid, on ? &dimBrush : &faintBrush);
            craftHits_.push_back({slot, 34, i});
        }
    }
}

LRESULT MinerGUI::handleCraftingMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    auto qualityFromX = [&](const CraftHit& hit, float px) {
        const CraftBlueprint& bp = CRAFT_BLUEPRINTS[craftOpen_];
        const CraftSlot& slot = CRAFT_SLOTS[bp.first + hit.value];
        const int qMin = (std::max)(1, (int)slot.minQuality);
        const int qMax = (std::max)(qMin + 1, (int)CRAFT_QUALITY_MAX);
        const float trackW = (std::max)(1.0f, hit.rect.Width - scaleF(16));
        const float t = std::clamp((px - hit.rect.X - scaleF(8)) / trackW, 0.0f, 1.0f);
        int quality = qMin + (int)std::lround(t * (qMax - qMin));
        // Snapped: land on one of the eight values this material is mined at
        if (craftSnap_) {
            quality = snapToBand(CRAFT_MATERIALS[slot.material], quality);
        } else {
            // Free, but magnetic. The ends and the 500 mark are the numbers
            // people aim for, and a one pixel target is not aimable. The
            // reach is measured in PIXELS of the track rather than in
            // quality: a fixed 14 of 1,000 is nine pixels on a wide window
            // and four on a narrow one.
            const int reach = (std::max)(2, (int)std::lround(scaleF(7) * (qMax - qMin) / trackW));
            quality = magnetQuality(quality, qMin, qMax, reach);
        }
        craftQuality_[hit.value] = std::clamp(quality, qMin, qMax);
        craftSlider_ = hit.value;
    };

    switch (uMsg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            paintCrafting(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_TIMER:
            if (wParam == TIMER_CARET) {
                // Nothing to blink while a recipe fills the window
                if (craftOpen_ >= 0) return 0;
                caretOn_ = !caretOn_;
                // just the strip the search box lives in, not the whole window
                RECT box = {scale(MARGIN), scale(58),
                            scale(MARGIN) + scale(CRAFTING_WIDTH) - 2 * scale(MARGIN), scale(94)};
                invalidatePageRect(hwnd, box);
            }
            return 0;
        case WM_LBUTTONDOWN: {
            const float px = (float)(short)LOWORD(lParam);
            const float py = (float)(short)HIWORD(lParam);
            if (cartPickOpen_) {
                // The dropped list takes the click, whatever lies under it:
                // an entry picks, anywhere else only closes the list
                for (const auto& hit : craftHits_) {
                    if (!hit.rect.Contains(px, py)) continue;
                    if (hit.kind == 33) cartStation_ = hit.value;
                    else if (hit.kind == 34) refineryMethod_ = hit.value;
                }
                cartPickOpen_ = 0;
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            // The quality's calculation lies over the recipe: a click anywhere
            // closes it, on the pill as much as beside it
            if (craftQualityInfo_ && craftOpen_ >= 0) {
                craftQualityInfo_ = false;
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            // An open contract card takes the click, whatever lies under it:
            // its link opens the planner, anywhere else only closes the card.
            // The card's close-anywhere is pushed last and the loop below
            // takes the first hit, so a mission row under the card would
            // otherwise win the click.
            if (craftSourceOpen_ >= 0) {
                bool handled = false;
                for (size_t k = (std::min)(craftCardHitsFrom_, craftHits_.size()); k < craftHits_.size(); k++) {
                    const auto& hit = craftHits_[k];
                    if (!hit.rect.Contains(px, py)) continue;
                    if (hit.kind == 36) {
                        openGrindForSet(hit.value);
                        handled = true;
                    }
                    break;
                }
                if (!handled) craftSourceOpen_ = -1;
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            for (const auto& hit : craftHits_) {
                if (!hit.rect.Contains(px, py)) continue;
                if (hit.kind == 0) {
                    craftMaterial_ = (craftMaterial_ == hit.value) ? -1 : hit.value;
                    craftMaterialPicked_ = true;
                    keepOfferedFilters();
                    craftScroll_ = 0;
                } else if (hit.kind == 1) {
                    openBlueprint(hit.value);
                    cartOpen_ = false;
                } else if (hit.kind == 2 && craftOpen_ >= 0) {
                    craftDrag_ = hit.value;
                    craftDragX_ = px;
                    craftDragOnMark_ = false;
                    SetCapture(hwnd);
                    qualityFromX(hit, px);
                } else if (hit.kind == 15 && craftOpen_ >= 0) {
                    // A tooth of the comb, or the 500 mark: set it outright,
                    // and stay ready in case the click turns into a drag
                    const CraftBlueprint& bp = CRAFT_BLUEPRINTS[craftOpen_];
                    const int s = hit.value / 2000;
                    if (s >= 0 && s < bp.count && s < CRAFT_MAX_SLOTS) {
                        const int qMin = (std::max)(1, (int)CRAFT_SLOTS[bp.first + s].minQuality);
                        craftQuality_[s] = std::clamp(hit.value % 2000, qMin, (int)CRAFT_QUALITY_MAX);
                        craftSlider_ = s;
                        craftDrag_ = s;
                        craftDragX_ = px;
                        craftDragOnMark_ = true;
                        SetCapture(hwnd);
                    }
                } else if (hit.kind == 3) {
                    showOreFinderFor(CRAFT_MATERIALS[hit.value].locationName);
                } else if (hit.kind == 4) {
                    craftOpen_ = -1;
                } else if (hit.kind == 20) {
                    cartAdd(hit.value, -1);
                } else if (hit.kind == 21) {
                    cartAdd(hit.value, 1);
                } else if (hit.kind == 22) {
                    cartOpen_ = !cartOpen_;
                    craftScroll_ = 0;
                } else if (hit.kind == 32) {
                    cartStation_ = hit.value;   // the suggestion, taken
                } else if (hit.kind == 30 || hit.kind == 31) {
                    cartPickOpen_ = hit.kind;   // the list drops; the click that follows picks
                } else if (hit.kind == 25) {
                    cart_.clear();
                    saveCart();
                } else if (hit.kind == 24) {
                    // a whole group: armour, ship kit, or what is carried
                    craftGroup_ = (craftGroup_ == hit.value) ? -1 : hit.value;
                    craftType_ = -1;
                    keepOfferedFilters();
                    craftScroll_ = 0;
                    cartOpen_ = false;
                } else if (hit.kind == 6) {
                    if (craftByComponent_ != (hit.value == 1)) craftFilterScroll_ = 0;   // the other list from its top
                    craftByComponent_ = (hit.value == 1);
                    craftScroll_ = 0;
                } else if (hit.kind == 7) {
                    craftType_ = (craftType_ == hit.value) ? -1 : hit.value;
                    craftGroup_ = -1;
                    keepOfferedFilters();
                    cartOpen_ = false;
                    craftScroll_ = 0;
                } else if (hit.kind == 8) {
                    craftGrade_ = (char)hit.value;
                    craftScroll_ = 0;
                } else if (hit.kind == 9) {
                    craftSize_ = hit.value;
                    craftScroll_ = 0;
                } else if (hit.kind == 10) {
                    craftClass_ = hit.value;
                    craftScroll_ = 0;
                } else if (hit.kind == 16) {
                    craftOwned_ = hit.value;
                    craftScroll_ = 0;
                } else if (hit.kind == 18) {
                    craftContract_ = hit.value;
                    craftScroll_ = 0;
                } else if (hit.kind == 29) {
                    // the Missions window, on the planner - or away again
                    if (grindVisible_ && missionsTab_ == 1) toggleGrind();
                    else showMissions(1);
                    return 0;
                } else if (hit.kind == 44) {
                    // the box for the game's texts: the app writes or takes away,
                    // and tells the window back what came of it
                    gameTextBoxClicked(GameTextBox::Contracts, gameTextsOn_, gameNamesOn_, onGameTexts_, onGameNames_);
                } else if (hit.kind == 45) {
                    // ...and the one beside it, for the names, the same way
                    gameTextBoxClicked(GameTextBox::Names, gameTextsOn_, gameNamesOn_, onGameTexts_, onGameNames_);
                } else if (hit.kind == 26) {
                    craftSystem_ = hit.value;
                    craftScroll_ = 0;
                } else if (hit.kind == 27) {
                    if (hit.value < 0) {
                        craftFactions_.clear();     // "any": every outfit again
                        craftScroll_ = 0;
                    } else if (hit.value < (int)factionHits_.size()) {
                        // Each chip is its own switch: picking a second one
                        // widens the list rather than replacing the first
                        const std::string& outfit = factionHits_[hit.value];
                        auto at = std::find(craftFactions_.begin(), craftFactions_.end(), outfit);
                        if (at == craftFactions_.end()) craftFactions_.push_back(outfit);
                        else craftFactions_.erase(at);
                        craftScroll_ = 0;
                    }
                } else if (hit.kind == 28) {
                    craftFactionPick_ = (hit.value == 1);
                } else if (hit.kind == 17) {
                    // Flip it here at once, then tell the app so the file follows
                    const int b = hit.value;
                    if (b >= 0 && b < CRAFT_BLUEPRINT_COUNT) {
                        if ((int)owned_.size() < CRAFT_BLUEPRINT_COUNT) owned_.resize(CRAFT_BLUEPRINT_COUNT);
                        const bool now = owned_[b].empty();
                        owned_[b] = now ? "by hand" : "";
                        if (ownedToggleCallback_) ownedToggleCallback_(b, now);
                    }
                } else if (hit.kind == 37 && craftOpen_ >= 0) {
                    craftQualityInfo_ = true;   // the quality's calculation, unfolded
                } else if (hit.kind == 14) {
                    craftSourceOpen_ = -1;
                } else if (hit.kind == 13) {
                    if (hit.value >= 0 && hit.value < (int)systemHits_.size()) {
                        craftSourceSystem_ = systemHits_[hit.value];
                        craftSourceScroll_ = 0;
                        craftSourceOpen_ = -1;
                    }
                } else if (hit.kind == 35) {
                    // the planner, opened on this recipe's name
                    if (hit.value >= 0 && hit.value < CRAFT_BLUEPRINT_COUNT) {
                        openGrindFor(toW(CRAFT_BLUEPRINTS[hit.value].name));
                    }
                } else if (hit.kind == 12) {
                    craftSourceOpen_ = (craftSourceOpen_ == hit.value) ? -1 : hit.value;
                } else if (hit.kind == 11) {
                    craftSnap_ = (hit.value == 1);
                    if (craftSnap_ && craftOpen_ >= 0) {
                        // Bring every slider onto its material's nearest band
                        const CraftBlueprint& bp = CRAFT_BLUEPRINTS[craftOpen_];
                        for (int s = 0; s < bp.count && s < CRAFT_MAX_SLOTS; s++) {
                            const CraftSlot& sl = CRAFT_SLOTS[bp.first + s];
                            const int qMin = (std::max)(1, (int)sl.minQuality);
                            craftQuality_[s] = std::clamp(
                                snapToBand(CRAFT_MATERIALS[sl.material], craftQuality_[s]),
                                qMin, CRAFT_QUALITY_MAX);
                        }
                    }
                } else if (hit.kind == 5 && craftOpen_ >= 0) {
                    const CraftBlueprint& bp = CRAFT_BLUEPRINTS[craftOpen_];
                    for (int s = 0; s < bp.count && s < CRAFT_MAX_SLOTS; s++) {
                        const int qMin = (std::max)(1, (int)CRAFT_SLOTS[bp.first + s].minQuality);
                        switch (hit.value) {
                            case 0: craftQuality_[s] = qMin; break;
                            case 1: craftQuality_[s] = (std::max)(qMin, CRAFT_QUALITY_BASE); break;
                            case 2: craftQuality_[s] = (std::max)(qMin, (qMin + CRAFT_QUALITY_MAX) / 2); break;
                            default: craftQuality_[s] = CRAFT_QUALITY_MAX; break;
                        }
                    }
                }
                InvalidateRect(hwnd, nullptr, TRUE);
                break;
            }
            return 0;
        }
        case WM_MOUSELEAVE:
            clearHover(hwnd, hoverCraft_);
            return 0;
        case WM_MOUSEMOVE: {
            trackHover(hwnd, hoverCraft_, lParam);
            if (craftDrag_ < 0 || craftOpen_ < 0) return 0;
            const float px = (float)(short)LOWORD(lParam);
            // A value clicked on a mark stands until the pointer has really
            // left it. Windows sends a move with every click, and qualityFromX
            // knows nothing of the mark: it would turn the 500 just clicked
            // into whatever pixel the pointer sits on, or in snapped mode the
            // nearest band.
            if (craftDragOnMark_) {
                if (std::abs(px - craftDragX_) < scaleF(7)) return 0;
                craftDragOnMark_ = false;
            }
            for (const auto& hit : craftHits_) {
                if (hit.kind == 2 && hit.value == craftDrag_) {
                    qualityFromX(hit, px);
                    InvalidateRect(hwnd, nullptr, TRUE);
                    break;
                }
            }
            return 0;
        }
        case WM_LBUTTONUP:
            if (craftDrag_ >= 0) {
                craftDrag_ = -1;
                craftDragOnMark_ = false;
                ReleaseCapture();
            }
            return 0;
        case WM_CAPTURECHANGED:
            // The quality slider, when the mouse-up never comes back
            craftDrag_ = -1;
            craftDragOnMark_ = false;
            return 0;
        case WM_MOUSEWHEEL: {
            // The page first, where the window is shorter than it; then the
            // lists
            if (scrollPage(hwnd, GET_WHEEL_DELTA_WPARAM(wParam))) return 0;
            if (craftOpen_ >= 0) {
                // In an open recipe the wheel walks its contract list
                const int step = GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA;
                craftSourceScroll_ -= step * 2;
                if (craftSourceScroll_ < 0) craftSourceScroll_ = 0;
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            // ...over the materials (or components) on the left, that list:
            // three rows a notch, as Windows scrolls a list
            POINT at = {(LONG)(short)LOWORD(lParam), (LONG)(short)HIWORD(lParam)};
            ScreenToClient(hwnd, &at);
            if (craftFilterList_.Contains((float)at.x, (float)at.y)) {
                craftFilterScroll_ = (std::max)(0, craftFilterScroll_ - (delta / WHEEL_DELTA) * 3);
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            craftScroll_ -= (delta / WHEEL_DELTA) * 3;
            if (craftScroll_ < 0) craftScroll_ = 0;
            InvalidateRect(hwnd, nullptr, TRUE);
            return 0;
        }
        case WM_CHAR: {
            // Every letter goes to the search - none is a shortcut in this
            // window, so a search can start with a B or a G. Not while a
            // recipe is open: the list is what gets searched.
            if (craftOpen_ >= 0) return 0;
            if (!fieldChar(craftSearch_, wParam, craftHalf_)) return 0;
            craftScroll_ = 0;
            InvalidateRect(hwnd, nullptr, TRUE);
            return 0;
        }
        case WM_KEYDOWN:
            if (cartPickOpen_ && (wParam == VK_ESCAPE || wParam == VK_RETURN)) {
                cartPickOpen_ = 0;
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            if (wParam == VK_ESCAPE) {
                // Esc walks back one step at a time: recipe, then search, then out
                if (craftQualityInfo_ && craftOpen_ >= 0) craftQualityInfo_ = false;
                else if (craftSourceOpen_ >= 0) craftSourceOpen_ = -1;
                else if (craftOpen_ >= 0) craftOpen_ = -1;
                else if (!craftSearch_.empty()) { craftSearch_.set({}); craftScroll_ = 0; }
                else if (craftType_ >= 0 || craftMaterial_ >= 0 || craftGrade_ ||
                         craftSize_ >= 0 || craftClass_ >= 0 || craftOwned_ ||
                         craftContract_ || craftSystem_ || !craftFactions_.empty()) {
                    craftOwned_ = 0;
                    craftContract_ = 0;
                    craftSystem_ = 0;
                    craftFactions_.clear();
                    craftFactionPick_ = false;
                    craftType_ = -1;
                    craftMaterial_ = -1;
                    craftGrade_ = 0;
                    craftSize_ = -1;
                    craftClass_ = -1;
                    craftMaterialPicked_ = true;   // do not snap back to the scan
                    craftScroll_ = 0;
                }
                else { toggleCrafting(); return 0; }
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            // The search's own keys while the list shows: the caret, Ctrl+A
            // and what is marked, Backspace and Delete, the clipboard, undo
            if (craftOpen_ < 0) {
                const FieldKey done = fieldKey(craftSearch_, wParam, hwnd);
                if (done != FieldKey::Other) {
                    if (done == FieldKey::Edited) craftScroll_ = 0;
                    if (done != FieldKey::Kept) InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                }
            }
            // The sliders by keyboard: up and down pick the slot, left and
            // right move it - one band per press while snapped
            if (craftOpen_ >= 0 && (wParam == VK_LEFT || wParam == VK_RIGHT || wParam == VK_UP ||
                                    wParam == VK_DOWN || wParam == VK_HOME || wParam == VK_END)) {
                const CraftBlueprint& bp = CRAFT_BLUEPRINTS[craftOpen_];
                const int slots = (std::min)((int)bp.count, (int)CRAFT_MAX_SLOTS);
                if (slots > 0) {
                    if (wParam == VK_UP || wParam == VK_DOWN) {
                        craftSlider_ = (std::clamp(craftSlider_, 0, slots - 1) +
                                        (wParam == VK_DOWN ? 1 : slots - 1)) % slots;
                    } else {
                        const int s = std::clamp(craftSlider_, 0, slots - 1);
                        const CraftSlot& sl = CRAFT_SLOTS[bp.first + s];
                        const CraftMaterial& m = CRAFT_MATERIALS[sl.material];
                        const int qMin = (std::max)(1, (int)sl.minQuality);
                        int q = craftQuality_[s];
                        const bool up = (wParam == VK_RIGHT);
                        if (wParam == VK_HOME) {
                            q = qMin;
                        } else if (wParam == VK_END) {
                            q = CRAFT_QUALITY_MAX;
                        } else if (craftSnap_ && m.bands[0]) {
                            int best = q;
                            for (int i = 0; i < 8; i++) {
                                const int b = (int)m.bands[i];
                                if (!b || b < qMin) continue;
                                if (up && b > q && (best == q || b < best)) best = b;
                                if (!up && b < q && (best == q || b > best)) best = b;
                            }
                            q = best;
                        } else {
                            // Free: five at a time, twenty-five with shift -
                            // but never straight over one of the three
                            // numbers the slider is about.
                            q = stepQuality(q, qMin, (int)CRAFT_QUALITY_MAX, up,
                                            (GetKeyState(VK_SHIFT) & 0x8000) != 0);
                        }
                        craftQuality_[s] = std::clamp(q, qMin, (int)CRAFT_QUALITY_MAX);
                        craftSlider_ = s;
                    }
                    InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                }
            }
            if ((wParam == VK_NEXT || wParam == VK_PRIOR) && craftOpen_ < 0) {
                craftScroll_ += (wParam == VK_NEXT ? 10 : -10);
                if (craftScroll_ < 0) craftScroll_ = 0;
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            break;
        case WM_KILLFOCUS:
            // The focus gone elsewhere: a list left hanging would take the
            // next click meant for something else
            if (cartPickOpen_) {
                cartPickOpen_ = 0;
                InvalidateRect(hwnd, nullptr, TRUE);
            }
            break;
        case WM_CLOSE:
            craftingVisible_ = false;
            railRepaint();
            cartPickOpen_ = 0;
            ShowWindow(hwnd, SW_HIDE);
            return 0;
    }
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

}  // namespace SCMiner
