// The Refinery window: which station pays best for what is in the hold,
// the work orders and their calendar, typing amounts, and the window's
// messages; also the refinery state Application hands over.
#include "GuiInternal.h"
#include "Lang.h"

namespace SCMiner {

namespace {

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

// The work orders the refinery's terminal showed (Application::lookForRefinery):
// a card each, the soonest done first - where, what comes out of it, and when
void MinerGUI::paintRefineryOrders(Gdiplus::Graphics& g, int cw, int ch, float top) {
    Gdiplus::Font smallFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font rowFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font stationFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font statusFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font numFont(&numeralFamily(), scaleF(Type::BODY), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT), dimBrush(COL_TEXT_DIM), faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT), goodBrush(COL_GREEN);
    Gdiplus::StringFormat leftMid, rightMid, centredMid;
    leftMid.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    leftMid.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    leftMid.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    rightMid.SetAlignment(Gdiplus::StringAlignmentFar);
    rightMid.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    rightMid.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    centredMid.SetAlignment(Gdiplus::StringAlignmentCenter);
    centredMid.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    centredMid.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::StringFormat rightTop;
    rightTop.SetAlignment(Gdiplus::StringAlignmentFar);
    rightTop.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

    const float M = (float)scale(MARGIN);
    const long long now = (long long)std::time(nullptr);
    auto clock = [](long long t) {
        std::time_t at = (std::time_t)t;
        std::tm local = {};
#ifdef _WIN32
        localtime_s(&local, &at);
#else
        localtime_r(&at, &local);
#endif
        wchar_t buf[16];
        std::wcsftime(buf, 16, L"%H:%M", &local);
        return std::wstring(buf);
    };
    auto span = [](long long seconds) {
        std::wstringstream s;
        const long long mins = (seconds + 59) / 60;
        if (mins < 90) { s << mins << tr(L" min"); return s.str(); }
        const long long hours = mins / 60;
        if (hours < 48) { s << hours << tr(L" h ") << (mins % 60) << tr(L" min"); return s.str(); }
        s << (hours / 24) << tr(L" d ") << (hours % 24) << tr(L" h");
        return s.str();
    };
    auto shortName = [](const std::string& s) {
        const size_t bracket = s.find(" (");
        return bracket == std::string::npos ? s : s.substr(0, bracket);
    };

