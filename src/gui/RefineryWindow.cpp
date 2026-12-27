// The Refinery window: which station pays best for what is in the hold,
// the work orders and their calendar, typing amounts, and the window's
// messages; also the refinery state Application hands over.
#include "GuiInternal.h"
#include "Cockpit.h"
#include "Lang.h"
#include "RefineryView.h"

namespace SCMiner {

namespace K = cockpit;

namespace {

// where the calculator's two lists stand, px at 100 % (the sheet refinery_stations_cockpit)
constexpr float LIST_TOP = 152;     // the cargo and station panels' top, under the method panel
constexpr float LIST_ROWS = 50;     // ...their first row, under head and column labels
constexpr float LIST_FOOT = 28;     // under the rows: the line "Showing ..." and the panel's margin
constexpr float CARGO_W = 284;
// an order's panel (the sheet refinery_entwurf): places from its top and left edge
constexpr float ORDER_FIRST_ROW = 66;   // the first part's baseline
constexpr float ORDER_ROW = 22;         // from one part to the next
constexpr float ORDER_FACTS = 25;       // from the last part to a running one's facts
constexpr float ORDER_NAME = 150;       // a part's name ...
constexpr float ORDER_QUALITY = 246;    // ...its quality's chip ...
constexpr float ORDER_SCU = 436;        // ...and where its SCU ends
constexpr float ORDER_FACTS_X = 136;    // the facts of a running one start here

// "Titanium (Ore)" is the refinery's own spelling; the short form drops the bracket
std::wstring shortName(const std::string& s) { return toW(s.substr(0, s.find(" ("))); }

std::wstring signedText(int v) { return (v > 0 ? L"+" : L"") + std::to_wstring(v); }

// A key of today's lines without the spaces that set it apart there
std::wstring trimmed(const std::wstring& s) {
    const size_t first = s.find_first_not_of(L' ');
    return first == std::wstring::npos ? L"" : s.substr(first, s.find_last_not_of(L' ') - first + 1);
}


// aUEC the way a work-order screen writes them: 4,922
std::wstring figureText(float v) {
    std::wstringstream s;
    s << std::fixed << std::setprecision(0) << v;
    std::wstring d = s.str();
    for (int i = (int)d.size() - 3; i > 0; i -= 3) d.insert(i, L",");
    return d;
}

std::wstring durationText(float seconds) {
    std::wstringstream s;
    if (seconds < 90.0f) { s << (int)std::lround(seconds) << tr(L" s"); return s.str(); }
    const int mins = (int)std::lround(seconds / 60.0f);
    if (mins < 90) { s << mins << tr(L" min"); return s.str(); }
    const int hours = mins / 60;
    if (hours < 48) { s << hours << tr(L" h ") << (mins % 60) << tr(L" min"); return s.str(); }
    s << (hours / 24) << tr(L" d ") << (hours % 24) << tr(L" h");
    return s.str();
}

// The time of day, hh:mm
std::wstring clockText(long long t) {
    std::time_t at = (std::time_t)t;
    std::tm local = {};
#ifdef _WIN32
    localtime_s(&local, &at);
#else
    localtime_r(&at, &local);
#endif
    wchar_t buf[16];
    std::wcsftime(buf, 16, L"%H:%M", &local);
    return buf;
}

// A workload step's colour, light to extreme
Gdiplus::Color stepColour(int step) {
    return step == 0   ? COL_GREEN
           : step == 1 ? COL_YELLOW
           : step == 2 ? COL_ORANGE
           : step == 3 ? COL_RED
                       : COL_TEXT_DIM;
}

// The running order whose calendar code the Refinery window unfolds: the one
// the button was clicked for (refineryOrderKey), -1 none or no longer running
int unfoldedOrder(const std::vector<RefineryOrder>& orders, const std::string& key, long long now) {
    if (key.empty()) return -1;
    for (int i = 0; i < (int)orders.size(); i++) {
        if (orders[i].due > now && refineryOrderKey(orders[i]) == key) return i;
    }
    return -1;
}

}  // namespace

void MinerGUI::setRefineryOrders(std::vector<RefineryOrder> orders) {
    refineryOrders_ = std::move(orders);
    if (refinery_) InvalidateRect(refinery_, nullptr, FALSE);
    keepRefineryBadge();
}

void MinerGUI::setRefineryWorkloads(std::map<std::string, RefineryWorkload> workloads) {
    refineryWorkloads_ = std::move(workloads);
    if (refinery_) InvalidateRect(refinery_, nullptr, FALSE);
}

void MinerGUI::setRefineryShare(bool on, bool available) {
    refineryShareOn_ = on;
    refineryShareAvailable_ = available;
    if (refinery_) InvalidateRect(refinery_, nullptr, FALSE);
}

bool MinerGUI::refineryShown() const {
    return refinery_ && IsWindowVisible(refinery_);
}

int MinerGUI::refineryDoneCount() const {
    const long long now = (long long)std::time(nullptr);
    int done = 0;
    for (const RefineryOrder& o : refineryOrders_) done += o.due <= now ? 1 : 0;
    return done;
}

void MinerGUI::keepRefineryBadge() {
    const int done = refineryDoneCount();
    if (done != refineryDoneShown_) {
        refineryDoneShown_ = done;
        if (btnRefinery_) InvalidateRect(btnRefinery_, nullptr, FALSE);
        railRepaint();   // ...and the rail's
    }
    if (!hwnd_) return;
    if (done < (int)refineryOrders_.size()) {
        SetTimer(hwnd_, TIMER_REFINERY_DONE, 15000, nullptr);
    } else {
        KillTimer(hwnd_, TIMER_REFINERY_DONE);
    }
}

// ---------------------------------------------------------------------------
// Refinery: which station pays best for what is in the hold. The numbers are
// the station's own modifier in percent. Stations share profiles - every Pyro
// refinery runs the same one - which is why whole groups read alike, and why
// a station with no entry for a material shows a dash rather than a nought:
// "no modifier listed" is what the data says, and zero would be a claim.
// ---------------------------------------------------------------------------
LRESULT CALLBACK MinerGUI::RefineryProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (g_guiInstance) return g_guiInstance->toolMessage(hwnd, uMsg, wParam, lParam, &MinerGUI::handleRefineryMessage);
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

bool MinerGUI::refineryPicked(int material) const {
    return std::find(refineryPicked_.begin(), refineryPicked_.end(), material) !=
           refineryPicked_.end();
}

int MinerGUI::refineryIndexOfCraftMaterial(int craftMaterial) {
    if (craftMaterial < 0 || craftMaterial >= CRAFT_MATERIAL_COUNT) return -1;
    std::string want = CRAFT_MATERIALS[craftMaterial].name;
    const size_t bracket = want.find(" (");
    if (bracket != std::string::npos) want = want.substr(0, bracket);
    for (int m = 0; m < REFINERY_MATERIAL_COUNT; m++) {
        std::string have = REFINERY_MATERIALS[m];
        const size_t b2 = have.find(" (");
        if (b2 != std::string::npos) have = have.substr(0, b2);
        if (_stricmp(have.c_str(), want.c_str()) == 0) return m;
    }
    return -1;
}

float MinerGUI::refineryAmountOf(int material) const {
    if (material < 0 || material >= (int)refineryAmount_.size()) return 0.0f;
    return refineryAmount_[material];
}

// Puts one amount in the hold, or takes it out when it falls to nothing.
// Everything that changes a figure goes through here so the tick list and
// the figures cannot drift apart.
void MinerGUI::refinerySet(int material, float v) {
    if (refineryAmount_.empty()) refineryAmount_.assign(REFINERY_MATERIAL_COUNT, 0.0f);
    if (material < 0 || material >= (int)refineryAmount_.size()) return;
    if (v < 0.0f) v = 0.0f;
    if (v > 999.0f) v = 999.0f;
    // The terminal counts in cSCU, so hundredths are the finest real amount
    v = std::round(v * 100.0f) / 100.0f;
    refineryAmount_[material] = v;
    // An amount of nothing is not in the hold
    auto at = std::find(refineryPicked_.begin(), refineryPicked_.end(), material);
    if (v <= 0.0f && at != refineryPicked_.end()) refineryPicked_.erase(at);
    else if (v > 0.0f && at == refineryPicked_.end()) refineryPicked_.push_back(material);
}

// One step of the amount. Coarse near a full hold, fine near nothing - a
// Prospector carries 32 SCU and a recipe wants hundredths, and one step size
// cannot serve both without a lot of clicking at one end or the other. The
// rungs below ten are fractions because that is where real holds sit; for
// anything that would take a lot of clicking, the figure is typed instead.
void MinerGUI::refineryStep(int material, float by) {
    if (material < 0 || material >= REFINERY_MATERIAL_COUNT) return;
    const float v = refineryAmountOf(material);
    const float step = v >= 50.0f ? 5.0f
                     : (v >= 10.0f ? 1.0f
                     : (v >= 1.0f ? 0.25f : 0.05f));
    // Stepping DOWN out of a band uses the band below's rung, or 10.00 would
    // step to 9.00 and 1.00 to 0.75 - a rung the way up never lands on
    const float down = v > 50.0f ? 5.0f : (v > 10.0f ? 1.0f : (v > 1.0f ? 0.25f : 0.05f));
    refinerySet(material, v + by * (by < 0 ? down : step));
}

// Click the figure and it takes digits until Enter. The buffer starts empty
// rather than pre-filled: the amount is read off a cargo screen and typed
// whole, and having to clear an old figure first is a step for nothing.
void MinerGUI::refineryTypeStart(int material) {
    refineryTypeCommit();
    refineryTyping_ = material;
    refineryTypeBuf_.clear();
}

void MinerGUI::refineryTypeCommit() {
    if (refineryTyping_ < 0) return;
    const int material = refineryTyping_;
    const std::wstring buf = refineryTypeBuf_;
    refineryTyping_ = -1;
    refineryTypeBuf_.clear();
    if (buf.empty()) return;   // clicked away without typing: leave it alone
    // "1." and "." are half-typed, not zero - wcstod stops where it stops and
    // an empty parse leaves the amount as it was
    wchar_t* end = nullptr;
    const double v = std::wcstod(buf.c_str(), &end);
    if (end == buf.c_str()) return;
    refinerySet(material, (float)v);
}

void MinerGUI::refineryTypeCancel() {
    refineryTyping_ = -1;
    refineryTypeBuf_.clear();
}

bool MinerGUI::createRefinery() {
    if (refinery_) return true;
    // no taller than the screen the main window is on (ToolWindows.cpp)
    const DWORD style = TOOL_STYLE | WS_CLIPCHILDREN;
    const SIZE size = toolWindowSize(style, REFINERY_WIDTH, REFINERY_HEIGHT, 0, workAreaOf(hwnd_));
    refinery_ = CreateWindowExW(0, L"BedrockRefinery", tr(L"Bedrock · Refinery"),
                                style, CW_USEDEFAULT, CW_USEDEFAULT, size.cx, size.cy,
                                hwnd_, nullptr, hInstance_, nullptr);
    if (!refinery_) {
        std::cerr << "[GUI] refinery window failed: " << GetLastError() << std::endl;
        return false;
    }
    BOOL darkMode = TRUE;
    DwmSetWindowAttribute(refinery_, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &darkMode, sizeof(darkMode));
    addToolPage(refinery_, REFINERY_WIDTH, REFINERY_HEIGHT);
    placeRefinery();
    return true;
}

// To the right of the main window when the screen has room, else to its left
void MinerGUI::placeRefinery() {
    if (headless_) {
        SetWindowPos(refinery_, HWND_BOTTOM, -32000, -30000, 0, 0,
                     SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        return;
    }
    RECT main;
    GetWindowRect(hwnd_, &main);
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    GetMonitorInfo(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi);
    const SIZE size = fittedToolSize(refinery_, mi.rcWork);
    const int w = size.cx, h = size.cy;
    int x = main.right + scale(8);
    if (x + w > mi.rcWork.right) x = main.left - w - scale(8);
    if (x < mi.rcWork.left) x = (int)mi.rcWork.left;
    int y = main.top;
    if (y + h > mi.rcWork.bottom) y = (std::max)((int)mi.rcWork.top, (int)mi.rcWork.bottom - h);
    SetWindowPos(refinery_, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
}

// The work orders the refinery's terminal showed (Application::lookForRefinery): the ready ones first, then the
// running ones, a panel each - where, what comes out of it, when - and a running one's calendar code
void MinerGUI::paintRefineryOrders(Gdiplus::Graphics& g, int cw, int ch, float top) {
    const float px = scaleF(1.0f);
    const float M = (float)scale(MARGIN);
    const long long now = (long long)std::time(nullptr);
    const Gdiplus::RectF info = drawRefineryInfo(g, (float)cw - M - scaleF(8), top + scaleF(20));
    refNotes_.push_back({info, {tr(L"Read at the REFINEMENT CENTER"), tr(L"Collected orders are removed automatically"),
                                tr(L"\"Collected\" removes one manually")}});
    if (refineryOrders_.empty()) {
        refineryQrOrder_.clear();
        const Gdiplus::Font body = K::font(K::Style::Body, px);
        Gdiplus::SolidBrush dim(COL_TEXT_DIM);
        g.DrawString(tr(L"No work orders yet. Open a refinery's REFINEMENT CENTER while Bedrock is running: the work orders "
                     L"shown there are read from the screen and listed here with output and completion time."),
                     -1, &body, Gdiplus::RectF(M, top + scaleF(33), (float)cw - 2 * M, scaleF(60)), nullptr, &dim);
        return;
    }

    const std::vector<int> order = refineryview::ordersReadyFirst(refineryOrders_, now);
    const int total = (int)order.size();
    int ready = 0;
    float nameW = 0;
    for (const RefineryOrder& o : refineryOrders_) {
        ready += o.due <= now ? 1 : 0;
        for (const RefineryOrder::Part& p : o.parts) {
            nameW = (std::max)(nameW, K::textWidth(g, px, shortName(p.material), K::Style::Body));
        }
    }
    // the quality and SCU columns give way to a long material name
    const float qualityX = (std::max)(M + scaleF(ORDER_QUALITY), M + scaleF(ORDER_NAME) + nameW + scaleF(8));

    // The running order whose calendar code is unfolded in its panel - folded again once it is done or gone - and the
    // code, made again only when the entry it carries changes
    const int unfolded = unfoldedOrder(refineryOrders_, refineryQrOrder_, now);
    if (unfolded < 0) refineryQrOrder_.clear();
    const int qrQuiet = 3, qrModule = (std::max)(2, (int)std::lround(scaleF(3)));
    float qrSide = 0;
    if (unfolded >= 0) {
        const std::string entry = refineryOrderEvent(refineryOrders_[unfolded]);
        if (entry != refineryQrOf_) {
            refineryQr_ = PhoneServer::qrCode(entry, refineryQrSize_);
            refineryQrOf_ = entry;
        }
        if (refineryQrSize_ > 0) qrSide = (float)(qrModule * (refineryQrSize_ + 2 * qrQuiet));
    }

    // As many panels as the page holds; with more orders than that, the wheel walks them and the line under the
    // last panel says so. A group's word stands over its first panel in view.
    auto readyAt = [&](int at) { return refineryOrders_[order[at]].due <= now; };
    auto heightAt = [&](int at) {
        const int i = order[at];
        return refineryOrderHeight(refineryOrders_[i], now) + (i == unfolded && qrSide > 0 ? qrSide + scaleF(8) : 0.0f);
    };
    auto topAt = [&](int at, int from, float bottom) {
        if (at == from) return top + scaleF(33);
        return bottom + (readyAt(at) != readyAt(at - 1) ? scaleF(41) : scaleF(12));
    };
    const float limit = (float)ch - scaleF(LIST_FOOT);
    auto fitFrom = [&](int from) {
        int n = 0;
        float bottom = 0;
        for (int at = from; at < total; at++) {
            bottom = topAt(at, from, bottom) + heightAt(at);
            if (n > 0 && bottom > limit) break;
            n++;
        }
        return n;
    };
    int lastFirst = total - 1;
    while (lastFirst > 0 && fitFrom(lastFirst - 1) == total - (lastFirst - 1)) lastFirst--;
    refineryOrdersScroll_ = std::clamp(refineryOrdersScroll_, 0, lastFirst);
    if (refineryQrReveal_ && unfolded >= 0) {
        const int at = (int)(std::find(order.begin(), order.end(), unfolded) - order.begin());
        refineryOrdersScroll_ = (std::min)(refineryOrdersScroll_, at);
        while (refineryOrdersScroll_ + fitFrom(refineryOrdersScroll_) <= at) refineryOrdersScroll_++;
    }
    refineryQrReveal_ = false;

    const int first = refineryOrdersScroll_;
    const int last = first + fitFrom(first);
    float bottom = 0;
    for (int at = first; at < last; at++) {
        const float y = topAt(at, first, bottom);
        if (at == first || readyAt(at) != readyAt(at - 1)) {
            K::groupLabel(g, px, M, y - scaleF(9), readyAt(at) ? tr(L"Ready") : tr(L"Running"),
                          readyAt(at) ? ready : total - ready);
        }
        const int i = order[at];
        paintRefineryOrder(g, i, Gdiplus::RectF(M, y, (float)cw - 2 * M, heightAt(at)), qualityX,
                           i == unfolded ? qrSide : 0.0f, qrModule, qrQuiet);
        bottom = y + heightAt(at);
    }
    if (first > 0 || last < total) {
        drawRefineryShowing(g, first, last - first, (float)cw - M, bottom + scaleF(18));
    }
}

// How high an order's panel is without a calendar code: a row for each part, a running one's facts and bar under them
float MinerGUI::refineryOrderHeight(const RefineryOrder& o, long long now) const {
    const float rows = (float)((std::max)(1, (int)o.parts.size()) - 1) * ORDER_ROW;
    if (o.due <= now) return scaleF(84 + rows);
    const bool bar = refineryview::runningFraction(o.placed, o.due, now) >= 0;
    return scaleF(ORDER_FIRST_ROW + rows + ORDER_FACTS + (bar ? 31 : 15));
}

// One order's panel: ready ones say since when, running ones how long still, how far they are and their calendar
void MinerGUI::paintRefineryOrder(Gdiplus::Graphics& g, int index, const Gdiplus::RectF& card, float qualityX,
                                  float qrSide, int qrModule, int qrQuiet) {
    const RefineryOrder& o = refineryOrders_[index];
    const float px = scaleF(1.0f);
    const long long now = (long long)std::time(nullptr);
    const bool done = o.due <= now;
    const float x0 = card.X + scaleF(16), xr = card.X + card.Width - scaleF(16);
    const float b = card.Y + scaleF(ORDER_FIRST_ROW);

    K::panel(g, px, card.X, card.Y, card.Width, card.Height);
    const std::wstring sub = o.number >= 0 ? tr(L"Work order") + (L" " + std::to_wstring(o.number)) : L"";
    K::panelHead(g, px, card.X, card.Y, card.Width, K::Icon::Pin, toW(o.station),
                 {.sub = sub, .light = done ? tr(L"Complete") : tr(L"Running"),
                  .lightColour = done ? COL_GREEN : COL_ACCENT});

    // what a ready one hides until the pointer is on it
    if (done) {
        std::vector<std::wstring> lines;
        if (!o.method.empty()) lines.push_back(toW(o.method));
        if (o.cost >= 0) lines.push_back(figureText((float)o.cost) + tr(L" aUEC"));
        lines.push_back(o.placed > 0 ? tr(L"placed ") + clockText(o.placed)
                                     : tr(L"Read at terminal, ") + clockText(o.seen));
        refNotes_.push_back({card, lines});
    }
    // an icon's own card: what its time is
    auto timeNote = [&](float from, float to, float base, const std::wstring& words) {
        refNotes_.push_back({Gdiplus::RectF(from, base - scaleF(12), to - from, scaleF(16)), {words}});
    };

    // what comes out, the best quality first. The parts keep the terminal's order in the order itself: its key and
    // the calendar entry go by the first.
    std::vector<const RefineryOrder::Part*> rows;
    for (const RefineryOrder::Part& p : o.parts) rows.push_back(&p);
    std::stable_sort(rows.begin(), rows.end(),
                     [](const RefineryOrder::Part* a, const RefineryOrder::Part* c) { return a->quality > c->quality; });
    const bool big = done && rows.size() == 1;   // the panel's one value
    for (size_t r = 0; r < rows.size(); r++) {
        const RefineryOrder::Part& p = *rows[r];
        const float base = b + (float)r * scaleF(ORDER_ROW);
        const std::wstring name = shortName(p.material);
        drawOreDot(g, p.material, card.X + scaleF(ORDER_NAME - 10), base - scaleF(4), scaleF(4));
        K::text(g, px, card.X + scaleF(ORDER_NAME), base, name, K::Style::Body);
        drawQualityBadge(g, p.quality, qualityX, base);
        std::wstringstream scu;
        scu << std::fixed << std::setprecision(2) << (p.yield / 100.0);
        K::keyValue(g, px, qualityX + scaleF(ORDER_SCU - ORDER_QUALITY), base, scu.str(), trimmed(tr(L" SCU")),
                    COL_TEXT, K::Align::Right, big ? K::Style::Key : K::Style::Number);
    }
    const float last = b + (float)((std::max)((size_t)1, rows.size()) - 1) * scaleF(ORDER_ROW);

    // Collected, and while it runs its calendar entry for the phone
    const float mid = last - scaleF(4.5f);
    const Gdiplus::RectF collected =
        K::button(g, px, xr, mid, tr(L"Collected"), {.w = scaleF(80), .hover = hoverRef_});
    refHits_.push_back({collected, 9, index});
    refNotes_.push_back({collected, {}});

    if (done) {
        if (!(o.completed > 0 && o.due >= o.completed)) {
            // since when only where the terminal said so: an order first read COMPLETED was done before anyone looked
            K::iconValue(g, px, x0, b, K::Icon::Check, fill(tr(L"since {0}"), {clockText(o.due)}), COL_GREEN,
                         K::Style::Small, &COL_GREEN);
        } else {
            const float to = K::iconValue(g, px, x0, b, K::Icon::Terminal, clockText(o.seen));
            timeNote(x0, to, b, tr(L"Read at terminal, ") + clockText(o.seen));
        }
        return;
    }

    const bool open = qrSide > 0;
    const Gdiplus::RectF calendar = K::iconButton(g, px, collected.X - scaleF(8), mid, K::Icon::Calendar,
                                                  {.menu = true, .on = open, .hover = hoverRef_});
    refHits_.push_back({calendar, 12, index});
    refNotes_.push_back({calendar, {tr(L"Calendar")}});

    float x = x0;
    for (const auto& [figure, unit] : refineryview::timeLeftParts(o.due - now)) {
        const std::wstring word = unit == refineryview::TimeUnit::Days    ? tr(L" d ")
                                  : unit == refineryview::TimeUnit::Hours ? tr(L" h ")
                                                                          : tr(L" min");
        x = K::keyValue(g, px, x, b, std::to_wstring(figure), trimmed(word)) + scaleF(7);
    }
    const float facts = last + scaleF(ORDER_FACTS);
    K::text(g, px, x0, rows.size() > 1 ? b + scaleF(ORDER_ROW) : facts, fill(tr(L"ready {0}"), {clockText(o.due)}),
            K::Style::Small, COL_TEXT_DIM);

    float at = card.X + scaleF(ORDER_FACTS_X);
    if (!o.method.empty()) at = K::iconValue(g, px, at, facts, K::Icon::Flask, toW(o.method)) + scaleF(16);
    if (o.cost >= 0) {
        at = K::iconValue(g, px, at, facts, K::Icon::Coin, figureText((float)o.cost) + tr(L" aUEC")) + scaleF(16);
    }
    if (o.placed > 0) {
        const float to = K::iconValue(g, px, at, facts, K::Icon::Clock, clockText(o.placed));
        timeNote(at, to, facts, tr(L"placed ") + clockText(o.placed));
    } else if (o.method.empty() && o.cost < 0) {
        const float to = K::iconValue(g, px, at, facts, K::Icon::Terminal, clockText(o.seen));
        timeNote(at, to, facts, tr(L"Read at terminal, ") + clockText(o.seen));
    }

    const double share = refineryview::runningFraction(o.placed, o.due, now);
    if (share >= 0) K::segBar(g, px, x0, facts + scaleF(13), xr - x0, share);

    if (open) {
        const float qy = std::round(card.Y + refineryOrderHeight(o, now) - scaleF(4));
        drawQrCode(g, refineryQr_, refineryQrSize_, std::round(x0), qy, qrModule, qrQuiet, scaleF(R_CONTROL));
        K::text(g, px, std::round(x0) + qrSide + scaleF(14), qy + qrSide / 2 + scaleF(4),
                tr(L"Scan with the phone's camera"), K::Style::Small, COL_TEXT_DIM);
    }
}

// A part's quality in its rarity's colour, on a chip tinted the same
void MinerGUI::drawQualityBadge(Gdiplus::Graphics& g, int quality, float x, float base) {
    const float px = scaleF(1.0f);
    const Gdiplus::Color colour = qualityColor(quality);
    fillRoundRect(g, Gdiplus::RectF(x, base - scaleF(12), scaleF(44), scaleF(16)), scaleF(8), tint(colour, 38));
    K::text(g, px, x + scaleF(22), base, fill(tr(L"Q {0}"), {std::to_wstring(quality)}), K::Style::Count, colour,
            K::Align::Centre);
}

// An ore's own colour as a dot, the one the other windows mark it with
void MinerGUI::drawOreDot(Gdiplus::Graphics& g, const std::string& material, float cx, float cy, float r) {
    Gdiplus::SolidBrush brush(getMineralColor(material.substr(0, material.find(" ("))));
    g.FillEllipse(&brush, cx - r, cy - r, 2 * r, 2 * r);
}

// The info mark of either view; gives back the square that shows its card
Gdiplus::RectF MinerGUI::drawRefineryInfo(Gdiplus::Graphics& g, float cx, float cy) {
    const Gdiplus::RectF square(cx - scaleF(8), cy - scaleF(8), scaleF(16), scaleF(16));
    K::infoMark(g, scaleF(1.0f), cx, cy, isHot(hoverRef_, square) ? COL_ACCENT : COL_TEXT_FAINT);
    return square;
}

// "Showing 3–9 · Scroll with mouse wheel" under a list that is longer than the page, ending at xr
void MinerGUI::drawRefineryShowing(Gdiplus::Graphics& g, int first, int shown, float xr, float base) {
    const std::wstring more = tr(L"Showing ") + std::to_wstring(first + 1) + L"\u2013" +
                              std::to_wstring(first + shown) + tr(L"  \u00B7  Scroll with mouse wheel");
    K::text(g, scaleF(1.0f), xr, base, more, K::Style::Small, COL_TEXT_FAINT, K::Align::Right);
}

// The card of whatever the pointer rests on, over everything: the last one noted wins, one without lines keeps
// the card under it away
void MinerGUI::paintRefineryNote(Gdiplus::Graphics& g, int cw, int ch) {
    const RefNote* under = nullptr;
    for (const RefNote& n : refNotes_) {
        if (isHot(hoverRef_, n.over)) under = &n;
    }
    if (!under || under->lines.empty()) return;
    const float px = scaleF(1.0f);
    float w = 0;
    for (const std::wstring& line : under->lines) w = (std::max)(w, K::textWidth(g, px, line, K::Style::Small));
    w += scaleF(24);
    const float h = scaleF(14) + (float)under->lines.size() * scaleF(16);
    const float x = (std::max)(scaleF(8), (std::min)((float)hoverRef_.x, (float)cw - scaleF(8) - w));
    float y = (float)hoverRef_.y + scaleF(18);
    if (y + h > (float)ch - scaleF(4)) y = (float)hoverRef_.y - h - scaleF(8);
    K::panel(g, px, x, y, w, h, COL_CARD_HI, K::boxInk());
    for (size_t i = 0; i < under->lines.size(); i++) {
        K::text(g, px, x + scaleF(12), y + scaleF(19) + (float)i * scaleF(16), under->lines[i], K::Style::Small);
    }
}

void MinerGUI::paintRefineryTo(HDC hdc) {
    if (refinery_) paintRefinery(hdc);
}

void MinerGUI::toggleRefinery() {
    if (!refinery_ && !createRefinery()) return;
    refineryVisible_ = !refineryVisible_;
    railRepaint();   // the rail shows it open or shut
    if (refineryVisible_) {
        refineryScroll_ = 0;
        refineryOrdersScroll_ = 0;
        refineryQrOrder_.clear();
        placeRefinery();
        if (!bringUpOverGame(refinery_)) ShowWindow(refinery_, headless_ ? SW_SHOWNOACTIVATE : SW_SHOW);
        InvalidateRect(refinery_, nullptr, TRUE);
    } else {
        refineryMethodOpen_ = false;
        ShowWindow(refinery_, SW_HIDE);
    }
}

// --screenshot only: a hold worth ranking
bool MinerGUI::typeAmountForShot(int material, const wchar_t* digits) {
    if (!refinery_) return false;
    for (const auto& hit : refHits_) {
        if (hit.kind != 6 || hit.value != material) continue;
        const LPARAM at = MAKELPARAM((int)(hit.rect.X + hit.rect.Width / 2),
                                     (int)(hit.rect.Y + hit.rect.Height / 2));
        SendMessageW(refinery_, WM_LBUTTONDOWN, 0, at);
        for (const wchar_t* p = digits; p && *p; p++) {
            SendMessageW(refinery_, WM_CHAR, (WPARAM)*p, 0);
        }
        return refineryTyping_ == material;
    }
    return false;
}

void MinerGUI::showRefineryOrdersForShot(bool on) {
    refineryOrdersView_ = on;
    refineryMethodOpen_ = false;
    if (refinery_) InvalidateRect(refinery_, nullptr, TRUE);
}

void MinerGUI::setRefineryCheapestForShot(bool on) {
    refineryCheapest_ = on;
    refineryScroll_ = 0;
    if (refinery_) InvalidateRect(refinery_, nullptr, TRUE);
}

bool MinerGUI::openRefineryCalendarForShot(int index) {
    if (!refinery_) return false;
    for (const auto& hit : refHits_) {
        if (hit.kind != 12 || hit.value != index) continue;
        SendMessageW(refinery_, WM_LBUTTONDOWN, 0,
                     MAKELPARAM((int)(hit.rect.X + hit.rect.Width / 2), (int)(hit.rect.Y + hit.rect.Height / 2)));
        // unfolded under this card, not some other
        return unfoldedOrder(refineryOrders_, refineryQrOrder_, (long long)std::time(nullptr)) == index;
    }
    return false;
}

void MinerGUI::pickForShot(bool withHold) {
    refineryPicked_.clear();
    refineryAmount_.assign(REFINERY_MATERIAL_COUNT, 0.0f);
    if (!withHold) {
        if (refinery_) InvalidateRect(refinery_, nullptr, TRUE);
        return;
    }
    const struct { const char* ore; float scu; } hold[] = {
        {"Titanium (Ore)", 12.0f}, {"Quartz (Raw)", 6.0f}, {"Quantainium (Raw)", 1.5f}};
    for (int m = 0; m < REFINERY_MATERIAL_COUNT; m++) {
        for (const auto& h : hold) {
            if (std::string(REFINERY_MATERIALS[m]) == h.ore) {
                refineryPicked_.push_back(m);
                refineryAmount_[m] = h.scu;
            }
        }
    }
    if (refinery_) InvalidateRect(refinery_, nullptr, TRUE);
}

void MinerGUI::pickOreForShot(const char* ore, float scu, const char* method) {
    refineryPicked_.clear();
    refineryAmount_.assign(REFINERY_MATERIAL_COUNT, 0.0f);
    for (int m = 0; m < REFINERY_MATERIAL_COUNT; m++) {
        if (ore && std::string(REFINERY_MATERIALS[m]) == ore) {
            refineryPicked_.push_back(m);
            refineryAmount_[m] = scu;
        }
    }
    for (int k = 0; k < REFINING_METHOD_COUNT && method; k++) {
        if (std::string(REFINING_METHODS[k].name) == method) refineryMethod_ = k;
    }
    if (refinery_) InvalidateRect(refinery_, nullptr, TRUE);
}

LRESULT MinerGUI::handleRefineryMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    static const char* const SYSTEM_KEYS[4] = {"ALL", "STANTON", "PYRO", "NYX"};
    switch (uMsg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            paintRefinery(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_MOUSEMOVE:
            trackHover(hwnd, hoverRef_, lParam);
            return 0;
        case WM_MOUSELEAVE:
            clearHover(hwnd, hoverRef_);
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_MOUSEWHEEL: {
            // The wheel walks the list in view, the stations or the work
            // orders, where there are more than the window has room for (the
            // painting keeps it in range). Not under the dropped method list.
            if (refineryMethodOpen_) return 0;
            // The page first, where the window is shorter than it
            if (scrollPage(hwnd, GET_WHEEL_DELTA_WPARAM(wParam))) return 0;
            const int notches = GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA;
            int& first = refineryOrdersView_ ? refineryOrdersScroll_ : refineryScroll_;
            first = (std::max)(0, first - notches);
            InvalidateRect(hwnd, nullptr, TRUE);
            return 0;
        }
        case WM_LBUTTONDOWN: {
            const float px = (float)(short)LOWORD(lParam);
            const float py = (float)(short)HIWORD(lParam);
            if (refineryMethodOpen_) {
                // The dropped list takes the click, whatever lies under it:
                // an entry picks, anywhere else - the field included - only
                // closes the list
                for (const auto& hit : refHits_) {
                    if (hit.kind == 7 && hit.rect.Contains(px, py)) refineryMethod_ = hit.value;
                }
                refineryMethodOpen_ = false;
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            for (const auto& hit : refHits_) {
                if (!hit.rect.Contains(px, py)) continue;
                // Anything but the field being typed in ends the typing first,
                // so a click never both commits and does something else with
                // a figure that is only half entered
                if (hit.kind != 6 || hit.value != refineryTyping_) refineryTypeCommit();
                // What is ticked, or which system, ranks the stations anew:
                // the list starts again at its best
                if (hit.kind == 0 || hit.kind == 1 || hit.kind == 2 || hit.kind == 11) refineryScroll_ = 0;
                if (hit.kind == 6) {
                    refineryTypeStart(hit.value);
                } else if (hit.kind == 0) {
                    // Ticking one starts it at a single SCU; the steppers
                    // beside it take it from there
                    auto at = std::find(refineryPicked_.begin(), refineryPicked_.end(), hit.value);
                    if (at != refineryPicked_.end()) {
                        refineryPicked_.erase(at);
                        if (hit.value < (int)refineryAmount_.size()) refineryAmount_[hit.value] = 0.0f;
                    } else {
                        if (refineryAmount_.empty()) refineryAmount_.assign(REFINERY_MATERIAL_COUNT, 0.0f);
                        refineryPicked_.push_back(hit.value);
                        refineryAmount_[hit.value] = 1.0f;
                    }
                } else if (hit.kind == 1) {
                    refinerySystem_ = SYSTEM_KEYS[hit.value];
                    refineryOrdersView_ = false;
                } else if (hit.kind == 8) {
                    refineryOrdersView_ = true;
                    refineryMethodOpen_ = false;
                    refineryOrdersScroll_ = 0;
                    // the minutes count down while the view is up
                    SetTimer(hwnd, REFINERY_TICK, 20000, nullptr);
                } else if (hit.kind == 9) {
                    if (hit.value >= 0 && hit.value < (int)refineryOrders_.size() && onRefineryOrderDone_) {
                        const RefineryOrder done = refineryOrders_[hit.value];
                        onRefineryOrderDone_(done);
                    }
                } else if (hit.kind == 12) {
                    // a running order's calendar code, unfolded or folded
                    // again; unfolding one folds any other
                    if (hit.value >= 0 && hit.value < (int)refineryOrders_.size()) {
                        const std::string key = refineryOrderKey(refineryOrders_[hit.value]);
                        refineryQrOrder_ = (refineryQrOrder_ == key) ? std::string() : key;
                        refineryQrReveal_ = !refineryQrOrder_.empty();
                    }
                } else if (hit.kind == 2) {
                    refineryPicked_.clear();
                    refineryAmount_.assign(REFINERY_MATERIAL_COUNT, 0.0f);
                } else if (hit.kind == 3) {
                    refineryMethodOpen_ = true;
                } else if (hit.kind == 4 || hit.kind == 5) {
                    refineryStep(hit.value, hit.kind == 5 ? 1.0f : -1.0f);
                } else if (hit.kind == 10) {
                    refineryShareOn_ = !refineryShareOn_;
                    if (onRefineryShare_) onRefineryShare_(refineryShareOn_);
                } else if (hit.kind == 11) {
                    refineryCheapest_ = (hit.value == 1);
                }
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            break;
        }
        case WM_TIMER:
            if (wParam == REFINERY_TICK) {
                if (refineryOrdersView_ && refineryVisible_) InvalidateRect(hwnd, nullptr, FALSE);
                else KillTimer(hwnd, REFINERY_TICK);
                return 0;
            }
            break;
        case WM_CHAR: {
            if (refineryTyping_ < 0) return 0;
            const wchar_t c = (wchar_t)wParam;
            if (c == VK_BACK) {
                if (!refineryTypeBuf_.empty()) refineryTypeBuf_.pop_back();
            } else if (c == L'.' || c == L',') {
                // One separator only, and a comma is what a German keyboard
                // puts under the right hand - both mean the same thing here
                if (refineryTypeBuf_.find(L'.') == std::wstring::npos) {
                    if (refineryTypeBuf_.empty()) refineryTypeBuf_ += L'0';
                    refineryTypeBuf_ += L'.';
                }
            } else if (c >= L'0' && c <= L'9') {
                if (refineryTypeBuf_.size() < 6) refineryTypeBuf_ += c;
            } else {
                return 0;
            }
            InvalidateRect(hwnd, nullptr, TRUE);
            return 0;
        }
        case WM_KEYDOWN:
            if (refineryTyping_ >= 0) {
                // While a figure is being typed it has the keys: Enter keeps
                // it, Esc lets it go, no other key reaches the window
                if (wParam == VK_RETURN) {
                    refineryTypeCommit();
                } else if (wParam == VK_ESCAPE) {
                    refineryTypeCancel();
                } else {
                    return 0;
                }
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            if (refineryMethodOpen_) {
                // The dropped list: the arrows walk it, Enter and Esc close
                // it, and no other key reaches the window meanwhile
                if (wParam == VK_DOWN) refineryMethod_ = (refineryMethod_ + 1) % REFINING_METHOD_COUNT;
                else if (wParam == VK_UP) refineryMethod_ = (refineryMethod_ + REFINING_METHOD_COUNT - 1) % REFINING_METHOD_COUNT;
                else if (wParam == VK_RETURN || wParam == VK_ESCAPE) refineryMethodOpen_ = false;
                else return 0;
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            switch (wParam) {
                case VK_ESCAPE:
                    // Esc drops the ticks first and only then the window: a
                    // hold picked out by hand is not worth losing to a stray key
                    if (!refineryPicked_.empty()) {
                        refineryPicked_.clear();
                        refineryScroll_ = 0;
                        InvalidateRect(hwnd, nullptr, TRUE);
                        return 0;
                    }
                    toggleRefinery();
                    return 0;
                case 'O':
                    toggleOverlayMode();
                    return 0;
                case VK_F1:
                    showKeys(!keysOpen_);
                    if (hwnd_) SetForegroundWindow(hwnd_);
                    return 0;
                default:
                    break;
            }
            break;
        case WM_KILLFOCUS:
            // The focus gone elsewhere: a list left hanging would take the
            // next click meant for something else
            if (refineryMethodOpen_) {
                refineryMethodOpen_ = false;
                InvalidateRect(hwnd, nullptr, TRUE);
            }
            break;
        case WM_CLOSE:
            refineryVisible_ = false;
            railRepaint();
            refineryMethodOpen_ = false;
            ShowWindow(hwnd, SW_HIDE);
            return 0;
    }
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

// The method: a dropdown with the game's own rating under it and the three factors - what decides the choice - and
// the info mark with what the old footer said
void MinerGUI::paintRefineryMethod(Gdiplus::Graphics& g, int cw) {
    const float px = scaleF(1.0f);
    const float M = (float)scale(MARGIN);
    const float wide = (float)cw - 2 * M;
    K::panel(g, px, M, scaleF(96), wide, scaleF(50));
    const K::Head head = K::panelHead(g, px, M, scaleF(95), wide, K::Icon::Flask, tr(L"METHOD"), {.rule = false});
    const float mid = scaleF(112);
    const float fieldX = (std::max)(scaleF(119), head.room.X + scaleF(8));
    float fieldW = scaleF(170);
    for (int i = 0; i < REFINING_METHOD_COUNT; i++) {
        fieldW = (std::max)(fieldW,
                            K::textWidth(g, px, toW(REFINING_METHODS[i].name), K::Style::Body) + scaleF(38));
    }
    const RefiningMethod& m = REFINING_METHODS[refineryMethod_];
    refineryMethodField_ = K::dropdown(g, px, fieldX, mid, toW(m.name),
                                       {.w = fieldW, .open = refineryMethodOpen_, .hover = hoverRef_});
    refHits_.push_back({refineryMethodField_, 3, 0});
    K::text(g, px, fieldX + scaleF(12), scaleF(137), toW(m.rating), K::Style::Small, COL_TEXT_DIM);

    float right = (float)cw - M - scaleF(32);
    const struct { const wchar_t* key; float value; } factors[] = {
        {tr(L"   Cost \u00D7"), m.cost}, {tr(L"   Time \u00D7"), m.time}, {tr(L"Yield \u00D7"), m.yield}};
    for (const auto& f : factors) {
        std::wstringstream value;
        value << L"\u00D7" << std::fixed << std::setprecision(2) << f.value;
        const std::wstring key = f.key;
        right = K::text(g, px, right, K::wordBase(mid, px), value.str(), K::Style::Value, COL_TEXT, K::Align::Right);
        right = K::text(g, px, right - scaleF(4), K::wordBase(mid, px), trimmed(key.substr(0, key.find(L'\u00D7'))),
                        K::Style::Small, COL_TEXT_FAINT, K::Align::Right) - scaleF(10);
    }
    refNotes_.push_back({drawRefineryInfo(g, (float)cw - M - scaleF(15), mid),
                         {tr(L"Tick the cargo, set the amount, select a method"),
                          tr(L"Yields verified against a real work order"),
                          tr(L"Cost and time measured for aluminium, other ores scaled"), tr(L"Game data 5.0")}});
}

// The hold: every material with its tick box, and either what the best station in view pays for it or, once it
// is in the hold, how much of it there is
void MinerGUI::paintRefineryCargo(Gdiplus::Graphics& g, int ch) {
    const float px = scaleF(1.0f);
    const float x = (float)scale(MARGIN), w = scaleF(CARGO_W), top = scaleF(LIST_TOP);
    const float right = x + w - scaleF(14);
    K::panel(g, px, x, top, w, (float)ch - scaleF(4) - top);
    K::panelHead(g, px, x, top, w, K::Icon::Cube, tr(L"CARGO"));
    if (!refineryPicked_.empty()) {
        refHits_.push_back({K::button(g, px, x + w - scaleF(10), top + scaleF(16), tr(L"Clear"), {.hover = hoverRef_}),
                            2, 0});
    }
    K::columnLabels(g, px, top + scaleF(30),
                    {{x + scaleF(48), tr(L"Material")}, {right, tr(L"Best"), K::Align::Right}});

    float y = top + scaleF(LIST_ROWS);
    const float rowH = scaleF(21);
    for (int m = 0; m < REFINERY_MATERIAL_COUNT; m++, y += rowH) {
        const bool on = refineryPicked(m);
        const Gdiplus::RectF row(x, y, w, rowH);
        const bool hot = isHot(hoverRef_, row);
        if (on) K::rowGround(g, px, x, y, w, rowH);
        else if (hot) K::rowGround(g, px, x, y, w, rowH, K::RowKind::Hovered);
        if (m > 0 && !on) K::rowRule(g, px, x, y, w);
        K::checkbox(g, px, x + scaleF(12), y + scaleF(5), on, COL_ACCENT, {.hover = hot});
        const std::wstring name = toW(REFINERY_MATERIALS[m]);
        drawOreDot(g, REFINERY_MATERIALS[m], x + scaleF(37), y + scaleF(11), scaleF(3));
        K::text(g, px, x + scaleF(48), y + scaleF(15), name, K::Style::Body);
        if (on) {
            paintRefineryAmount(g, m, right + scaleF(4), y, rowH);
        } else {
            int best = REFINERY_NONE;
            for (int s = 0; s < REFINERY_COUNT; s++) {
                if (refinerySystem_ != "ALL" && _stricmp(REFINERIES[s].system, refinerySystem_.c_str()) != 0) continue;
                const int v = refineryYield(s, m);
                if (v == REFINERY_NONE) continue;
                if (best == REFINERY_NONE || v > best) best = v;
            }
            K::text(g, px, right, y + scaleF(15), best == REFINERY_NONE ? L"\u2014" : signedText(best),
                    K::Style::Value, best == REFINERY_NONE ? COL_TEXT_FAINT : COL_TEXT_DIM, K::Align::Right);
        }
        refHits_.push_back({row, 0, m});
    }
}

// How much of a material is in the hold: two steppers with the figure between them - no typing needed with one
// hand on the stick - and the figure takes digits when clicked
void MinerGUI::paintRefineryAmount(Gdiplus::Graphics& g, int m, float xr, float y, float rowH) {
    const float px = scaleF(1.0f);
    const float amount = refineryAmountOf(m);
    const bool typing = (refineryTyping_ == m);
    std::wstringstream amt;
    amt << std::fixed << std::setprecision(amount < 10.0f ? 2 : 1) << amount;
    // from 100 SCU on the figure leaves no room for its unit
    const std::wstring unit = typing || amount >= 100.0f ? L"" : trimmed(tr(L" SCU"));
    const K::StepperPlaces s =
        K::stepper(g, px, xr, y + scaleF(11), typing ? L"" : amt.str(), unit, hoverRef_);
    for (const bool plus : {false, true}) {
        const Gdiplus::RectF& disc = plus ? s.more : s.less;
        refHits_.push_back({Gdiplus::RectF(disc.X, y, disc.Width, rowH), plus ? 5 : 4, m});
    }
    const Gdiplus::RectF well(s.value.X, s.value.Y, s.value.Width, s.value.Height);
    if (typing) {
        // What has been typed so far, with a caret, and no unit - the field is plainly in another state
        fillRoundRect(g, well, well.Height / 2, COL_BG);
        strokeRoundRect(g, well, well.Height / 2, tint(COL_ACCENT, 200));
        K::text(g, px, well.X + well.Width / 2, y + scaleF(15), refineryTypeBuf_ + L"_", K::Style::Value,
                COL_ACCENT, K::Align::Centre);
    } else if (isHot(hoverRef_, well)) {
        strokeRoundRect(g, well, well.Height / 2, tint(COL_TEXT, 40));
    }
    refHits_.push_back({Gdiplus::RectF(s.value.X, y, s.value.Width, rowH), 6, m});
}

// The stations, best first: the answer to what is ticked on the left
void MinerGUI::paintRefineryStations(Gdiplus::Graphics& g, int cw, int ch) {
    const float px = scaleF(1.0f);
    const float M = (float)scale(MARGIN);
    const float x = M + scaleF(CARGO_W) + scaleF(12), w = (float)cw - M - x, top = scaleF(LIST_TOP);
    const float left = x + scaleF(14), right = x + w - scaleF(14);
    const bool cargo = !refineryPicked_.empty(), all = refinerySystem_ == "ALL";

    // The whole hold put through one station with the chosen method: what comes out, what it costs and how long it
    // stands there.
    struct Row {
        int station;
        float yieldScu, cost, seconds;
        bool complete;        // every factor known, nothing assumed
        int level;            // its workload's surcharge step (RefineryShare); -1 never read
        long long observed;   // when that was read
    };
    std::vector<Row> rows;
    for (int s = 0; s < REFINERY_COUNT; s++) {
        if (!all && _stricmp(REFINERIES[s].system, refinerySystem_.c_str()) != 0) continue;
        Row row{s, 0.0f, 0.0f, 0.0f, true, -1, 0};
        for (int m : refineryPicked_) {
            const float cscu = refineryAmountOf(m) * CSCU_PER_SCU;
            const RefiningResult r = refine(cscu, s, m, refineryMethod_);
            row.yieldScu += r.yield / CSCU_PER_SCU;
            row.cost += r.cost;
            // A work order runs its materials one after another
            row.seconds += r.seconds;
            if (!r.complete) row.complete = false;
        }
        const auto seen = refineryWorkloads_.find(REFINERIES[s].name);
        if (seen != refineryWorkloads_.end()) {
            row.level = RefineryShare::surchargeLevel(seen->second.capacity, seen->second.workload);
            row.observed = seen->second.observed;
        }
        rows.push_back(row);
    }
    if (refineryCheapest_) {
        // By price: the lowest surcharge first, by the workload as last seen; then the fewest aUEC per SCU refined,
        // or with nothing ticked the newest reading. Never read comes last.
        auto rank = [](const Row& r) {
            RefineryShare::PriceRank p;
            p.level = r.level;
            p.perScu = r.yieldScu > 0.0f ? (double)r.cost / r.yieldScu : 1e12;
            p.observed = r.observed;
            return p;
        };
        std::stable_sort(rows.begin(), rows.end(), [&](const Row& a, const Row& b) {
            return RefineryShare::cheaperFirst(rank(a), rank(b), cargo);
        });
    } else if (cargo) {
        // By yield, the most refined first. With nothing in the hold there is nothing to rank by, so the order the
        // data comes in stands - by system, then by name.
        std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
            if (std::abs(a.yieldScu - b.yieldScu) > 0.0005f) return a.yieldScu > b.yieldScu;
            return a.cost < b.cost;   // same yield, cheaper wins
        });
    }

    K::panel(g, px, x, top, w, (float)ch - scaleF(4) - top);
    const K::Head head =
        K::panelHead(g, px, x, top, w, K::Icon::Pin, cargo ? tr(L"CARGO RESULT") : tr(L"STATION YIELDS"));
    // At the head's right the order, by yield or by price, and before it how many stations there are
    const K::SegmentPlaces order =
        K::segmented(g, px, x + w - scaleF(10), top + scaleF(16), {tr(L"Best yield"), tr(L"Cheapest")},
                     {.on = {refineryCheapest_ ? 1 : 0}, .align = K::Align::Right, .hover = hoverRef_});
    for (size_t k = 0; k < order.segments.size(); k++) refHits_.push_back({order.segments[k], 11, (int)k});
    const std::wstring scope = std::to_wstring((int)rows.size()) + tr(L" stations");
    if (order.box.X - scaleF(10) - K::textWidth(g, px, scope, K::Style::Count) >= head.room.X) {
        K::text(g, px, order.box.X - scaleF(10), top + scaleF(21), scope, K::Style::Count, COL_TEXT_DIM,
                K::Align::Right);
    }
    const float yieldLabel = K::textWidth(g, px, K::caps(tr(L"Yield")), K::Style::Label);
    const float systemRight =
        cargo ? refineryview::systemColumnRight(right, yieldLabel, scaleF(44), scaleF(12)) : right;
    std::vector<K::Column> columns = {{left, tr(L"Station")}};
    if (all) columns.push_back({systemRight, tr(L"System"), K::Align::Right});
    if (cargo) columns.push_back({right, tr(L"Yield"), K::Align::Right});
    K::columnLabels(g, px, top + scaleF(30), columns);

    float ry = top + scaleF(LIST_ROWS);
    const float srowH = scaleF(33);
    const int fit = refineryview::stationRowsFit((float)ch, ry, srowH, scaleF(LIST_FOOT));
    // More stations than there is room for and the wheel walks them; the line under the last row says so
    refineryScroll_ = std::clamp(refineryScroll_, 0, (std::max)(0, (int)rows.size() - fit));
    const int first = refineryScroll_;
    const int shown = (std::min)(fit, (int)rows.size() - first);

    // What the station does to the hold in per cent - the figure players know from the refinery's table. For one
    // material its modifier, and a dash where the station lists none; for several, what the station makes of them
    // together. Coloured from the best of all twenty stations for the hold to the worst, alike in every tab.
    std::vector<std::pair<int, float>> hold;
    for (int m : refineryPicked_) hold.push_back({m, refineryAmountOf(m)});
    auto percentAt = [&](int s) -> std::optional<int> {
        if (refineryPicked_.size() == 1) {
            const int v = refineryYield(s, refineryPicked_[0]);
            return v == REFINERY_NONE ? 0 : v;
        }
        return RefineryShare::holdPercent(s, hold, refineryMethod_);
    };
    std::optional<int> bestPercent, worstPercent;
    for (int s = 0; s < REFINERY_COUNT && cargo; s++) {
        if (const std::optional<int> p = percentAt(s)) {
            bestPercent = bestPercent ? (std::max)(*bestPercent, *p) : *p;
            worstPercent = worstPercent ? (std::min)(*worstPercent, *p) : *p;
        }
    }

    for (int i = first; i < first + shown; i++, ry += srowH) {
        const Row& row = rows[i];
        const Refinery& st = REFINERIES[row.station];
        const float b1 = ry + scaleF(15), b2 = ry + scaleF(29);
        // The station the hold does best at is the answer the window is for. By price, the cheapest is the answer
        // even with nothing ticked, once its workload is known.
        const bool winner = (i == 0 && (cargo || (refineryCheapest_ && row.level >= 0)));
        if (winner) K::rowGround(g, px, x, ry, w, srowH);
        else if (isHot(hoverRef_, Gdiplus::RectF(x, ry, w, srowH)))
            K::rowGround(g, px, x, ry, w, srowH, K::RowKind::Hovered);
        else if (i > first) K::rowRule(g, px, x, ry, w);

        // line 1: the name, its workload, and at the right the yield or the system
        float free = right;   // where line 1's right-hand part begins
        if (cargo) {
            std::wstringstream out;
            out << std::fixed << std::setprecision(row.yieldScu < 10.0f ? 2 : 1) << row.yieldScu;
            free = K::keyValue(g, px, right, b1, out.str(), trimmed(tr(L" SCU")), i == 0 ? COL_ACCENT : COL_TEXT,
                               K::Align::Right, K::Style::Number);
        } else if (all) {
            free = K::text(g, px, right, b1, toW(st.system), K::Style::Small, COL_TEXT_FAINT, K::Align::Right);
        }
        const float named = K::text(g, px, left, b1, toW(st.name), K::Style::Strong);
        const auto seen = refineryWorkloads_.find(st.name);
        if (seen != refineryWorkloads_.end() && (seen->second.capacity >= 0 || seen->second.workload >= 0)) {
            drawWorkloadRun(g, named + scaleF(10), b1, free - scaleF(8), seen->second, row.level);
        }

        // line 2: what the ticked materials come to here, or - with nothing ticked - what the station is known for
        if (!cargo) {
            drawRefineryBestOres(g, row.station, left, b2, right);
            continue;
        }
        const std::optional<int> pct = percentAt(row.station);
        float systemLeft = systemRight;
        if (all) {
            systemLeft = K::text(g, px, systemRight, b2, toW(st.system), K::Style::Small, COL_TEXT_FAINT,
                                 K::Align::Right);
        }
        if (pct) {
            const bool listed = refineryPicked_.size() != 1 ||
                                refineryYield(row.station, refineryPicked_[0]) != REFINERY_NONE;
            K::text(g, px, right, b2, listed ? signedText(*pct) + L" %" : std::wstring(L"\u2014"), K::Style::Count,
                    stepColour(RefineryShare::yieldStep(*pct, *bestPercent, *worstPercent)), K::Align::Right);
        }
        // The bill is the work order's before the surcharge a busy refinery adds
        float at = K::iconValue(g, px, left, b2, K::Icon::Coin,
                                figureText(row.cost) + tr(L" aUEC") + (row.level >= 1 ? tr(L" + surcharge") : L""));
        at = K::iconValue(g, px, at + scaleF(16), b2, K::Icon::Clock, durationText(row.seconds));
        // Eight of the twenty refineries have a published yield and nothing else. Saying so beats printing a cost
        // that was assumed to be average.
        const std::wstring only = tr(L"Yield only");
        if (!row.complete && at + scaleF(16) + K::textWidth(g, px, only, K::Style::Small) <= systemLeft - scaleF(4)) {
            K::text(g, px, at + scaleF(16), b2, only, K::Style::Small, COL_TEXT_FAINT);
        }
    }
    if ((int)rows.size() > fit) drawRefineryShowing(g, first, shown, right, ry + scaleF(18));
}

// The three materials a station pays most for, those that fit the line
void MinerGUI::drawRefineryBestOres(Gdiplus::Graphics& g, int station, float x, float base, float right) {
    const float px = scaleF(1.0f);
    std::vector<std::pair<int, int>> best;   // value, material
    for (int m = 0; m < REFINERY_MATERIAL_COUNT; m++) {
        const int v = refineryYield(station, m);
        if (v != REFINERY_NONE && v > 0) best.push_back({v, m});
    }
    std::sort(best.begin(), best.end(),
              [](const std::pair<int, int>& a, const std::pair<int, int>& b) { return a.first > b.first; });
    if (best.empty()) {
        K::text(g, px, x, base, tr(L"No station above base yield"), K::Style::Small, COL_TEXT_DIM);
        return;
    }
    for (size_t k = 0; k < best.size() && k < 3; k++) {
        const std::wstring name = shortName(REFINERY_MATERIALS[best[k].second]);
        const std::wstring bonus = signedText(best[k].first);
        if (x + scaleF(14) + K::textWidth(g, px, name, K::Style::Small) +
                K::textWidth(g, px, bonus, K::Style::Count) > right) {
            break;
        }
        drawOreDot(g, REFINERY_MATERIALS[best[k].second], x + scaleF(3), base - scaleF(4), scaleF(3));
        x = K::text(g, px, x + scaleF(10), base, name, K::Style::Small, COL_TEXT_DIM);
        x = K::text(g, px, x + scaleF(4), base, bonus, K::Style::Count, COL_TEXT) + scaleF(14);
    }
}

// A station's workload as last seen, beside its name: the state's light in its step's colour however old the
// reading, the capacity and the age. Where the line is too narrow the capacity goes first, then the age: the
// surcharge goes by the level, not by the figure.
void MinerGUI::drawWorkloadRun(Gdiplus::Graphics& g, float x, float base, float right, const RefineryWorkload& w,
                               int step) {
    const float px = scaleF(1.0f);
    const long long age = (std::max)(0LL, (long long)std::time(nullptr) - w.observed);
    const std::wstring when = age < 60      ? std::wstring(tr(L"Just now"))
                              : age < 3600  ? fill(tr(L"{0} min ago"), {std::to_wstring(age / 60)})
                              : age < 86400 ? fill(tr(L"{0} h ago"), {std::to_wstring(age / 3600)})
                                            : fill(tr(L"{0} d ago"), {std::to_wstring(age / 86400)});
    const std::wstring level = w.workload >= 0 ? shownW(refineryWorkloadName(w.workload)) : L"";
    std::wstring capacity = w.capacity >= 0 ? std::to_wstring(w.capacity) + L" %" : L"";
    // the light and its word, or the dot with the figure where no word was read
    const float light = level.empty() ? scaleF(13) : K::stateLightWidth(g, px, level);
    auto widthWith = [&](const std::wstring& figure, bool aged) {
        float wide = light;
        if (!figure.empty()) wide += (level.empty() ? 0.0f : scaleF(6)) + K::textWidth(g, px, figure, K::Style::Count);
        if (aged) wide += scaleF(8) + K::textWidth(g, px, when, K::Style::Small);
        return wide;
    };
    bool aged = true;
    if (!level.empty() && x + widthWith(capacity, true) > right) capacity.clear();
    if (x + widthWith(capacity, aged) > right) aged = false;
    if (x + widthWith(capacity, aged) > right) return;

    const Gdiplus::Color tone = stepColour(step);
    float at = x;
    if (level.empty()) {
        Gdiplus::SolidBrush dot(tone);
        g.FillEllipse(&dot, at, base - scaleF(8), scaleF(8), scaleF(8));
        at = K::text(g, px, at + light, base, capacity, K::Style::Count, tone);
    } else {
        at = K::stateLight(g, px, at, base, level, tone, K::Align::Left);
        if (!capacity.empty()) at = K::text(g, px, at + scaleF(6), base, capacity, K::Style::Count, tone);
    }
    if (aged) {
        K::text(g, px, at + scaleF(8), base, when, K::Style::Small,
                age > 2 * 3600 ? COL_TEXT_FAINT : COL_TEXT_DIM);
    }
}

// The method list, down over everything else: name, the game's rating and the three factors per entry, the chosen
// one marked. Its hits go in last, and the click handler looks at them first for as long as the list is down.
void MinerGUI::paintRefineryMethodList(Gdiplus::Graphics& lg, Gdiplus::Bitmap& page, int cw, int ch) {
    Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font rowFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font numFont(&numeralFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM), faintBrush(COL_TEXT_FAINT), accentBrush(COL_ACCENT);
    // One line, vertically centred in its box, cut with an ellipsis
    Gdiplus::StringFormat leftMid;
    leftMid.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    leftMid.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    leftMid.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    Gdiplus::StringFormat rightMid;
    rightMid.SetAlignment(Gdiplus::StringAlignmentFar);
    rightMid.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    rightMid.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

    const float M = (float)scale(MARGIN);
    const float x = M + scaleF(56), rowH = scaleF(26), pad = scaleF(6);
    const Gdiplus::RectF list(x, refineryMethodField_.GetBottom() + scaleF(6), (float)cw - M - x,
                              REFINING_METHOD_COUNT * rowH + 2 * pad);
    glassPane(lg, list, scaleF(R_CARD), scaleF(12), frostBrush(frostOf(frostRef_, page, cw, ch)));
    for (int i = 0; i < REFINING_METHOD_COUNT; i++) {
        const RefiningMethod& m = REFINING_METHODS[i];
        const Gdiplus::RectF row(list.X + pad, list.Y + pad + i * rowH, list.Width - 2 * pad, rowH);
        const bool on = (refineryMethod_ == i);
        if (isHot(hoverRef_, row)) fillRoundRect(lg, row, scaleF(R_CONTROL), COL_HOVER);
        if (on) selectionFrame(lg, row, scaleF(R_CONTROL));
        Gdiplus::RectF nameRect(row.X + scaleF(14), row.Y, scaleF(158), rowH);
        lg.DrawString(toW(m.name).c_str(), -1, &rowFont, nameRect, &leftMid, on ? &accentBrush : &dimBrush);
        // the rating as far as the factors leave room for it, at least as far as it always went
        std::wstringstream fac;   // "yield x1.00   time x12.00   cost x1.00"
        fac << std::fixed << std::setprecision(2) << tr(L"Yield \u00D7") << m.yield << tr(L"   Time \u00D7") << m.time
            << tr(L"   Cost \u00D7") << m.cost;
        const std::wstring facText = fac.str();
        const float rateX = row.X + scaleF(172);
        const float rateW = (std::max)(scaleF(252), row.GetRight() - scaleF(10) - lineWidth(lg, facText, numFont) -
                                                        scaleF(10) - rateX);
        Gdiplus::RectF rateRect(rateX, row.Y, rateW, rowH);
        lg.DrawString(toW(m.rating).c_str(), -1, &subFont, rateRect, &leftMid, &faintBrush);
        Gdiplus::RectF facRect(row.X, row.Y, row.Width - scaleF(10), rowH);
        lg.DrawString(facText.c_str(), -1, &numFont, facRect, &rightMid, on ? &dimBrush : &faintBrush);
        refHits_.push_back({row, 7, i});
    }
}

void MinerGUI::paintRefinery(HDC hdc) {
    const PageView paged = pageView(refinery_);
    const int cw = paged.width, ch = paged.pageH;

    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBitmap = CreateCompatibleBitmap(hdc, cw, ch);
    HBITMAP oldBitmap = (HBITMAP)SelectObject(memDC, memBitmap);
    {
        // While the method list is down the page is drawn into a picture
        // rather than onto the window. Once the page is done the picture is
        // put down on the window, its blurred copy taken for the list's glass
        // to show, and the list drawn onto the window over it. (The picture's
        // painter is given up first: nothing reads a picture that is still
        // being painted on.)
        Gdiplus::Graphics window(memDC);
        std::unique_ptr<Gdiplus::Bitmap> page;
        std::unique_ptr<Gdiplus::Graphics> onPage;
        if (!refineryMethodOpen_) frostRef_.clear();   // no glass up: its blur is not kept
        if (refineryMethodOpen_) {
            page = std::make_unique<Gdiplus::Bitmap>((std::max)(1, cw), (std::max)(1, ch), PixelFormat32bppPARGB);
            onPage = std::make_unique<Gdiplus::Graphics>(page.get());
        }
        prepareGraphics(window);
        Gdiplus::Graphics& g = onPage ? *onPage : window;
        if (onPage) prepareGraphics(g);
        Gdiplus::SolidBrush bgBrush(COL_BG);
        g.FillRectangle(&bgBrush, 0, 0, cw, ch);
        refHits_.clear();
        refNotes_.clear();
        // While the method list is down nothing under it lights up: the
        // hover point is kept back for the list alone, drawn at the end
        const POINT hover = hoverRef_;
        if (refineryMethodOpen_) hoverRef_ = {-1, -1};

        Gdiplus::Font markFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font tabFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
        Gdiplus::SolidBrush textBrush(COL_TEXT);
        Gdiplus::SolidBrush accentBrush(COL_ACCENT);
        Gdiplus::StringFormat centred;
        centred.SetAlignment(Gdiplus::StringAlignmentCenter);
        centred.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        // One line, vertically centred in its box, cut with an ellipsis
        Gdiplus::StringFormat leftMid;
        leftMid.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        leftMid.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        leftMid.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);

        const float M = (float)scale(MARGIN);
        g.FillRectangle(&accentBrush, M, (float)scale(18), scaleF(8), scaleF(8));
        g.DrawString(tr(L"Refinery"), -1, &markFont, Gdiplus::PointF(M + scaleF(14), (float)scale(8)), &textBrush);
        // The box that shares the refineries' workloads with other players
        // (RefineryShare), drawn as the Blueprints window draws its box: a
        // quiet button carrying its tick. Only where the build can share.
        float subRight = (float)cw - M;
        if (refineryShareAvailable_) {
            const wchar_t* label = tr(L"Share refinery workloads");
            Gdiplus::RectF w;
            g.MeasureString(label, -1, &buttonFont, Gdiplus::PointF(0, 0), &w);
            const float boxS = scaleF(11), pad = scaleF(10);
            const float bw = pad + boxS + scaleF(7) + w.Width + pad;
            const Gdiplus::RectF b((float)cw - M - bw, (float)scale(14), bw, scaleF(28));
            const bool hot = isHot(hoverRef_, b);
            drawButton(g, b, L"", buttonFont, ButtonKind::Secondary, hot, scaleF(R_CONTROL));
            const Gdiplus::RectF box(b.X + pad, b.Y + (b.Height - boxS) / 2.0f, boxS, boxS);
            if (refineryShareOn_) {
                fillRoundRect(g, box, scaleF(2), COL_ACCENT);
                Gdiplus::Pen tick(COL_ACCENT_INK, scaleF(1.8f));
                g.DrawLine(&tick, box.X + scaleF(2.5f), box.Y + scaleF(5.5f), box.X + scaleF(4.5f), box.Y + scaleF(8));
                g.DrawLine(&tick, box.X + scaleF(4.5f), box.Y + scaleF(8), box.X + scaleF(8.5f), box.Y + scaleF(3));
            } else {
                strokeRoundRect(g, box, scaleF(2), hot ? COL_TEXT_DIM : COL_TEXT_FAINT);
            }
            Gdiplus::SolidBrush ink(hot ? COL_TEXT : tint(COL_TEXT, 215));
            g.DrawString(label, -1, &buttonFont,
                         Gdiplus::RectF(box.GetRight() + scaleF(7), b.Y, w.Width + pad, b.Height), &leftMid, &ink);
            refHits_.push_back({b, 10, 0});
            subRight = b.X - scaleF(10);
        }
        // what the view shows: how the stations are sorted, or how many orders run and wait
        std::wstring subtitle = refineryCheapest_ ? tr(L"Stations sorted by price") : tr(L"Stations sorted by yield");
        if (refineryOrdersView_) {
            const int ready = refineryDoneCount(), running = (int)refineryOrders_.size() - ready;
            subtitle = running > 0 ? std::to_wstring(running) + tr(L" running") : L"";
            if (ready > 0) {
                subtitle += (subtitle.empty() ? L"" : L" \u00B7 ") + std::to_wstring(ready) + tr(L" ready");
            }
        }
        const float subX = M + scaleF(17);
        K::text(g, scaleF(1.0f), subX, scaleF(48),
                K::cut(g, scaleF(1.0f), subtitle, K::Style::Small, (std::max)(scaleF(40), subRight - subX)),
                K::Style::Small, COL_TEXT_DIM);

        // System tabs, the same words the Ore Finder uses
        const wchar_t* systems[4] = {tr(L"All"), L"Stanton", L"Pyro", L"Nyx"};
        const char* systemKeys[4] = {"ALL", "STANTON", "PYRO", "NYX"};
        float px = M;
        const float tabY = (float)scale(64), tabH = scaleF(24);
        hairline(g, M, tabY + tabH, (float)cw - M);
        for (int i = 0; i < 4; i++) {
            Gdiplus::RectF measured;
            g.MeasureString(systems[i], -1, &tabFont, Gdiplus::PointF(0, 0), &measured);
            const float tabW = measured.Width + scaleF(16);
            Gdiplus::RectF tab(px, tabY, tabW, tabH);
            const bool on = !refineryOrdersView_ && (refinerySystem_ == systemKeys[i]);
            Gdiplus::RectF words(tab.X, tab.Y - scaleF(2), tab.Width, tab.Height);
            g.DrawString(systems[i], -1, &tabFont, words, &centred,
                         (on || isHot(hoverRef_, tab)) ? &textBrush : &dimBrush);
            if (on) {
                fillRoundRect(g, Gdiplus::RectF(px + scaleF(8), tabY + tabH - scaleF(1.5f), tabW - scaleF(16), scaleF(2)),
                              scaleF(1), COL_ACCENT);
            }
            refHits_.push_back({tab, 1, i});
            px += tabW + scaleF(4);
        }
        // ...and at the row's other end the work orders the terminal showed,
        // a view of their own: how many there are, and in green when one of
        // them is done
        {
            const long long now = (long long)std::time(nullptr);
            int ready = 0;
            for (const RefineryOrder& o : refineryOrders_) ready += o.due <= now ? 1 : 0;
            std::wstring label = tr(L"Work orders");
            if (!refineryOrders_.empty()) label += L"  " + std::to_wstring(refineryOrders_.size());
            Gdiplus::RectF measured;
            g.MeasureString(label.c_str(), -1, &tabFont, Gdiplus::PointF(0, 0), &measured);
            const float tabW = measured.Width + scaleF(16) + (ready > 0 ? scaleF(12) : 0.0f);
            Gdiplus::RectF tab((float)cw - M - tabW, tabY, tabW, tabH);
            Gdiplus::RectF words(tab.X, tab.Y - scaleF(2), tab.Width - (ready > 0 ? scaleF(12) : 0.0f), tab.Height);
            g.DrawString(label.c_str(), -1, &tabFont, words, &centred,
                         (refineryOrdersView_ || isHot(hoverRef_, tab)) ? &textBrush : &dimBrush);
            if (ready > 0) {
                Gdiplus::SolidBrush dot(COL_GREEN);
                g.FillEllipse(&dot, tab.X + tab.Width - scaleF(14), tab.Y + tabH / 2 - scaleF(4), scaleF(6), scaleF(6));
            }
            if (refineryOrdersView_) {
                fillRoundRect(g, Gdiplus::RectF(tab.X + scaleF(8), tabY + tabH - scaleF(1.5f), tabW - scaleF(16), scaleF(2)),
                              scaleF(1), COL_ACCENT);
            }
            refHits_.push_back({tab, 8, 0});
        }

        // ---- what the view holds ------------------------------------------
        if (refineryOrdersView_) {
            paintRefineryOrders(g, cw, ch, tabY + tabH + scaleF(1));
        } else {
            paintRefineryMethod(g, cw);
            paintRefineryCargo(g, ch);
            paintRefineryStations(g, cw, ch);
        }

        hoverRef_ = hover;
        if (refineryMethodOpen_) {
            onPage.reset();                 // the page is done: `g` is not used past here
            drawOneToOne(window, *page, cw, ch);
            paintRefineryMethodList(window, *page, cw, ch);
        } else {
            paintRefineryNote(g, cw, ch);
        }
    }
    showPage(hdc, memDC, paged);
    SelectObject(memDC, oldBitmap);
    DeleteObject(memBitmap);
    DeleteDC(memDC);
}

}  // namespace SCMiner
