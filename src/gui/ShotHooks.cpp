// DevShots hooks that put the notes, Blueprints, Ore Finder and scan
// windows into a state for a picture. Other windows keep their hooks beside
// their own code.
#include "GuiInternal.h"

namespace SCMiner {

void MinerGUI::setLookingOpenForShot(bool open) { setLookingOpen(open); }

int MinerGUI::fitShownForShot(int fit) {
    const int was = fit_;
    fit_ = fit >= 0 && fit < (int)fits_.size() ? fit : -1;
    ship_ = fit_ >= 0 ? fits_[(size_t)fit_].ship : nullptr;
    keepOverlayHeight();
    return was;
}

void MinerGUI::setPulseForShot(bool on) {
    // The 600 ms timer would flip it back mid-pump; a picture needs it still
    if (on) KillTimer(hwnd_, 1);
    else if (liveModeActive_) SetTimer(hwnd_, 1, 600, nullptr);
    pulseOn_ = on;
    InvalidateRect(hwnd_, nullptr, TRUE);
}

void MinerGUI::importForShot(const std::wstring& file) {
    importNotesFrom(std::filesystem::path(file));
    if (notes_) InvalidateRect(notes_, nullptr, TRUE);
}

void MinerGUI::openMethodForShot() {
    refineryMethodOpen_ = true;
    if (refinery_) InvalidateRect(refinery_, nullptr, TRUE);
}

void MinerGUI::openCartPickForShot(int kind) {
    cartOpen_ = true;
    cartPickOpen_ = kind;
    if (crafting_) InvalidateRect(crafting_, nullptr, TRUE);
}

void MinerGUI::openLookingForShot() {
    // Two ticked, so the field above says something and the list shows both
    // states; then the panel, which is what the shot is for
    for (const char* ore : {"Quantainium", "Stileron"}) {
        if (!lookingForOre(ore)) toggleLookingFor(ore);
    }
    setLookingOpen(true);
}

void MinerGUI::openOreForShot(const char* ore) {
    // Laranite: mined in enough places, at different odds, to show what the
    // list is for - Quantainium reads 2 % everywhere and says nothing
    showOreFinderFor(ore);
}

void MinerGUI::suggestForShot() {
    suggestions_ = suggestionsAt(L"heading out to daym", 19);
    suggestChoice_ = 0;
    if (suggestions_.empty()) return;
    if (!notesSuggest_) {
        notesSuggest_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"BedrockSuggest", L"",
                                        WS_POPUP, 0, 0, 10, 10, notes_, nullptr, hInstance_, nullptr);
        if (notesSuggest_) roundPopupCorners(notesSuggest_);
    }
    if (!notesSuggest_) return;
    SetWindowPos(notesSuggest_, HWND_TOPMOST, headless_ ? -31000 : 200, headless_ ? -31000 : 200,
                 scale(230),
                 scale(8) + (std::min)((int)suggestions_.size(), SUGGEST_ROWS) * scale(SUGGEST_ROW) + scale(16),
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(notesSuggest_, nullptr, TRUE);
}

void MinerGUI::openPlaceForShot() {
    showPlaceFinderFor("Daymar");
}

bool MinerGUI::pointInPlannerForShot(int kind, const std::string& value, bool click) {
    if (!planner_) return false;
    hoverPlan_ = {-1, -1};
    // painted first, so the hits are those of the window as it stands
    if (HDC dc = GetDC(planner_)) {
        paintPlanner(dc);
        ReleaseDC(planner_, dc);
    }
    InvalidateRect(planner_, nullptr, FALSE);
    for (const auto& hit : planHits_) {
        if (hit.kind != kind || hit.value != value) continue;
        const int x = (int)(hit.rect.X + hit.rect.Width / 2), y = (int)(hit.rect.Y + hit.rect.Height / 2);
        if (click) SendMessageW(planner_, WM_LBUTTONDOWN, 0, MAKELPARAM(x, y));
        else hoverPlan_ = {x, y};
        return true;
    }
    return false;
}

bool MinerGUI::wheelPlannerForShot(bool places, int notches) {
    if (!planner_) return false;
    hoverPlan_ = {-1, -1};
    if (HDC dc = GetDC(planner_)) {
        paintPlanner(dc);
        ReleaseDC(planner_, dc);
    }
    RECT rc;
    GetClientRect(planner_, &rc);
    // over the middle of the list of places, or of the card
    const Gdiplus::RectF over = places ? plannerPlaceList_
                                       : Gdiplus::RectF((float)rc.right - scaleF(120), (float)rc.bottom / 2, 1, 1);
    if (over.Width <= 0) return false;
    POINT at = {(LONG)(over.X + over.Width / 2), (LONG)(over.Y + over.Height / 2)};
    ClientToScreen(planner_, &at);
    SendMessageW(planner_, WM_MOUSEWHEEL, MAKEWPARAM(0, (WORD)(short)(notches * WHEEL_DELTA)),
                 MAKELPARAM((WORD)(short)at.x, (WORD)(short)at.y));
    return true;
}

// A name being typed into the open note, and what the notebook offers for
// it, so the screenshot for the website shows the autocomplete. The letters
// go in the way a paste would, the caret ends behind them, and the list is
// worked out and placed by the very code that does it while typing.
void MinerGUI::suggestInNoteForShot(const std::wstring& typed) {
    if (!notesEdit_ || noteIndex_ < 0) return;
    const int end = GetWindowTextLengthW(notesEdit_);
    SendMessageW(notesEdit_, EM_SETSEL, (WPARAM)end, (LPARAM)end);
    SendMessageW(notesEdit_, EM_REPLACESEL, FALSE, (LPARAM)typed.c_str());
    const int caret = GetWindowTextLengthW(notesEdit_);
    SendMessageW(notesEdit_, EM_SETSEL, (WPARAM)caret, (LPARAM)caret);
    // Filed at once, so the hidden run's drawing of the note has the letters
    typingForShot_ = true;
    saveNote();
    updateSuggestions(true);
    typingForShot_ = false;
}

void MinerGUI::placeSuggestForShot() {
    if (!notesSuggest_ || !notes_ || suggestions_.empty()) return;
    POINT at = {(LONG)noteEndShown_.X, (LONG)noteEndShown_.Y};
    ClientToScreen(notes_, &at);
    RECT r{};
    GetWindowRect(notesSuggest_, &r);
    SetWindowPos(notesSuggest_, HWND_TOPMOST, at.x, at.y + scale(18), r.right - r.left, r.bottom - r.top,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

void MinerGUI::acceptSuggestForShot() {
    typingForShot_ = true;
    acceptSuggestion();
    saveNote();
    typingForShot_ = false;
    hideSuggestions();
}

void MinerGUI::openNoteForShot() {
    // The longest note there is: a picture of the window is worth more with
    // something in it than with the alphabetically first thing in it
    const auto& folders = book_.folders();
    int bestF = -1, bestN = -1;
    size_t most = 0;
    for (int f = 0; f < (int)folders.size(); f++) {
        for (int n = 0; n < (int)folders[f].notes.size(); n++) {
            const size_t size = book_.body(f, n).size();
            if (bestF < 0 || size > most) {
                most = size;
                bestF = f;
                bestN = n;
            }
        }
    }
    if (bestF >= 0) openNote(bestF, bestN);
}

void MinerGUI::openTrashForShot() {
    // throw the second note of the first folder that has two away, then look
    const auto& folders = book_.folders();
    for (int f = 0; f < (int)folders.size(); f++) {
        if (folders[f].notes.size() >= 2) {
            book_.trashNote(f, 1);
            break;
        }
    }
    trashOpen_ = true;
    if (notes_) InvalidateRect(notes_, nullptr, TRUE);
}

void MinerGUI::widestFilterForShot() {
    // The type whose recipes carry the most different sizes: that is the
    // longest the filter bar ever gets, and where it comes closest to the
    // shopping list at the other end
    int best = -1;
    size_t most = 0;
    for (int t = 0; t < CRAFT_TYPE_COUNT; t++) {
        std::set<int> sizes;
        for (int b = 0; b < CRAFT_BLUEPRINT_COUNT; b++) {
            if (CRAFT_BLUEPRINTS[b].type == t && CRAFT_BLUEPRINTS[b].size >= 0) {
                sizes.insert(CRAFT_BLUEPRINTS[b].size);
            }
        }
        if (sizes.size() > most) { most = sizes.size(); best = t; }
    }
    craftType_ = best;
    craftGroup_ = -1;
    cartOpen_ = false;
    craftByComponent_ = true;
    craftMaterial_ = -1;
    craftScroll_ = 0;
    // ...with the faction list dropped, which is the widest the bar gets
    craftFactionPick_ = true;
    if (crafting_) InvalidateRect(crafting_, nullptr, TRUE);
}

// The list cut down to where a recipe can be earned and who hands it over.
// Pyro, and whichever outfit reaches the most recipes there - picked from
// the data rather than named, so the picture keeps telling the truth when
// the game files change.
void MinerGUI::narrowByContractForShot() {
    craftType_ = -1;
    craftGroup_ = -1;
    craftMaterial_ = -1;
    craftByComponent_ = true;
    cartOpen_ = false;
    craftSystem_ = 2;            // Pyro
    craftFactionPick_ = true;
    std::map<std::string, int> reach;
    for (int b = 0; b < CRAFT_BLUEPRINT_COUNT; b++) {
        const CraftBlueprint& bp = CRAFT_BLUEPRINTS[b];
        std::set<std::string> outfits;
        for (int i = 0; i < bp.srcCount; i++) {
            const CraftSource& src = CRAFT_SOURCES[bp.srcFirst + i];
            if ((craftSystemsOf(src) & 2) && *src.faction) outfits.insert(src.faction);
        }
        for (const auto& outfit : outfits) reach[outfit]++;
    }
    // The two that reach the most recipes in Pyro, both at once - the
    // picture is there to show that more than one may be picked
    craftFactions_.clear();
    std::vector<std::pair<int, std::string>> ranked;
    for (const auto& entry : reach) ranked.push_back({entry.second, entry.first});
    std::sort(ranked.begin(), ranked.end(),
              [](const std::pair<int, std::string>& a, const std::pair<int, std::string>& b) {
                  return a.first > b.first;
              });
    for (size_t i = 0; i < ranked.size() && i < 2; i++) craftFactions_.push_back(ranked[i].second);
    craftScroll_ = 0;
    if (crafting_) InvalidateRect(crafting_, nullptr, TRUE);
}

void MinerGUI::cartForShot() {
    // Three different things, so the picture shows what the list is for:
    // several recipes at once and the material they come to together
    static const char* const want[] = {"Omnisky III Cannon", "DynaFlux", "Bulwark"};
    static const int howMany[] = {2, 1, 3};
    cart_.clear();
    for (int i = 0; i < 3; i++) {
        for (int b = 0; b < CRAFT_BLUEPRINT_COUNT; b++) {
            if (std::string(CRAFT_BLUEPRINTS[b].name) == want[i]) {
                cart_.push_back({b, howMany[i]});
                break;
            }
        }
    }
    craftOpen_ = -1;
    cartOpen_ = true;
    if (crafting_) InvalidateRect(crafting_, nullptr, TRUE);
}

void MinerGUI::cartOnlyForShot(const char* blueprint) {
    cart_.clear();
    for (int b = 0; blueprint && b < CRAFT_BLUEPRINT_COUNT; b++) {
        if (std::string(CRAFT_BLUEPRINTS[b].name) == blueprint) {
            cart_.push_back({b, 1});
            break;
        }
    }
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::dragNoteForShot(bool on) {
    if (!on) {
        dragging_ = false;
        dragFolder_ = dragNote_ = dropFolder_ = -1;
        if (notes_) InvalidateRect(notes_, nullptr, TRUE);
        return;
    }
    // the first note of the first folder that has one, on its way to the
    // next folder along
    const auto& folders = book_.folders();
    int from = -1, to = -1;
    for (int f = 0; f < (int)folders.size(); f++) {
        if (from < 0 && !folders[f].notes.empty()) from = f;
        else if (from >= 0 && to < 0) to = f;
    }
    if (from < 0) return;
    noteFolder_ = from;
    noteIndex_ = 0;
    dragFolder_ = from;
    dragNote_ = 0;
    dragging_ = true;
    dropFolder_ = -1;
    dragAt_ = {scale(120), scale(150)};
    // the rows are where the last paint left them, so the pointer can be put
    // on the folder it is supposed to be over
    for (const auto& hit : noteHits_) {
        if (hit.kind == 0 && hit.value == to) {
            dropFolder_ = to;
            dragAt_ = {(LONG)(hit.rect.X + hit.rect.Width * 0.4f),
                       (LONG)(hit.rect.Y + hit.rect.Height * 0.5f)};
        }
    }
    if (notes_) InvalidateRect(notes_, nullptr, TRUE);
}

void MinerGUI::startNamingForShot() {
    startNaming(1, L"New folder");
}

}  // namespace SCMiner