    float y = top + scaleF(18);
    const float footY = (float)ch - scaleF(24);
    g.DrawString(tr(L"YOUR WORK ORDERS"), -1, &smallFont, Gdiplus::PointF(M, y), &faintBrush);
    if (refineryOrders_.empty()) {
        refineryQrOrder_.clear();
        Gdiplus::RectF text(M, y + scaleF(24), (float)cw - 2 * M, scaleF(60));
        g.DrawString(tr(L"No work orders yet. Open a refinery's REFINEMENT CENTER while Bedrock is running: the work orders "
                     L"shown there are read from the screen and listed here with output and completion time."),
                     -1, &rowFont, text, nullptr, &dimBrush);
    } else {
        int ready = 0;
        for (const RefineryOrder& o : refineryOrders_) ready += o.due <= now ? 1 : 0;
        std::wstring count = std::to_wstring(refineryOrders_.size() - ready) + tr(L" running");
        if (ready > 0) count += L"  ·  " + std::to_wstring(ready) + tr(L" done");
        g.DrawString(count.c_str(), -1, &subFont, Gdiplus::RectF(M, y, (float)cw - 2 * M, scaleF(14)), &rightMid,
                     &faintBrush);
        y += scaleF(22);
        // A row for each part: a card grows by a row for each part past the
        // first, and the columns - material, quality, SCU - line up in all
        const float cardH = scaleF(70), gap = scaleF(8), rowStep = scaleF(20);
        auto partsDown = [&](const RefineryOrder& o) {
            return (float)((std::max)(1, (int)o.parts.size()) - 1) * rowStep;
        };
        auto scuText = [](int cscu) {
            std::wstringstream s;
            s << std::fixed << std::setprecision(2) << (cscu / 100.0) << tr(L" SCU");
            return s.str();
        };
        float nameW = 0, scuW = 0;
        for (const RefineryOrder& o : refineryOrders_) {
            for (const RefineryOrder::Part& p : o.parts) {
                nameW = (std::max)(nameW, lineWidth(g, toW(shortName(p.material)), rowFont));
                scuW = (std::max)(scuW, lineWidth(g, scuText(p.yield), numFont));
            }
        }
        const float qualityRight = nameW + scaleF(40), scuRight = qualityRight + scaleF(12) + scuW;
        const int total = (int)refineryOrders_.size();
        // The running order whose calendar code is unfolded under its card -
        // folded again once it is done or gone - and the code, made again
        // only when the entry it carries changes
        const int unfolded = unfoldedOrder(refineryOrders_, refineryQrOrder_, now);
        if (unfolded < 0) refineryQrOrder_.clear();
        const int qrQuiet = 3, qrModule = (std::max)(2, (int)std::lround(scaleF(3)));
        float qrH = 0;
        if (unfolded >= 0) {
            const std::string entry = refineryOrderEvent(refineryOrders_[unfolded]);
            if (entry != refineryQrOf_) {
                refineryQr_ = PhoneServer::qrCode(entry, refineryQrSize_);
                refineryQrOf_ = entry;
            }
            if (refineryQrSize_ > 0) qrH = (float)(qrModule * (refineryQrSize_ + 2 * qrQuiet)) + scaleF(16);
        }
        auto cardHeight = [&](int i) { return cardH + partsDown(refineryOrders_[i]) + (i == unfolded ? qrH : 0.0f); };
        // As many cards as stand above the footer; with more orders than
        // that, the wheel walks them and the line under the last card says
        // so. The list goes as far as its last card at the foot, and a card
        // just unfolded comes into view whole.
        const float room = footY - scaleF(18) - y + gap;
        auto fitFrom = [&](int from) {
            int n = 0;
            float used = 0;
            for (int i = from; i < total; i++) {
                used += cardHeight(i) + gap;
                if (n > 0 && used > room) break;
                n++;
            }
            return n;
        };
        int lastFirst = total - 1;
        for (float used = cardHeight(lastFirst) + gap; lastFirst > 0 && used + cardHeight(lastFirst - 1) + gap <= room;) {
            lastFirst--;
            used += cardHeight(lastFirst) + gap;
        }
        refineryOrdersScroll_ = std::clamp(refineryOrdersScroll_, 0, lastFirst);
        if (refineryQrReveal_ && unfolded >= 0) {
            refineryOrdersScroll_ = (std::min)(refineryOrdersScroll_, unfolded);
            while (refineryOrdersScroll_ + fitFrom(refineryOrdersScroll_) <= unfolded) refineryOrdersScroll_++;
        }
        refineryQrReveal_ = false;
        const int first = refineryOrdersScroll_;
        const int last = first + fitFrom(first);
        for (int i = first; i < last; i++) {
            const RefineryOrder& o = refineryOrders_[i];
            const Gdiplus::RectF card(M, y, (float)cw - 2 * M, cardHeight(i));
            const bool done = o.due <= now;
            fillRoundRect(g, card, scaleF(R_CARD), COL_CARD);
            if (done) markedSurface(g, card, scaleF(R_CARD), scaleF(1.0f), COL_GREEN);
            const float in = scaleF(14);
            const float x0 = card.X + in, w = card.Width - 2 * in;
            // where, and which order
            std::wstring where = toW(o.station);
            if (o.number >= 0) where += tr(L"   ·  Work order ") + std::to_wstring(o.number);
            g.DrawString(where.c_str(), -1, &stationFont, Gdiplus::RectF(x0, card.Y + scaleF(6), w * 0.6f, scaleF(20)),
                         &leftMid, &textBrush);
            // when - and since when only where the terminal said so: an order
            // first read COMPLETED was done before anyone looked
            const bool sinceKnown = !(o.completed > 0 && o.due >= o.completed);
            const std::wstring when = done ? (sinceKnown ? tr(L"Complete  ·  Since ") + clock(o.due) : std::wstring(tr(L"Complete")))
                                           : tr(L"Complete in ") + span(o.due - now) + L"  ·  " + clock(o.due);
            g.DrawString(when.c_str(), -1, &statusFont, Gdiplus::RectF(x0, card.Y + scaleF(6), w, scaleF(20)), &rightMid,
                         done ? &goodBrush : &accentBrush);
            // what comes out, the best quality first: material, its quality in
            // its rarity's colour, SCU - two faces, set on one baseline rather
            // than from the same top. The parts keep the terminal's order: the
            // order's key and the calendar entry go by the first.
            std::vector<const RefineryOrder::Part*> rows;
            for (const RefineryOrder::Part& p : o.parts) rows.push_back(&p);
            std::stable_sort(rows.begin(), rows.end(), [](const RefineryOrder::Part* a, const RefineryOrder::Part* b) {
                return a->quality > b->quality;
            });
            for (size_t r = 0; r < rows.size(); r++) {
                const RefineryOrder::Part& p = *rows[r];
                const float baseline = std::round(card.Y + scaleF(29) + fontAscent(rowFont) + (float)r * rowStep);
                const float nameTop = std::round(baseline - fontAscent(rowFont));
                const float figureTop = std::round(baseline - fontAscent(numFont));
                g.DrawString(toW(shortName(p.material)).c_str(), -1, &rowFont, Gdiplus::PointF(x0, nameTop),
                             &textBrush);
                const std::wstring q = std::to_wstring(p.quality);
                Gdiplus::SolidBrush qb(qualityColor(p.quality));
                const Gdiplus::RectF qualityBox(x0 + qualityRight - scaleF(40), figureTop, scaleF(40), scaleF(20));
                g.DrawString(q.c_str(), -1, &numFont, qualityBox, &rightTop, &qb);
                const std::wstring scu = scuText(p.yield);
                const Gdiplus::RectF scuBox(x0 + qualityRight, figureTop, scuRight - qualityRight, scaleF(20));
                g.DrawString(scu.c_str(), -1, &numFont, scuBox, &rightTop, &textBrush);
            }
            const float down = partsDown(o);
            // how, what it cost, and when it went in
            std::wstring how;
            if (!o.method.empty()) how += toW(o.method);
            if (o.cost >= 0) {
                std::wstringstream c;
                c << std::fixed << std::setprecision(0) << o.cost << tr(L" aUEC");
                how += (how.empty() ? L"" : L"  ·  ") + c.str();
            }
            if (o.placed > 0) how += (how.empty() ? L"" : L"  ·  ") + std::wstring(tr(L"placed ")) + clock(o.placed);
            if (how.empty()) how = tr(L"Read at terminal, ") + clock(o.seen);
            const Gdiplus::RectF collected(card.X + card.Width - in - scaleF(82), card.Y + down + scaleF(46),
                                           scaleF(82), scaleF(20));
            drawButton(g, collected, tr(L"Collected"), buttonFont, ButtonKind::Ghost, isHot(hoverRef_, collected),
                       scaleF(R_CONTROL));
            refHits_.push_back({collected, 9, i});
            // ...and while it runs, its calendar entry for the phone: a code
            // to scan, unfolded under the card by the button beside it
            float buttonsLeft = collected.X;
            if (!done) {
                const bool open = (i == unfolded);
                const wchar_t* label = tr(L"Calendar");
                const float arrow = scaleF(14);
                const float bw = lineWidth(g, label, buttonFont) + scaleF(16) + arrow;
                const Gdiplus::RectF calendar(collected.X - scaleF(6) - bw, collected.Y, bw, collected.Height);
                const bool hot = isHot(hoverRef_, calendar);
                drawButton(g, calendar, L"", buttonFont, open ? ButtonKind::Selected : ButtonKind::Ghost, hot,
                           scaleF(R_CONTROL));
                const Gdiplus::Color ink = open ? COL_ACCENT : (hot ? COL_TEXT : COL_TEXT_DIM);
                Gdiplus::SolidBrush inkBrush(ink);
                g.DrawString(label, -1, &buttonFont,
                             Gdiplus::RectF(calendar.X, calendar.Y, calendar.Width - arrow, calendar.Height), &centredMid,
                             &inkBrush);
                chevron(g, calendar.GetRight() - scaleF(12), calendar.Y + calendar.Height / 2, scaleF(3.5f), scaleF(1.5f),
                        ink, open);
                refHits_.push_back({calendar, 12, i});
                buttonsLeft = calendar.X;
                if (open && qrH > 0) {
                    const float side = (float)(qrModule * (refineryQrSize_ + 2 * qrQuiet));
                    const float qx = std::round(x0), qy = std::round(card.Y + cardH + down + scaleF(2));
                    drawQrCode(g, refineryQr_, refineryQrSize_, qx, qy, qrModule, qrQuiet, scaleF(R_CONTROL));
                    g.DrawString(tr(L"Scan with the phone's camera"), -1, &subFont,
                                 Gdiplus::RectF(qx + side + scaleF(14), qy, x0 + w - (qx + side + scaleF(14)), side),
                                 &leftMid, &dimBrush);
                }
            }
            g.DrawString(how.c_str(), -1, &subFont,
                         Gdiplus::RectF(x0, card.Y + down + scaleF(48), buttonsLeft - scaleF(14) - x0, scaleF(16)),
                         &leftMid, &dimBrush);
            y += card.Height + gap;
        }
        if (first > 0 || last < total) {
            const std::wstring more = tr(L"Showing ") + std::to_wstring(first + 1) + L"\u2013" + std::to_wstring(last) +
                                      tr(L"  \u00B7  Scroll with mouse wheel");
            g.DrawString(more.c_str(), -1, &subFont, Gdiplus::RectF(M, y, (float)cw - 2 * M, scaleF(14)), &rightMid,
                         &faintBrush);
        }
    }
    g.DrawString(tr(L"Read at the REFINEMENT CENTER  ·  Collected orders are removed "
                 L"automatically  ·  \"Collected\" removes one manually"),
                 -1, &subFont, Gdiplus::PointF(M, footY), &faintBrush);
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
                // While a figure is being typed the window's letter shortcuts
                // are off - 'R' belongs to the number, not to the window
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
                // it, and no letter reaches the window's shortcuts meanwhile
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
                case 'R':
                    toggleRefinery();
                    return 0;
                case 'O':
                    toggleOverlayMode();
                    return 0;
                case 'F':
                    togglePlanner();
                    return 0;
                case 'B':
                    toggleCrafting();
                    return 0;
                case 'N':
                    toggleNotes();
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
        // While the method list is down nothing under it lights up: the
        // hover point is kept back for the list alone, drawn at the end
        const POINT hover = hoverRef_;
        if (refineryMethodOpen_) hoverRef_ = {-1, -1};

        Gdiplus::Font markFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font smallFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font rowFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font numFont(&numeralFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font totalFont(&numeralFamily(), scaleF(Type::NUMBER), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font tabFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font stationFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
        Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
        Gdiplus::SolidBrush textBrush(COL_TEXT);
        Gdiplus::SolidBrush accentBrush(COL_ACCENT);
        Gdiplus::SolidBrush goodBrush(COL_GREEN);
        Gdiplus::SolidBrush badBrush(COL_RED);
        Gdiplus::StringFormat centred;
        centred.SetAlignment(Gdiplus::StringAlignmentCenter);
        centred.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        Gdiplus::StringFormat rightAlign;
        rightAlign.SetAlignment(Gdiplus::StringAlignmentFar);
        // One line, vertically centred in its box, cut with an ellipsis
        Gdiplus::StringFormat leftMid;
        leftMid.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        leftMid.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        leftMid.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
        Gdiplus::StringFormat rightMid;
        rightMid.SetAlignment(Gdiplus::StringAlignmentFar);
        rightMid.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        rightMid.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        // "yield x1.00   time x12.00   cost x1.00": the three factors of a method
        auto factors = [](const RefiningMethod& m) {
            std::wstringstream fac;
            fac << std::fixed << std::setprecision(2)
                << tr(L"Yield \u00D7") << m.yield << tr(L"   Time \u00D7") << m.time
                << tr(L"   Cost \u00D7") << m.cost;
            return fac.str();
        };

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
        g.DrawString(refineryOrdersView_
                         ? tr(L"Work orders read at refinery terminals · Output and completion time")
                         : refineryCheapest_
                               ? tr(L"Tick the cargo, set the amount, select a method · Stations sorted by price")
                               : tr(L"Tick the cargo, set the amount, select a method · Stations sorted by yield"),
                     -1, &subFont,
                     Gdiplus::RectF(M + scaleF(15), (float)scale(35), (std::max)(scaleF(40), subRight - M - scaleF(15)),
                                    scaleF(16)),
                     &leftMid, &dimBrush);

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

        // ---- the method, as a dropdown ---------------------------------
        // One field with the chosen method spelled out and a chevron that
        // says it opens. The game's own rating and the three factors - what
        // actually decides the choice - stand on the field's line for the
        // chosen method, and beside every entry once the list is down. The
        // list is drawn last, over everything, at the end of this function.
        const float methodY = tabY + tabH + scaleF(16);
        const float fieldX = M + scaleF(56), fieldW = scaleF(230), fieldH = scaleF(24);
        const Gdiplus::RectF field(fieldX, methodY, fieldW, fieldH);
        g.DrawString(tr(L"METHOD"), -1, &smallFont, Gdiplus::RectF(M, methodY, fieldX - M, fieldH), &leftMid,
                     &faintBrush);
        {
            // A dropdown is a button that shows its choice, so it wears the
            // secondary button's surface; amber rims it while the list is down
            const bool hot = isHot(hoverRef_, field);
            fillRoundRect(g, field, scaleF(R_CONTROL), hot ? COL_HOVER : COL_CARD_HI);
            strokeRoundRect(g, field, scaleF(R_CONTROL),
                            refineryMethodOpen_ ? tint(COL_ACCENT, 200) : (hot ? tint(COL_TEXT, 40) : COL_BORDER));
            const RefiningMethod& m = REFINING_METHODS[refineryMethod_];
            Gdiplus::RectF nameRect(fieldX + scaleF(10), methodY, fieldW - scaleF(34), fieldH);
            g.DrawString(toW(m.name).c_str(), -1, &rowFont, nameRect, &leftMid, &textBrush);
            chevron(g, fieldX + fieldW - scaleF(15), methodY + fieldH / 2, scaleF(4), scaleF(1.6f),
                    refineryMethodOpen_ ? COL_ACCENT : (hot ? COL_TEXT : COL_TEXT_DIM), refineryMethodOpen_);
            refHits_.push_back({field, 3, 0});
            const Gdiplus::RectF after(fieldX + fieldW + scaleF(12), methodY,
                                       (float)cw - M - (fieldX + fieldW + scaleF(12)), fieldH);
            g.DrawString(toW(m.rating).c_str(), -1, &subFont, after, &leftMid, &dimBrush);
            g.DrawString(factors(m).c_str(), -1, &numFont, after, &rightMid, &faintBrush);
        }

        // "Titanium (Ore)" is the refinery's own spelling; the short form is
        // for the crowded line under a station, where the bracket is noise
        auto shortName = [](const std::string& s) {
            const size_t bracket = s.find(" (");
            return bracket == std::string::npos ? s : s.substr(0, bracket);
        };
        auto withSign = [](int v) {
            std::wstring out = (v > 0 ? L"+" : L"");
            return out + std::to_wstring(v);
        };
        auto yieldBrush = [&](int v) -> Gdiplus::Brush* {
            if (v > 0) return &goodBrush;
            if (v < 0) return &badBrush;
            return &dimBrush;
        };

        const float listTop = methodY + fieldH + scaleF(26);
        const float leftW = scaleF(300);

        // aUEC and hours, the way a work-order screen writes them
        auto money = [](float v) {
            std::wstringstream s;
            s << std::fixed << std::setprecision(0) << v;
            std::wstring d = s.str();
            for (int i = (int)d.size() - 3; i > 0; i -= 3) d.insert(i, L",");
            return d;
        };
        auto duration = [](float seconds) {
            std::wstringstream s;
            if (seconds < 90.0f) { s << (int)std::lround(seconds) << tr(L" s"); return s.str(); }
            const int mins = (int)std::lround(seconds / 60.0f);
            if (mins < 90) { s << mins << tr(L" min"); return s.str(); }
            const int hours = mins / 60;
            if (hours < 48) { s << hours << tr(L" h ") << (mins % 60) << tr(L" min"); return s.str(); }
            s << (hours / 24) << tr(L" d ") << (hours % 24) << tr(L" h");
            return s.str();
        };

        // ---- left: the hold -------------------------------------------------
        g.DrawString(tr(L"CARGO"), -1, &smallFont, Gdiplus::PointF(M, listTop), &faintBrush);
        if (!refineryPicked_.empty()) {
            Gdiplus::RectF clear(M + leftW - scaleF(50), listTop - scaleF(4), scaleF(50), scaleF(20));
            drawButton(g, clear, tr(L"Clear"), buttonFont, ButtonKind::Ghost, isHot(hoverRef_, clear),
                       scaleF(R_CONTROL));
            refHits_.push_back({clear, 2, 0});
        }

        float y = listTop + scaleF(22);
        const float rowH = scaleF(21);
        for (int m = 0; m < REFINERY_MATERIAL_COUNT; m++) {
            const bool on = refineryPicked(m);
            Gdiplus::RectF row(M, y, leftW, rowH);
            const bool hotRow = isHot(hoverRef_, row);
            // A material in the hold sits on a raised surface of its own, a
            // hair short of the row, so two in the hold one after the other
            // still read as two
            if (on) {
                fillRoundRect(g, Gdiplus::RectF(M, y + scaleF(0.5f), leftW, rowH - scaleF(1)),
                              scaleF(R_CONTROL), hotRow ? COL_HOVER : COL_CARD_HI);
            } else if (hotRow) {
                fillRoundRect(g, row, scaleF(R_CONTROL), COL_CARD_HI);
            }
            // The tick box: amber, and ticked, once the material is in the hold
            Gdiplus::RectF box(M + scaleF(6), y + rowH / 2 - scaleF(5.5f), scaleF(11), scaleF(11));
            if (on) {
                fillRoundRect(g, box, scaleF(3), COL_ACCENT);
                Gdiplus::Pen tick(COL_ACCENT_INK, scaleF(1.6f));
                tick.SetStartCap(Gdiplus::LineCapRound);
                tick.SetEndCap(Gdiplus::LineCapRound);
                tick.SetLineJoin(Gdiplus::LineJoinRound);
                const Gdiplus::PointF mark[3] = {
                    Gdiplus::PointF(box.X + scaleF(2.6f), box.Y + scaleF(5.6f)),
                    Gdiplus::PointF(box.X + scaleF(4.7f), box.Y + scaleF(7.7f)),
                    Gdiplus::PointF(box.X + scaleF(8.4f), box.Y + scaleF(3.4f))};
                g.DrawLines(&tick, mark, 3);
            } else {
                fillRoundRect(g, box, scaleF(3), COL_CARD);
                strokeRoundRect(g, box, scaleF(3), hotRow ? COL_TEXT_FAINT : COL_BORDER);
            }
            g.DrawString(toW(REFINERY_MATERIALS[m]).c_str(), -1, &rowFont,
                         Gdiplus::PointF(M + scaleF(25), y + scaleF(2)), on ? &textBrush : &dimBrush);
            // What the best station in view pays for it - the reason to tick
            // one material over another when the hold leaves a choice
            int best = REFINERY_NONE;
            for (int s = 0; s < REFINERY_COUNT; s++) {
                if (refinerySystem_ != "ALL" &&
                    _stricmp(REFINERIES[s].system, refinerySystem_.c_str()) != 0) continue;
                const int v = refineryYield(s, m);
                if (v == REFINERY_NONE) continue;
                if (best == REFINERY_NONE || v > best) best = v;
            }
            Gdiplus::RectF at(M, y + scaleF(4), leftW - scaleF(6), rowH);
            if (on) {
                // How much of it. Two steppers with the figure between them -
                // no typing, because this gets read off a cargo screen with
                // one hand while the other is still on the stick.
                const float amount = refineryAmountOf(m);
                const float bw = scaleF(17);
                Gdiplus::RectF minus(M + leftW - scaleF(98), y + scaleF(2), bw, rowH - scaleF(4));
                Gdiplus::RectF plus(M + leftW - scaleF(22), y + scaleF(2), bw, rowH - scaleF(4));
                for (int k = 0; k < 2; k++) {
                    const Gdiplus::RectF& b = k ? plus : minus;
                    drawButton(g, b, k ? L"+" : L"−", buttonFont, ButtonKind::Secondary,
                               isHot(hoverRef_, b), b.Height / 2);
                    refHits_.push_back({b, k ? 5 : 4, m});
                }
                std::wstringstream amt;
                amt << std::fixed << std::setprecision(amount < 10.0f ? 2 : 1) << amount;
                Gdiplus::RectF box(M + leftW - scaleF(80), y + scaleF(3), scaleF(56), rowH);
                // the well the figure sits in when it is open to typing, as
                // tall as the steppers either side of it
                const Gdiplus::RectF well(box.X + scaleF(2), y + scaleF(2), box.Width - scaleF(4),
                                          rowH - scaleF(4));
                const bool typing = (refineryTyping_ == m);
                if (typing) {
                    // What has been typed so far, with a caret, and no unit -
                    // the field is plainly in another state than the rest
                    fillRoundRect(g, well, well.Height / 2, COL_BG);
                    strokeRoundRect(g, well, well.Height / 2, tint(COL_ACCENT, 200));
                    g.DrawString((refineryTypeBuf_ + L"_").c_str(), -1, &numFont, well,
                                 &centred, &accentBrush);
                } else {
                    // Hot as well as the steppers: the figure itself is the
                    // way in for an amount no ladder of steps reaches
                    if (isHot(hoverRef_, box)) {
                        fillRoundRect(g, well, well.Height / 2, COL_BG);
                        strokeRoundRect(g, well, well.Height / 2, tint(COL_TEXT, 40));
                    }
                    g.DrawString((amt.str() + tr(L" SCU")).c_str(), -1, &numFont, well, &centred,
                                 &accentBrush);
                }
                refHits_.push_back({box, 6, m});
            } else if (best == REFINERY_NONE) {
                g.DrawString(L"—", -1, &numFont, at, &rightAlign, &faintBrush);
            } else {
                g.DrawString((tr(L"Best ") + withSign(best)).c_str(), -1, &numFont, at, &rightAlign,
                             &faintBrush);
            }
            refHits_.push_back({row, 0, m});
            y += rowH;
        }

        // ---- right: the stations, best first ---------------------------------
        // On a card of their own - the answer to what is ticked on the left,
        // and as tall as the answer is. The gutter to it is the window's
        // margin, as in the Ore Finder.
        const float cardX = M + leftW + M;
        const float pad = scaleF(14);
        const float rx = cardX + pad;
        const float rw = (float)cw - M - pad - rx;

        // The whole hold put through one station with the chosen method:
        // what comes out, what it costs and how long it stands there.
        struct Row {
            int station;
            float yieldScu, cost, seconds;
            bool complete;        // every factor known, nothing assumed
            int level;            // its workload's surcharge step (RefineryShare); -1 never read
            long long observed;   // when that was read
        };
        std::vector<Row> rows;
        for (int s = 0; s < REFINERY_COUNT; s++) {
            if (refinerySystem_ != "ALL" &&
                _stricmp(REFINERIES[s].system, refinerySystem_.c_str()) != 0) continue;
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
            // By price: the lowest surcharge first, by the workload as last
            // seen; then the fewest aUEC per SCU refined, or with nothing
            // ticked the newest reading. Never read comes last.
            const bool cargo = !refineryPicked_.empty();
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
        } else if (!refineryPicked_.empty()) {
            // By yield, the most refined first. With nothing in the hold
            // there is nothing to rank by, so the order the data comes in
            // stands - by system, then by name.
            std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
                if (std::abs(a.yieldScu - b.yieldScu) > 0.0005f) return a.yieldScu > b.yieldScu;
                return a.cost < b.cost;   // same yield, cheaper wins
            });
        }

        float ry = listTop + scaleF(22);
        const float srowH = scaleF(33);
        const int fit = (std::max)(0, (int)(((float)ch - scaleF(58) - ry) / srowH));
        // More stations than there is room for (all systems: 20 against 18)
        // and the wheel walks them; the line under the last row says so
        refineryScroll_ = std::clamp(refineryScroll_, 0, (std::max)(0, (int)rows.size() - fit));
        const int first = refineryScroll_;
        const int shown = (std::min)(fit, (int)rows.size() - first);
        const bool more = (int)rows.size() > fit;
        {
            const float cardTop = listTop - scaleF(12);
            const float cardBottom = ry + (float)shown * srowH + (more ? scaleF(16) : 0.0f) + scaleF(8);
            const Gdiplus::RectF card(cardX, cardTop, (float)cw - M - cardX, cardBottom - cardTop);
            fillRoundRect(g, card, scaleF(R_CARD), COL_CARD);
            cardLight(g, card, scaleF(R_CARD), scaleF(44));
            cardEdge(g, card, scaleF(R_CARD));
        }

        g.DrawString(refineryPicked_.empty() ? tr(L"STATION YIELDS")
                                             : tr(L"CARGO RESULT"),
                     -1, &smallFont, Gdiplus::PointF(rx, listTop), &faintBrush);
        // At the card's right the order, by yield or by price, and before it
        // how many stations there are (the tabs say which system)
        float scopeRight = rx + rw;
        {
            Segment byYield, byPrice;
            byYield.text = tr(L"Best yield");
            byYield.on = !refineryCheapest_;
            byPrice.text = tr(L"Cheapest");
            byPrice.on = refineryCheapest_;
            const std::vector<Segment> order = {byYield, byPrice};
            const float sc = scaleF(1.0f), segPad = scaleF(10), segH = scaleF(20);
            const float segW = segmentedWidth(g, order, buttonFont, numFont, segPad, sc);
            // as tall as Clear across the window, and on its line
            const std::vector<Gdiplus::RectF> places = drawSegmented(
                g, rx + rw - segW, listTop - scaleF(4), segH, order, buttonFont, numFont, segPad, sc, hoverRef_);
            for (size_t k = 0; k < places.size(); k++) refHits_.push_back({places[k], 11, (int)k});
            scopeRight = rx + rw - segW - scaleF(10);
        }
        const std::wstring scope = std::to_wstring((int)rows.size()) + tr(L" stations");
        Gdiplus::RectF scopeRect(rx, listTop + scaleF(1), (std::max)(0.0f, scopeRight - rx), scaleF(14));
        g.DrawString(scope.c_str(), -1, &subFont, scopeRect, &rightAlign, &faintBrush);

        // Under each station's yield, what the station does to the hold in per
        // cent - the figure players know from the refinery's table and the
        // sites that list it; the yield above it has it in already. For one
        // material its modifier, and a dash where the station lists none (it
        // refines at the plain rate); for several, what the station makes of
        // them together. Coloured from the best of all twenty stations for the
        // hold to the worst - green, yellow, orange, red - alike in every
        // system's tab.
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
        for (int s = 0; s < REFINERY_COUNT && !refineryPicked_.empty(); s++) {
            if (const std::optional<int> p = percentAt(s)) {
                bestPercent = bestPercent ? (std::max)(*bestPercent, *p) : *p;
                worstPercent = worstPercent ? (std::min)(*worstPercent, *p) : *p;
            }
        }
        // A step's colour, light to extreme as the workloads have it
        auto stepColour = [](int step) -> Gdiplus::Color {
            return step == 0   ? COL_GREEN
                   : step == 1 ? COL_YELLOW
                   : step == 2 ? COL_ORANGE
                   : step == 3 ? COL_RED
                               : COL_TEXT_DIM;
        };

        for (int i = first; i < first + shown; i++) {
            const Row& row = rows[i];
            const Refinery& st = REFINERIES[row.station];
            Gdiplus::RectF band(rx - scaleF(8), ry, rw + scaleF(16), srowH);
            // The station the hold does best at is the answer the window is
            // for: a breath of amber under it, where its figure is amber too.
            // By price, the cheapest is the answer even with nothing ticked,
            // once its workload is known.
            const bool winner = (i == 0 && (!refineryPicked_.empty() || (refineryCheapest_ && row.level >= 0)));
            if (isHot(hoverRef_, band)) fillRoundRect(g, band, scaleF(R_CONTROL), COL_HOVER);
            else if (winner) fillRoundRect(g, band, scaleF(R_CONTROL), tint(COL_ACCENT, 16));

            g.DrawString(toW(st.name).c_str(), -1, &stationFont, Gdiplus::PointF(rx, ry + scaleF(1)), &textBrush);
            // ...and beside it its workload as last seen, by the player or by
            // other players: what the game's surcharge goes by
            const auto seen = refineryWorkloads_.find(st.name);
            if (seen != refineryWorkloads_.end() && (seen->second.capacity >= 0 || seen->second.workload >= 0)) {
                const RefineryWorkload& w = seen->second;
                const long long age = (std::max)(0LL, (long long)std::time(nullptr) - w.observed);
                const std::wstring when = age < 60      ? std::wstring(tr(L"Just now"))
                                          : age < 3600  ? fill(tr(L"{0} min ago"), {std::to_wstring(age / 60)})
                                          : age < 86400 ? fill(tr(L"{0} h ago"), {std::to_wstring(age / 3600)})
                                                        : fill(tr(L"{0} d ago"), {std::to_wstring(age / 86400)});
                const std::wstring level = w.workload >= 0 ? shownW(refineryWorkloadName(w.workload)) : L"";
                std::wstring words;
                if (w.capacity >= 0) words = std::to_wstring(w.capacity) + L" %";
                if (!level.empty()) words += (words.empty() ? L"" : L"  \u00B7  ") + level;
                const std::wstring ago = L"  \u00B7  " + when;
                // The workload in the colour of its step, however old the
                // reading - light green, moderate yellow, heavy orange,
                // extreme red; a capacity alone by the step it stands for,
                // as the order by price takes it. The age beside it grey,
                // fainter after two hours.
                const Gdiplus::Color tone = stepColour(row.level);
                Gdiplus::SolidBrush toneBrush(tone), agoBrush(age > 2 * 3600 ? COL_TEXT_FAINT : COL_TEXT_DIM);
                Gdiplus::RectF nameW;
                g.MeasureString(toW(st.name).c_str(), -1, &stationFont, Gdiplus::PointF(0, 0), &nameW);
                const float from = rx + nameW.Width + scaleF(8);
                const float to = rx + rw - (refineryPicked_.empty() ? scaleF(2) : scaleF(76));
                if (to - from > scaleF(40)) {
                    // Beside a long name the level and its age come first:
                    // the surcharge goes by the level, not by the figure
                    if (lineWidth(g, words + ago, subFont) > to - from && !level.empty()) words = level;
                    const Gdiplus::RectF box(from, ry + scaleF(1), to - from, scaleF(16));
                    g.DrawString(words.c_str(), -1, &subFont, box, &leftMid, &toneBrush);
                    // ...and the age where its letters end: GDI+ measures a
                    // line 3 % wider than it draws it, plus a sixth of an em
                    // on each side
                    Gdiplus::RectF drawn;
                    g.MeasureString(words.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &drawn);
                    const float em = subFont.GetSize();
                    const float after = from + (std::max)(0.0f, (drawn.Width - em / 3.0f) / 1.03f);
                    if (to - after > scaleF(12)) {
                        g.DrawString(ago.c_str(), -1, &subFont, Gdiplus::RectF(after, box.Y, to - after, box.Height),
                                     &leftMid, &agoBrush);
                    }
                }
            }

            // The line underneath: what the ticked materials come to here,
            // or - with nothing ticked - what this station is known for
            std::wstring sub;
            if (refineryPicked_.empty()) {
                std::vector<std::pair<int, int>> best;   // value, material
                for (int m = 0; m < REFINERY_MATERIAL_COUNT; m++) {
                    const int v = refineryYield(row.station, m);
                    if (v != REFINERY_NONE && v > 0) best.push_back({v, m});
                }
                std::sort(best.begin(), best.end(), [](const std::pair<int, int>& a,
                                                       const std::pair<int, int>& b) {
                    return a.first > b.first;
                });
                for (size_t k = 0; k < best.size() && k < 3; k++) {
                    if (k) sub += L"  ·  ";
                    sub += toW(shortName(REFINERY_MATERIALS[best[k].second])) + L" " +
                           withSign(best[k].first);
                }
                if (best.empty()) sub = tr(L"No station above base yield");
            } else {
                // The bill and the wait. The yield itself is the big figure
                // on the right, because that is what the choice is about.
                // The bill is the work order's before the surcharge a busy
                // refinery adds.
                sub = money(row.cost) + tr(L" aUEC") + (row.level >= 1 ? tr(L" + surcharge") : L"") + L"   ·   " +
                      duration(row.seconds);
                if (!row.complete) {
                    // Eight of the twenty refineries have a published yield
                    // and nothing else. Saying so beats printing a cost that
                    // was assumed to be average.
                    sub += tr(L"   ·   Yield only");
                }
            }
            g.DrawString(sub.c_str(), -1, &subFont, Gdiplus::PointF(rx, ry + scaleF(17)), &dimBrush);
            // ...and the percent under the yield, the system before it
            const std::optional<int> pct = refineryPicked_.empty() ? std::nullopt : percentAt(row.station);
            const float pctRoom = pct ? scaleF(48) : 0.0f;
            if (refinerySystem_ == "ALL") {
                Gdiplus::RectF sys(rx, ry + scaleF(17), rw - scaleF(2) - pctRoom, scaleF(16));
                g.DrawString(toW(st.system).c_str(), -1, &subFont, sys, &rightAlign, &faintBrush);
            }
            if (pct) {
                const bool listed = refineryPicked_.size() != 1 ||
                                    refineryYield(row.station, refineryPicked_[0]) != REFINERY_NONE;
                const std::wstring text = listed ? withSign(*pct) + L" %" : std::wstring(L"\u2014");
                Gdiplus::SolidBrush tone(stepColour(RefineryShare::yieldStep(*pct, *bestPercent, *worstPercent)));
                g.DrawString(text.c_str(), -1, &subFont,
                             Gdiplus::RectF(rx, ry + scaleF(17), rw - scaleF(2), scaleF(16)), &rightAlign, &tone);
            }

            if (!refineryPicked_.empty()) {
                std::wstringstream out;
                out << std::fixed << std::setprecision(row.yieldScu < 10.0f ? 2 : 1)
                    << row.yieldScu << tr(L" SCU");
                Gdiplus::RectF at(rx, ry + scaleF(1), rw, srowH);
                Gdiplus::SolidBrush best(i == 0 ? COL_ACCENT : COL_TEXT);
                g.DrawString(out.str().c_str(), -1, &totalFont, at, &rightAlign, &best);
            }
            ry += srowH;
        }
        if (more) {
            // The way the Blueprints list says it
            std::wstring moreText = tr(L"Showing ") + std::to_wstring(first + 1) + L"\u2013" +
                                    std::to_wstring(first + shown) + tr(L"  \u00B7  Scroll with mouse wheel");
            Gdiplus::RectF r(rx, ry, rw, scaleF(16));
            g.DrawString(moreText.c_str(), -1, &subFont, r, &rightAlign, &faintBrush);
        }

        // Footer. No rule over it: the hold's last row comes down to within
        // a few pixels of where one would run, and the card and the list end
        // the page well enough on their own.
        const float fy = (float)ch - scaleF(24);
        // Nine work orders at Levski, one per method, reproduce every yield
        // to the unit - the station modifier included, which is what proves
        // it applies at all. The bill and the clock are measured for one ore.
        g.DrawString(tr(L"R / Esc: Close  ·  Yields verified against a real work order "
                     L" ·  Cost and time measured for aluminium, other ores scaled"),
                     -1, &subFont, Gdiplus::PointF(M, fy), &faintBrush);
        Gdiplus::RectF fr(M, fy, (float)cw - 2 * M, scaleF(16));
        g.DrawString(tr(L"Game data 5.0"), -1, &subFont, fr, &rightAlign, &faintBrush);

        // The work orders' view takes everything under the tabs: the
        // calculator is drawn and then covered, its places to click with it
        if (refineryOrdersView_) {
            const float top = tabY + tabH + scaleF(1);
            g.FillRectangle(&bgBrush, 0.0f, top, (float)cw, (float)ch - top);
            refHits_.erase(std::remove_if(refHits_.begin(), refHits_.end(),
                                          [](const RefHit& h) { return h.kind != 1 && h.kind != 8 && h.kind != 10; }),
                           refHits_.end());
            paintRefineryOrders(g, cw, ch, top);
        }

        // ---- the method list, down over everything else ------------------
        // Name, the game's rating and the three factors per entry, the
        // chosen one marked; a soft shadow under the panel and light along
        // its top edge, the way the sheets have it, so it reads as lying on
        // top. Its hits go in last, and the click handler looks at them
        // first for as long as the list is down.
        hoverRef_ = hover;
        if (refineryMethodOpen_) {
            const float rowH = scaleF(26), pad = scaleF(6);
            const Gdiplus::RectF list(fieldX, methodY + fieldH + scaleF(6), (float)cw - M - fieldX,
                                      REFINING_METHOD_COUNT * rowH + 2 * pad);
            onPage.reset();                 // the page is done: `g` is not used past here
            drawOneToOne(window, *page, cw, ch);
            Gdiplus::Graphics& lg = window;
            glassPane(lg, list, scaleF(R_CARD), scaleF(12), frostBrush(frostOf(frostRef_, *page, cw, ch)));
            for (int i = 0; i < REFINING_METHOD_COUNT; i++) {
                const RefiningMethod& m = REFINING_METHODS[i];
                const Gdiplus::RectF row(list.X + pad, list.Y + pad + i * rowH, list.Width - 2 * pad, rowH);
                const bool on = (refineryMethod_ == i);
                if (isHot(hoverRef_, row)) fillRoundRect(lg, row, scaleF(R_CONTROL), COL_HOVER);
                if (on) selectionFrame(lg, row, scaleF(R_CONTROL));
                Gdiplus::RectF nameRect(row.X + scaleF(14), row.Y, scaleF(158), rowH);
                lg.DrawString(toW(m.name).c_str(), -1, &rowFont, nameRect, &leftMid,
                              on ? &accentBrush : &dimBrush);
                // the rating as far as the factors leave room for it, at least
                // as far as it always went
                const std::wstring facText = factors(m);
                const float rateX = row.X + scaleF(172);
                const float rateW = (std::max)(scaleF(252), row.GetRight() - scaleF(10) - lineWidth(lg, facText, numFont) -
                                                                scaleF(10) - rateX);
                Gdiplus::RectF rateRect(rateX, row.Y, rateW, rowH);
                lg.DrawString(toW(m.rating).c_str(), -1, &subFont, rateRect, &leftMid, &faintBrush);
                Gdiplus::RectF facRect(row.X, row.Y, row.Width - scaleF(10), rowH);
                lg.DrawString(facText.c_str(), -1, &numFont, facRect, &rightMid,
                              on ? &dimBrush : &faintBrush);
                refHits_.push_back({row, 7, i});
            }
        }
    }
    showPage(hdc, memDC, paged);
    SelectObject(memDC, oldBitmap);
    DeleteObject(memBitmap);
    DeleteDC(memDC);
}

}  // namespace SCMiner
