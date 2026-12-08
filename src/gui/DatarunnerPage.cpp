// The UEX Datarunner page: its status words, the introduction that moves
// on by itself, the list of entries, typing and the Datarunner card.
#include "GuiInternal.h"
#include "Lang.h"

namespace SCMiner {

// ---- UEX Datarunner ---------------------------------------------------------
// The pictures of a commodity terminal (Datarunner.h), a visit to a terminal
// at a time on a card over the main window, all of its rows as one report:
// each row's piece of the picture over what was read off it - green as
// read, yellow to check, red missing -, the terminal, the lists, and one
// Send once nothing stands in the way. The card never opens by itself: the
// foot of the window says pictures are waiting.

std::vector<std::vector<size_t>> MinerGUI::datarunnerVisits() const {
    return Datarunner::visitsOf(Datarunner::shotsOf(datarunner_.shots));
}

size_t MinerGUI::datarunnerVisitAt(const std::vector<std::vector<size_t>>& visits) const {
    for (size_t v = 0; v < visits.size(); v++) {
        if (std::find(visits[v].begin(), visits[v].end(), (size_t)(std::max)(drIndex_, 0)) != visits[v].end()) return v;
    }
    return 0;
}

int MinerGUI::datarunnerWaiting() const {
    int waiting = 0;
    for (const std::vector<size_t>& visit : datarunnerVisits()) {
        const bool any = std::any_of(visit.begin(), visit.end(), [&](size_t i) {
            const Datarunner::Shot& shot = *datarunner_.shots[i];
            return shot.state != Datarunner::Shot::State::Sent && shot.state != Datarunner::Shot::State::Sending;
        });
        if (any) waiting++;
    }
    return waiting;
}

bool MinerGUI::datarunnerReady(size_t i) const {
    if (i >= datarunner_.shots.size()) return false;
    const Datarunner::Shot& shot = *datarunner_.shots[i];
    const bool open = shot.state != Datarunner::Shot::State::Sending && shot.state != Datarunner::Shot::State::Sent;
    return open && (i >= datarunner_.blocked.size() || datarunner_.blocked[i].empty());
}

std::wstring MinerGUI::datarunnerReadyWords(int rows) {
    return tr(L"READY - Click Send to report ") + std::to_wstring(rows) + (rows == 1 ? tr(L" row") : tr(L" rows")) + tr(L" to UEX");
}

std::wstring MinerGUI::datarunnerFootWords(bool reading, int waiting, int rows, int length, bool full) {
    const std::wstring dot = L"  \u00B7  ";
    // "4 of 14 rows"; more than the list holds - a name misread, one read
    // twice - or a length not known, the rows alone
    std::wstring count;
    if (rows > 0) {
        const bool within = length > 0 && rows <= length;
        count = std::to_wstring(rows) + (within ? tr(L" of ") + std::to_wstring(length) : std::wstring()) +
                ((within ? length : rows) == 1 ? tr(L" row") : tr(L" rows"));
    }
    // at the terminal, none of it read while as many wait as are kept: the
    // pictures waiting, as once he has left
    if (reading && full) {
        const std::wstring waitingWords = datarunnerFootWords(false, waiting, 0, 0);
        return tr(L"Reading paused") + dot + (waitingWords.empty() ? std::wstring(tr(L"Click to open")) : waitingWords);
    }
    if (reading) {
        if (rows <= 0) return tr(L"Reading the terminal") + dot + tr(L"Hold the list still for a moment");
        const bool whole = length > 0 && rows == length;
        return tr(L"Reading the terminal") + dot + count + dot + (whole ? tr(L"Click to open") : tr(L"Scroll down, then hold still"));
    }
    // ...the visits to a terminal waiting, each one report on the card
    if (waiting <= 0) return std::wstring();
    if (waiting > 1) return std::to_wstring(waiting) + tr(L" terminals to check") + dot + tr(L"Click to open");
    return tr(L"1 terminal to check") + dot + (count.empty() ? std::wstring() : count + dot) + tr(L"Click to open");
}

void MinerGUI::setDatarunner(const DatarunnerState& state) {
    const int shown = drIndex_ >= 0 && drIndex_ < (int)datarunner_.shots.size() ? datarunner_.shots[drIndex_]->id : 0;
    const bool had = !datarunner_.shots.empty();
    // the visit on the card, oldest first: it stays while one of it does
    std::vector<int> visit;
    if (!datarunner_.shots.empty()) {
        const auto visits = datarunnerVisits();
        for (size_t i : visits[datarunnerVisitAt(visits)]) visit.push_back(datarunner_.shots[i]->id);
    }
    datarunner_ = state;
    auto indexOf = [&](int id) {
        for (size_t i = 0; i < datarunner_.shots.size(); i++) {
            if (id != 0 && datarunner_.shots[i]->id == id) return (int)i;
        }
        return -1;
    };
    int index = indexOf(shown);
    for (size_t k = 0; index < 0 && k < visit.size(); k++) index = indexOf(visit[k]);
    if (index >= 0) {
        drIndex_ = index;
    } else {
        // the visit on the card went: the next one in its place
        drIndex_ = (std::max)(0, (std::min)(drIndex_, (int)datarunner_.shots.size() - 1));
        drScroll_ = 0;
        endDatarunnerEdit();
    }
    // ...a value typed or a list dropped for a picture that went
    if ((drEditRow_ >= 0 && indexOf(drEditShot_) < 0) || (drListRow_ >= 0 && indexOf(drListShot_) < 0)) {
        endDatarunnerEdit();
    }
    // the pieces of pictures that are gone, let go
    for (auto it = drSnippets_.begin(); it != drSnippets_.end();) {
        const int id = std::atoi(it->first.c_str());
        const bool kept = std::any_of(datarunner_.shots.begin(), datarunner_.shots.end(),
                                      [&](const std::shared_ptr<const Datarunner::Shot>& s) { return s->id == id; });
        it = kept ? std::next(it) : drSnippets_.erase(it);
    }
    // the last picture gone: the card with it (the rail's page, opened
    // with none, stays)
    if (had && datarunner_.shots.empty() && datarunnerOpen_) showDatarunner(false);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::showDatarunner(bool on, bool evenEmpty) {
    if (on && datarunner_.shots.empty() && !evenEmpty) return;
    if (on) closeOtherSheets(datarunnerOpen_);
    if (on) toScanPage();   // (its card lies over the scan page)
    if (!on && drIntro_) showDatarunnerIntro(false);   // (and its introduction with it)
    datarunnerOpen_ = on;
    endDatarunnerEdit();
    drScroll_ = 0;
    // a card drawn by the parent cannot cover a child window: the buttons
    // take turns with it, as with the other cards
    buttonsUnderCard(on);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, TRUE);
}

// ---------------------------------------------------------------------------
// The Datarunner's introduction: how it works, five steps standing one under
// the other. They move up by themselves, one at a time, the one being read
// lit and the others faded; a wheel, a key or a click hands them over. The
// box and the ways out stay put at the foot.
// ---------------------------------------------------------------------------

namespace {

struct IntroStep {
    const wchar_t* heading;
    const wchar_t* text;
    // ...while sending without a click is switched on (the UEX card); null: the same
    const wchar_t* automatic = nullptr;
};
const IntroStep INTRO_STEPS[] = {
    {TR_NOOP(L"Connect your UEX account"),
     TR_NOOP(L"Click Get key: your UEX account page opens at the Secret Key. Copy it, then click Paste key.")},
    {TR_NOOP(L"Turn on the Datarunner"),
     TR_NOOP(L"Click Turn on in the UEX account card. UEX takes reports from registered datarunners only: sign up on "
     L"UEX once.")},
    {TR_NOOP(L"At a commodity terminal"),
     TR_NOOP(L"Select the terminal\u2019s own inventory, nothing picked, first row fully visible. Hold the list still for "
     L"a moment. For a long list, scroll down, then hold still again. Print Screen works as well.")},
    {TR_NOOP(L"Check the rows"),
     TR_NOOP(L"When the list is read, click the line at the foot of the window. Every row is shown with its part of the "
     L"picture. Click a value to correct it.")},
    {TR_NOOP(L"Send"),
     TR_NOOP(L"Nothing is sent until you click Send. A report carries the values you checked, the picture and your UEX "
     L"name, and other datarunners can see it."),
     TR_NOOP(L"A list read for sure while you held it still goes to UEX by itself; Print Screen pictures and anything "
     L"unsure wait for your Send. A report carries the values, the picture and your UEX name, and other "
     L"datarunners can see it.")},
};
constexpr int INTRO_STEP_COUNT = (int)(sizeof(INTRO_STEPS) / sizeof(INTRO_STEPS[0]));

// A step's words as the switch for sending without a click has them
const wchar_t* introText(int i, bool automatic) {
    return automatic && tr(INTRO_STEPS[i].automatic) ? tr(INTRO_STEPS[i].automatic) : tr(INTRO_STEPS[i].text);
}

}  // namespace

int MinerGUI::introReadMs(size_t characters) {
    return std::clamp(2000 + 30 * (int)characters, 4500, 8000);
}

MinerGUI::IntroAt MinerGUI::introAt(long long ms, const std::vector<int>& reads) {
    IntroAt at;
    const int n = (int)reads.size();
    long long t = (std::max)(0LL, ms), begun = 0;
    for (int i = 0; i < n; i++) {
        // the last one, reached: it stays, and nothing moves on any more
        if (i == n - 1) {
            at.step = i;
            at.done = true;
            return at;
        }
        // being read...
        if (t < reads[(size_t)i]) {
            at.step = i;
            at.nextMs = begun + reads[(size_t)i];
            return at;
        }
        t -= reads[(size_t)i];
        begun += reads[(size_t)i];
        // ...then moving on to the next
        if (t < INTRO_MOVE_MS) {
            at.step = i + 1;
            at.from = i;
            at.move = (float)t / (float)INTRO_MOVE_MS;
            at.nextMs = (std::max)(0LL, ms) + 16;
            return at;
        }
        t -= INTRO_MOVE_MS;
        begun += INTRO_MOVE_MS;
    }
    at.done = true;
    return at;
}

// each step's reading time, the first one's with the moment it takes to look up
static std::vector<int> introReads(bool automatic) {
    std::vector<int> reads;
    for (int i = 0; i < INTRO_STEP_COUNT; i++) {
        const size_t length = wcslen(tr(INTRO_STEPS[i].heading)) + wcslen(introText(i, automatic));
        reads.push_back(MinerGUI::introReadMs(length) + (i == 0 ? MinerGUI::INTRO_LEAD_MS : 0));
    }
    return reads;
}

void MinerGUI::showDatarunnerIntro(bool on) {
    if (on) {
        drIntro_ = true;
        drIntroTicked_ = uexAccount_.introOff;
        drIntroAuto_ = true;
        drIntroStart_ = std::chrono::steady_clock::now();
        drIntroAtMs_ = -1;
        drIntroScroll_ = 0.0f;
        drIntroLit_ = 0;
        drIntroTick();
    } else if (drIntro_) {
        drIntro_ = false;
        drIntroAuto_ = false;
        drIntroAtMs_ = -1;
        if (hwnd_) KillTimer(hwnd_, TIMER_DR_INTRO);
        // the box as it was left, kept by the application
        if (drIntroTicked_ != uexAccount_.introOff && onUexAccount_) onUexAccount_(drIntroTicked_ ? 8 : 9, "");
    }
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::stopDatarunnerIntro() {
    if (!drIntroAuto_) return;
    drIntroAuto_ = false;
    if (hwnd_) KillTimer(hwnd_, TIMER_DR_INTRO);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

// The clock looked at: drawn anew, and woken again when the next change is
// due - every frame while a step moves up, once a step while it is read
void MinerGUI::drIntroTick() {
    if (!hwnd_) return;
    KillTimer(hwnd_, TIMER_DR_INTRO);
    if (!drIntro_ || !drIntroAuto_) return;
    const long long ms = (long long)std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::steady_clock::now() - drIntroStart_)
                             .count();
    const IntroAt at = introAt(ms, introReads(uexAccount_.datarunnerAuto));
    InvalidateRect(hwnd_, nullptr, FALSE);
    if (at.done) return;   // (the paint lets go of it once it is at the end)
    SetTimer(hwnd_, TIMER_DR_INTRO, (UINT)(std::max)(16LL, at.nextMs - ms), nullptr);
}

void MinerGUI::datarunnerIntroForShot(int step, bool ticked) {
    if (!datarunnerOpen_) showDatarunner(true, true);
    showDatarunnerIntro(true);
    if (hwnd_) KillTimer(hwnd_, TIMER_DR_INTRO);
    drIntroAuto_ = false;
    long long ms = 0;
    const std::vector<int> reads = introReads(uexAccount_.datarunnerAuto);
    if (step < 0) {
        ms = 3600000LL;
    } else {
        for (int k = 0; k < step && k < (int)reads.size(); k++) ms += reads[(size_t)k] + INTRO_MOVE_MS;
    }
    drIntroAtMs_ = ms;
    drIntroTicked_ = ticked;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::closeDatarunnerIntroForShot() {
    drIntroTicked_ = uexAccount_.introOff;
    showDatarunnerIntro(false);
}

void MinerGUI::showUexAccountCard() {
    uexWelcome_.welcome = false;
    uexWelcome_.step = 1;
    uexWelcome_.keyChangesAtPaste = -1;
    buttonsUnderCard(true);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, TRUE);
}

void MinerGUI::drawDatarunnerIntro(Gdiplus::Graphics& g, int cw, int ch) {
    Gdiplus::Font markFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font headFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font stepFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font textFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font btnFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font strongFont(&markFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT), dimBrush(COL_TEXT_DIM), faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT), greenBrush(COL_GREEN);
    Gdiplus::StringFormat rightLine;
    rightLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    rightLine.SetAlignment(Gdiplus::StringAlignmentFar);
    rightLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    Gdiplus::StringFormat middleLeft;
    middleLeft.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    middleLeft.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    Gdiplus::StringFormat centred;
    centred.SetAlignment(Gdiplus::StringAlignmentCenter);
    centred.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    const POINT hover = hoverMain_;
    auto measure = [&](const std::wstring& text, const Gdiplus::Font& font) {
        Gdiplus::RectF room;
        g.MeasureString(text.c_str(), -1, &font, Gdiplus::PointF(0, 0), &room);
        return room.Width;
    };

    // The card the page's is, with its title, and what this is
    const float cardX = scaleF(8), cardY = scaleF(8);
    drRect_ = Gdiplus::RectF(cardX, cardY, (float)cw - 2 * cardX, (float)ch - 2 * cardY);
    refplanGlassPane(g, drRect_, scaleF(R_CARD), scaleF(18), COL_CARD);
    const float left = cardX + scaleF(14), width = drRect_.Width - 2 * scaleF(14), right = left + width;
    float y = cardY + scaleF(12);
    g.DrawString(tr(L"UEX DATARUNNER"), -1, &markFont, Gdiplus::PointF(left, y), &textBrush);
    g.DrawString(tr(L"Esc to close"), -1, &headFont, Gdiplus::RectF(left, y, width, scaleF(24)), &rightLine, &faintBrush);
    y += scaleF(32);
    g.DrawString(tr(L"HOW IT WORKS"), -1, &headFont, Gdiplus::PointF(left, y), &dimBrush);
    y += scaleF(26);
    const float viewTop = y;

    // The foot: the box on the left, the ways on the right - the box on a
    // line of its own where both do not fit on one
    const float bh = scaleF(30), gap = scaleF(10);
    const std::wstring tickWords = tr(L"Don\u2019t show next time");
    const std::wstring uexWords = uexAccount_.keyEnd.empty() ? tr(L"Connect UEX") : tr(L"UEX account");
    const float boxS = scaleF(11), pad = scaleF(10);
    const float tickW = pad + boxS + scaleF(7) + measure(tickWords, btnFont) + pad;
    const float uexW = measure(uexWords, btnFont) + scaleF(32);
    const float closeW = scaleF(96);
    const bool oneLine = tickW + gap + uexW + gap + closeW <= width;
    const float buttonsY = drRect_.GetBottom() - scaleF(14) - bh;
    const float tickY = oneLine ? buttonsY : buttonsY - gap - bh;
    const Gdiplus::RectF closeBox(right - closeW, buttonsY, closeW, bh);
    const Gdiplus::RectF uexBox(closeBox.X - gap - uexW, buttonsY, uexW, bh);
    const Gdiplus::RectF tickBox(left, tickY, tickW, bh);
    hairline(g, left, tickY - scaleF(12), right);
    const float viewBottom = tickY - scaleF(20);
    drawButton(g, closeBox, tr(L"Close"), btnFont, ButtonKind::Primary, isHot(hover, closeBox), scaleF(R_CONTROL));
    drHits_.push_back({closeBox, 32, -1, 0});
    drawButton(g, uexBox, uexWords.c_str(), btnFont, ButtonKind::Secondary, isHot(hover, uexBox), scaleF(R_CONTROL));
    drHits_.push_back({uexBox, 31, -1, 0});
    {
        // the box, as the Blueprints window has its
        const bool hot = isHot(hover, tickBox);
        drawButton(g, tickBox, L"", btnFont, ButtonKind::Secondary, hot, scaleF(R_CONTROL));
        const Gdiplus::RectF box(tickBox.X + pad, tickBox.Y + (bh - boxS) / 2.0f, boxS, boxS);
        if (drIntroTicked_) {
            fillRoundRect(g, box, scaleF(2), COL_ACCENT);
            Gdiplus::Pen tick(COL_ACCENT_INK, scaleF(1.8f));
            g.DrawLine(&tick, box.X + scaleF(2.5f), box.Y + scaleF(5.5f), box.X + scaleF(4.5f), box.Y + scaleF(8));
            g.DrawLine(&tick, box.X + scaleF(4.5f), box.Y + scaleF(8), box.X + scaleF(8.5f), box.Y + scaleF(3));
        } else {
            strokeRoundRect(g, box, scaleF(2), hot ? COL_TEXT_DIM : COL_TEXT_FAINT);
        }
        Gdiplus::SolidBrush ink(hot ? COL_TEXT : tint(COL_TEXT, 215));
        g.DrawString(tickWords.c_str(), -1, &btnFont,
                     Gdiplus::RectF(box.GetRight() + scaleF(7), tickBox.Y, tickBox.GetRight() - box.GetRight(), bh),
                     &middleLeft, &ink);
        drHits_.push_back({tickBox, 30, -1, 0});
    }

    // What goes with each step, under its words: the buttons it names as
    // the app draws them, the game's terminal, a row being checked. Its
    // height, and drawn where `draw` says so. Measuring, it notes where its
    // texts and buttons stand in the steps (`bands`, with the numbers,
    // headings and lines): the view shows each whole or not at all.
    const float numD = scaleF(24);
    const float textLeft = left + numD + scaleF(12);
    const float textW = right - textLeft;
    std::vector<std::pair<float, float>> bands;
    const auto lineHeight = [&](const Gdiplus::Font& font) {
        Gdiplus::RectF one;
        g.MeasureString(tr(L"Ag"), -1, &font, Gdiplus::PointF(0, 0), &one);
        return one.Height;
    };
    const float textLineH = lineHeight(textFont), strongLineH = lineHeight(strongFont);
    // A text broken by fitLines (at GDI+'s widths, so the Linux build breaks
    // where Windows does), drawn a line at a time: a line the view's edge
    // would cut is left out whole
    const auto linesOf = [](const std::wstring& text) {
        std::vector<std::wstring> lines;
        for (size_t from = 0;;) {
            const size_t at = text.find(L'\n', from);
            lines.push_back(text.substr(from, at == std::wstring::npos ? std::wstring::npos : at - from));
            if (at == std::wstring::npos) break;
            from = at + 1;
        }
        return lines;
    };
    Gdiplus::StringFormat plainLines;
    plainLines.SetTrimming(Gdiplus::StringTrimmingNone);
    const auto drawLines = [&](const std::vector<std::wstring>& lines, const Gdiplus::Font& font, float lineH, float x,
                               float y, const Gdiplus::Brush& brush) {
        for (size_t k = 0; k < lines.size(); k++) {
            g.DrawString(lines[k].c_str(), -1, &font,
                         Gdiplus::RectF(x, y + (float)k * lineH, textW, lineH + scaleF(2)), &plainLines, &brush);
        }
    };
    struct Fit {
        float w, h;
    };
    const auto sized = [&](Gdiplus::Bitmap* picture, float natural) {
        // a picture at its own size (`natural` of its pixels a point), no wider than the words
        if (!picture) return Fit{0.0f, 0.0f};
        const float w = (std::min)(textW, scaleF((float)picture->GetWidth() * natural));
        return Fit{w, w * (float)picture->GetHeight() / (float)picture->GetWidth()};
    };
    Gdiplus::Bitmap* terminal = carriedPicture("INTRO_TERMINAL", drIntroShots_[0]);
    Gdiplus::Bitmap* rowShot = carriedPicture("INTRO_ROW", drIntroShots_[1]);
    const auto visual = [&](int i, float vx, float vy, bool draw) -> float {
        const auto band = [&](float top, float height) {
            if (!draw) bands.push_back({top, top + height});
        };
        const auto button = [&](const wchar_t* label, float bx, float by2, ButtonKind kind) {
            const float bw = (std::max)(scaleF(96), measure(label, btnFont) + scaleF(32));
            if (draw) drawButton(g, Gdiplus::RectF(bx, by2, bw, bh), label, btnFont, kind, false, scaleF(R_CONTROL));
            band(by2, bh);
            return bw;
        };
        switch (i) {
            case 0: {
                const float w = button(tr(L"Get key"), vx, vy, ButtonKind::Secondary);
                button(tr(L"Paste key"), vx + w + gap, vy, ButtonKind::Secondary);
                return bh;
            }
            case 1: {
                if (draw) {
                    const std::wstring heading = tr(L"UEX DATARUNNER");
                    g.DrawString(heading.c_str(), -1, &btnFont, Gdiplus::PointF(vx, vy), &textBrush);
                    g.DrawString(tr(L"  \u00B7  OFF"), -1, &btnFont, Gdiplus::PointF(vx + measure(heading, btnFont), vy),
                                 &faintBrush);
                }
                band(vy, lineHeight(btnFont));
                const float w = button(tr(L"Turn on"), vx, vy + scaleF(24), ButtonKind::Primary);
                button(tr(L"Sign up on UEX"), vx + w + gap, vy + scaleF(24), ButtonKind::Secondary);
                return scaleF(24) + bh;
            }
            case 2: {
                const Fit s = sized(terminal, 0.68f);
                const float lineY = vy + (s.h > 0 ? s.h + scaleF(8) : 0.0f);
                // the foot's line as it reads then, broken where its parts meet
                const Fitted line = fitLines(g, datarunnerFootWords(true, 0, 4, 14), strongFont, textW);
                const std::vector<std::wstring> lines = linesOf(line.text);
                if (draw) {
                    if (terminal) {
                        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
                        g.DrawImage(terminal, Gdiplus::RectF(vx, vy, s.w, s.h));
                    }
                    drawLines(lines, strongFont, strongLineH, vx, lineY + scaleF(1), accentBrush);
                }
                for (size_t k = 0; k < lines.size(); k++) {
                    band(lineY + scaleF(1) + (float)k * strongLineH, strongLineH);
                }
                return lineY - vy + scaleF(18) + line.more;
            }
            case 3: {
                const Fit s = sized(rowShot, 1.0f);
                if (draw && rowShot) {
                    g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
                    g.DrawImage(rowShot, Gdiplus::RectF(vx, vy, s.w, s.h));
                }
                return s.h;
            }
            default: {
                if (draw) {
                    g.DrawString(tr(L"READY - Click Send to report 3 rows to UEX"), -1, &textFont,
                                 Gdiplus::RectF(vx, vy, textW, scaleF(18)), &middleLeft, &greenBrush);
                }
                band(vy, scaleF(18));
                button(tr(L"Send"), vx, vy + scaleF(26), ButtonKind::Primary);
                return scaleF(26) + bh;
            }
        }
    };

    // Laid out first, so the view knows where each step stands
    struct Laid {
        float top, height;
        std::vector<std::wstring> lines;   // its words, a line each
    };
    std::vector<Laid> laid;
    float contentY = 0.0f;
    const float between = scaleF(28);
    for (int i = 0; i < INTRO_STEP_COUNT; i++) {
        Laid l{contentY, 0.0f, linesOf(fitLines(g, introText(i, uexAccount_.datarunnerAuto), textFont, textW).text)};
        bands.push_back({contentY, contentY + numD});   // its number and heading
        float y = contentY + numD + scaleF(6);
        for (size_t k = 0; k < l.lines.size(); k++) {
            bands.push_back({y + (float)k * textLineH, y + (float)(k + 1) * textLineH});
        }
        y += (float)l.lines.size() * textLineH + scaleF(10);
        y += visual(i, textLeft, y, false);
        l.height = y - contentY;
        laid.push_back(std::move(l));
        contentY = y + between;
    }
    const float content = contentY - between;
    const float view = (std::max)(scaleF(40), viewBottom - viewTop);
    const float most = (std::max)(0.0f, content - view);
    const auto target = [&](int i) { return std::clamp(laid[(size_t)i].top - scaleF(4), 0.0f, most); };

    // Where it stands: by the clock while it runs by itself (or where a
    // picture of it says), else where the wheel left it. Only the step
    // being read is lit while it runs; at the end and by hand all are.
    std::vector<float> lit(INTRO_STEP_COUNT, 1.0f);
    if (drIntroAuto_ || drIntroAtMs_ >= 0) {
        const long long ms =
            drIntroAtMs_ >= 0 ? drIntroAtMs_
                              : (long long)std::chrono::duration_cast<std::chrono::milliseconds>(
                                    std::chrono::steady_clock::now() - drIntroStart_)
                                    .count();
        const IntroAt at = introAt(ms, introReads(uexAccount_.datarunnerAuto));
        const float eased = at.from >= 0 ? at.move * at.move * (3.0f - 2.0f * at.move) : 1.0f;
        drIntroScroll_ = at.from >= 0 ? target(at.from) + (target(at.step) - target(at.from)) * eased : target(at.step);
        drIntroLit_ = at.step;
        if (!at.done) {
            std::fill(lit.begin(), lit.end(), 0.0f);
            lit[(size_t)at.step] = eased;
            if (at.from >= 0) lit[(size_t)at.from] = 1.0f - eased;
        } else if (drIntroAuto_) {
            drIntroAuto_ = false;   // at the end: from here on by hand
        }
    }
    drIntroScroll_ = std::clamp(drIntroScroll_, 0.0f, most);
    drIntroView_ = view;
    drIntroContent_ = content;
    drIntroTops_.clear();
    for (const Laid& l : laid) drIntroTops_.push_back(l.top);

    // ...and drawn, inside their view. It ends on whole pixels, and before a
    // line, a button or a heading its edge would cut by more than a pixel -
    // short of the pixel that one's smoothed edge would show in.
    const float onPage = viewTop - drIntroScroll_;
    float clipTop = std::round(viewTop), clipBottom = std::round(viewTop + view);
    for (bool moved = true; moved;) {
        moved = false;
        for (const auto& [bandTop, bandBottom] : bands) {
            const float y0 = onPage + bandTop, y1 = onPage + bandBottom;
            if (y0 < clipTop - 1.0f && y1 > clipTop) {
                clipTop = std::ceil(y1);
                moved = true;
            }
            if (y1 > clipBottom + 1.0f && y0 < clipBottom) {
                clipBottom = std::floor(y0);
                moved = true;
            }
        }
    }
    const Gdiplus::GraphicsState outside = g.Save();
    g.SetClip(Gdiplus::RectF(drRect_.X, clipTop, drRect_.Width, (std::max)(0.0f, clipBottom - clipTop)));
    for (int i = 0; i < INTRO_STEP_COUNT; i++) {
        const Laid& l = laid[(size_t)i];
        const float top = viewTop + l.top - drIntroScroll_;
        if (top > viewTop + view || top + l.height < viewTop) continue;
        const bool on = lit[(size_t)i] > 0.5f;
        const Gdiplus::RectF disc(left, top, numD, numD);
        Gdiplus::SolidBrush discBrush(on ? COL_ACCENT : tint(COL_TEXT, 26));
        g.FillEllipse(&discBrush, disc);
        Gdiplus::SolidBrush numberInk(on ? COL_ACCENT_INK : COL_TEXT_DIM);
        g.DrawString(std::to_wstring(i + 1).c_str(), -1, &btnFont, disc, &centred, &numberInk);
        g.DrawString(tr(INTRO_STEPS[i].heading), -1, &stepFont, Gdiplus::RectF(textLeft, top, textW, numD), &middleLeft,
                     &textBrush);
        float sy = top + numD + scaleF(6);
        drawLines(l.lines, textFont, textLineH, textLeft, sy, dimBrush);
        sy += (float)l.lines.size() * textLineH + scaleF(10);
        visual(i, textLeft, sy, true);
        // the steps not being read, faded
        if (lit[(size_t)i] < 1.0f) {
            Gdiplus::SolidBrush veil(tint(COL_CARD, (int)std::lround(170.0f * (1.0f - lit[(size_t)i]))));
            g.FillRectangle(&veil, Gdiplus::RectF(drRect_.X, top - scaleF(8), drRect_.Width, l.height + scaleF(16)));
        }
        // a click on a step: read on by hand
        const float hitTop = (std::max)(top, viewTop), hitBottom = (std::min)(top + l.height, viewTop + view);
        if (hitBottom > hitTop) drHits_.push_back({Gdiplus::RectF(left, hitTop, width, hitBottom - hitTop), 33, i, 0});
    }
    g.Restore(outside);
}

void MinerGUI::openDatarunnerForShot(int index, int kind, int row, const std::wstring& entry) {
    if (index < 0 || index >= (int)datarunner_.shots.size()) {
        showDatarunner(false);
        return;
    }
    if (!datarunnerOpen_) showDatarunner(true);
    drIndex_ = index;
    endDatarunnerEdit();
    const int id = datarunner_.shots[index]->id;
    if (kind == 6 || kind == 7) {
        drEditRow_ = row;
        drEditField_ = kind;
        drEditShot_ = id;
        drEntry_ = entry;
    } else if (kind == 5 || kind == 8 || kind == 9) {
        drListKind_ = kind;
        drListRow_ = row;
        drListShot_ = id;
        drFilter_ = entry;
    }
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::datarunnerDo(int action, int shot, int row, int value) {
    if (drIndex_ < 0 || drIndex_ >= (int)datarunner_.shots.size() || !onDatarunner_) return;
    // (the application answers with the pictures anew: nothing of the old
    // ones is held across this)
    onDatarunner_(action, shot != 0 ? shot : datarunner_.shots[drIndex_]->id, row, value);
}

void MinerGUI::endDatarunnerEdit() {
    drEditRow_ = -1;
    drEditField_ = 0;
    drEditShot_ = 0;
    drEntry_.clear();
    drListKind_ = 0;
    drListRow_ = -1;
    drListShot_ = 0;
    drFilter_.clear();
}

// A figure typed into a value: kept. Nothing typed keeps the value as it
// stands - looked at and found right.
void MinerGUI::commitDatarunnerEdit() {
    const Datarunner::Shot* shot = nullptr;
    for (const auto& one : datarunner_.shots) {
        if (one->id == drEditShot_) shot = one.get();
    }
    if (drEditRow_ < 0 || !shot) {
        endDatarunnerEdit();
        return;
    }
    const int row = drEditRow_, field = drEditField_, id = drEditShot_;
    const std::wstring entry = drEntry_;
    endDatarunnerEdit();
    if (row >= (int)shot->rows.size()) return;
    long long value = field == 6 ? shot->rows[row].stock : shot->rows[row].price;
    if (!entry.empty()) value = std::wcstoll(entry.c_str(), nullptr, 10);
    if (value < 0 || value > 2000000000LL) return;
    datarunnerDo(field, id, row, (int)value);
}

// What a dropped list offers: the game's words for the stock's level; UEX's
// commodities nearest the name read, or those with the letters typed; the
// terminals the picture can be of, or every one with the letters typed
std::vector<std::pair<std::wstring, int>> MinerGUI::datarunnerListEntries() const {
    std::vector<std::pair<std::wstring, int>> entries;
    if (drIndex_ < 0 || drIndex_ >= (int)datarunner_.shots.size()) return entries;
    // the row's picture; the terminals: those of a picture of the visit
    // that has some
    const Datarunner::Shot* listed = datarunner_.shots[drIndex_].get();
    for (const auto& one : datarunner_.shots) {
        if (one->id == drListShot_) listed = one.get();
    }
    if (drListKind_ == 9) {
        const auto visits = datarunnerVisits();
        for (size_t i : visits[datarunnerVisitAt(visits)]) {
            if (!datarunner_.shots[i]->terminals.empty()) {
                listed = datarunner_.shots[i].get();
                break;
            }
        }
    }
    const Datarunner::Shot& shot = *listed;
    auto folded = [](const std::wstring& s) {
        std::wstring out;
        for (wchar_t c : s) {
            if (std::iswalnum(c)) out += (wchar_t)std::towupper(c);
        }
        return out;
    };
    const std::wstring typed = folded(drFilter_);
    constexpr size_t SHOWN = 8;
    if (drListKind_ == 5) {
        for (int level = 7; level >= 1; level--) entries.push_back({shownW(commodityLevelWords(level)), level});
    } else if (drListKind_ == 8 && datarunner_.commodities) {
        if (typed.empty() && drListRow_ >= 0 && drListRow_ < (int)shot.rows.size()) {
            for (const auto& [name, id] : Datarunner::nearestCommodities(shot.rows[drListRow_].read, *datarunner_.commodities, SHOWN)) {
                entries.push_back({toW(name), id});
            }
        } else {
            for (const auto& [name, id] : *datarunner_.commodities) {
                if (entries.size() >= SHOWN) break;
                if (folded(toW(name)).find(typed) != std::wstring::npos) entries.push_back({toW(name), id});
            }
        }
    } else if (drListKind_ == 9) {
        if (typed.empty() && !shot.terminals.empty()) {
            for (const auto& [id, name] : shot.terminals) entries.push_back({toW(name), id});
        } else if (datarunner_.terminals) {
            for (const auto& [id, name] : *datarunner_.terminals) {
                if (entries.size() >= SHOWN) break;
                if (folded(toW(name)).find(typed) != std::wstring::npos) entries.push_back({toW(name), id});
            }
        }
    }
    return entries;
}

// A row's piece of the picture, at the size it is drawn: brought down with
// OpenCV's area filter, as GDI+ and the Linux build's painter would blur it
Gdiplus::Bitmap* MinerGUI::datarunnerSnippet(const Datarunner::Shot& shot, size_t row, int w, int h) {
    if (row >= shot.rows.size() || shot.rows[row].snippet.empty() || w < 4 || h < 4) return nullptr;
    const std::string key = std::to_string(shot.id) + ":" + std::to_string(row) + ":" + std::to_string(w) + "x" +
                            std::to_string(h);
    const auto found = drSnippets_.find(key);
    if (found != drSnippets_.end()) return found->second.get();
    if (drSnippets_.size() > 400) drSnippets_.clear();   // a window dragged through many sizes
    cv::Mat sized, bgra;
    cv::resize(shot.rows[row].snippet, sized, cv::Size(w, h), 0, 0, cv::INTER_AREA);
    cv::cvtColor(sized, bgra, cv::COLOR_BGR2BGRA);   // opaque, so plain and premultiplied are one
    auto picture = std::make_unique<Gdiplus::Bitmap>(w, h, PixelFormat32bppPARGB);
    Gdiplus::Rect all(0, 0, w, h);
    Gdiplus::BitmapData bits;
    if (picture->LockBits(&all, Gdiplus::ImageLockModeWrite, PixelFormat32bppPARGB, &bits) != Gdiplus::Ok) return nullptr;
    for (int y = 0; y < h; y++) {
        std::memcpy(static_cast<BYTE*>(bits.Scan0) + (ptrdiff_t)y * bits.Stride, bgra.ptr(y), (size_t)w * 4);
    }
    picture->UnlockBits(&bits);
    Gdiplus::Bitmap* kept = picture.get();
    drSnippets_[key] = std::move(picture);
    return kept;
}

bool MinerGUI::datarunnerChar(wchar_t c) {
    // its introduction: Esc puts it away and leaves the page; any other key
    // takes over from it
    if (drIntro_) {
        if (c == VK_ESCAPE) showDatarunnerIntro(false);
        else stopDatarunnerIntro();
        return true;
    }
    if (drEditRow_ >= 0) {
        if (c == VK_RETURN || c == VK_TAB) {
            commitDatarunnerEdit();
        } else if (c == VK_ESCAPE) {
            endDatarunnerEdit();
        } else if (c == VK_BACK) {
            if (!drEntry_.empty()) drEntry_.pop_back();
        } else if (c >= L'0' && c <= L'9' && drEntry_.size() < 9) {
            drEntry_ += c;
        }
    } else if (drListKind_ != 0) {
        if (c == VK_ESCAPE) {
            endDatarunnerEdit();
        } else if (c == VK_RETURN) {
            // the first one offered
            const auto entries = datarunnerListEntries();
            const int kind = drListKind_, row = drListRow_, shot = drListShot_;
            endDatarunnerEdit();
            if (!entries.empty()) datarunnerDo(kind == 5 ? 5 : kind == 8 ? 8 : 9, shot, row, entries.front().second);
        } else if (drListKind_ == 5 && c >= L'1' && c <= L'7') {
            const int row = drListRow_, shot = drListShot_;
            endDatarunnerEdit();
            datarunnerDo(5, shot, row, c - L'0');
        } else if (drListKind_ != 5 && c == VK_BACK) {
            if (!drFilter_.empty()) drFilter_.pop_back();
        } else if (drListKind_ != 5 && c >= L' ' && drFilter_.size() < 32) {
            drFilter_ += c;
        }
    } else if (c == VK_ESCAPE) {
        showDatarunner(false);
    }
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
    return true;
}

void MinerGUI::pressDatarunner(const DrHit& hit, HWND owner) {
    // a figure being typed is kept by a click anywhere else
    if (drEditRow_ >= 0 && !((hit.kind == 9 || hit.kind == 10) && hit.row == drEditRow_ && hit.shot == drEditShot_)) {
        commitDatarunnerEdit();
    }
    if (hit.kind != 14) {
        drListKind_ = 0;
        drListRow_ = -1;
        drListShot_ = 0;
        drFilter_.clear();
    }
    switch (hit.kind) {
        case 1:   // Send: the visit
            datarunnerDo(1, 0, -1, 0);
            break;
        case 2:   // Discard, or Close once sent: the visit
            datarunnerDo(2, 0, -1, 0);
            break;
        case 3:   // Back, Next: the visit before or after it
        case 4: {
            const auto visits = datarunnerVisits();
            const size_t at = datarunnerVisitAt(visits);
            if (hit.kind == 3 && at > 0) drIndex_ = (int)visits[at - 1].front();
            if (hit.kind == 4 && at + 1 < visits.size()) drIndex_ = (int)visits[at + 1].front();
            drScroll_ = 0;
            endDatarunnerEdit();
            break;
        }
        case 5:   // Remove, Restore
            datarunnerDo(3, hit.shot, hit.row, 0);
            break;
        case 6:   // Confirm
            datarunnerDo(4, hit.shot, hit.row, 0);
            break;
        case 7:   // the commodity: picked from UEX's
            drListKind_ = 8;
            drListRow_ = hit.row;
            drListShot_ = hit.shot;
            break;
        case 8:   // the level: picked from the game's words
            drListKind_ = 5;
            drListRow_ = hit.row;
            drListShot_ = hit.shot;
            break;
        case 9:   // the stock and the price: typed
        case 10:
            if (drEditRow_ != hit.row || drEditShot_ != hit.shot || drEditField_ != (hit.kind == 9 ? 6 : 7)) {
                drEditRow_ = hit.row;
                drEditField_ = hit.kind == 9 ? 6 : 7;
                drEditShot_ = hit.shot;
                drEntry_.clear();
            }
            break;
        case 11:  // the terminal: one of those it can be, or any - the visit's
            drListKind_ = 9;
            drListRow_ = -1;
            drListShot_ = 0;
            break;
        case 12:  // BUY, SELL: for the visit's pictures of that list
        case 13:
            datarunnerDo(10, hit.shot, -1, hit.kind == 12 ? 1 : 2);
            break;
        case 14: {  // a list's entry
            const int kind = drListKind_, row = drListRow_, shot = drListShot_;
            endDatarunnerEdit();
            datarunnerDo(kind == 5 ? 5 : kind == 8 ? 8 : 9, shot, row, hit.value);
            break;
        }
        case 15:  // UEX's page for becoming a datarunner
            ShellExecuteW(owner, L"open", L"https://uexcorp.space/data/signup", nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case 16:  // a picture, whole, in the player's own viewer: the game's, or Bedrock's own where the game's was
                  // black - the card's, or that of the row clicked
            for (const auto& one : datarunner_.shots) {
                if (one->id != hit.shot) continue;
                const std::filesystem::path& picture = one->shown.empty() ? one->file : one->shown;
                if (!picture.empty()) {
                    ShellExecuteW(owner, L"open", picture.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                }
            }
            break;
        // ...and its introduction
        case 30:  // Don't show next time
            drIntroTicked_ = !drIntroTicked_;
            break;
        case 31:  // Connect UEX, UEX account: the account card over it
            stopDatarunnerIntro();
            showUexAccountCard();
            break;
        case 32:  // Close: the page under it
            showDatarunnerIntro(false);
            break;
        case 33:  // a step: read on from there by hand
            stopDatarunnerIntro();
            drIntroLit_ = hit.row;
            break;
        case 34:  // How it works, from the page
            showDatarunnerIntro(true);
            break;
        default:
            break;
    }
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::drawDatarunnerCard(Gdiplus::Graphics& g, int cw, int ch) {
    drHits_.clear();
    drRect_ = drRows_ = drList_ = Gdiplus::RectF();
    if (drIntro_) {
        drawDatarunnerIntro(g, cw, ch);
        return;
    }
    // Beside "Esc to close" on both cards: the way to the introduction
    const auto introLink = [&](const Gdiplus::Font& font, float left, float y, float width) {
        Gdiplus::RectF esc, words;
        g.MeasureString(tr(L"Esc to close"), -1, &font, Gdiplus::PointF(0, 0), &esc);
        g.MeasureString(tr(L"How it works"), -1, &font, Gdiplus::PointF(0, 0), &words);
        const Gdiplus::RectF at(left + width - esc.Width - scaleF(16) - words.Width, y, words.Width + scaleF(2),
                                scaleF(24));
        Gdiplus::StringFormat middle;
        middle.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        middle.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        Gdiplus::SolidBrush linkBrush(isHot(hoverMain_, at) ? COL_ACCENT_HI : COL_ACCENT);
        g.DrawString(tr(L"How it works"), -1, &font, at, &middle, &linkBrush);
        drHits_.push_back({at, 34, -1, 0});
    };
    if (datarunner_.shots.empty()) {
        // the rail's page with no picture waiting: the card, saying so
        Gdiplus::Font markFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font headFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::SolidBrush textBrush(COL_TEXT), dimBrush(COL_TEXT_DIM), faintBrush(COL_TEXT_FAINT);
        Gdiplus::StringFormat rightLine;
        rightLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        rightLine.SetAlignment(Gdiplus::StringAlignmentFar);
        rightLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        const float cardX = scaleF(8), cardY = scaleF(8);
        drRect_ = Gdiplus::RectF(cardX, cardY, (float)cw - 2 * cardX, (float)ch - 2 * cardY);
        refplanGlassPane(g, drRect_, scaleF(R_CARD), scaleF(18), COL_CARD);
        const float left = cardX + scaleF(14), width = drRect_.Width - 2 * scaleF(14);
        const float y = cardY + scaleF(12);
        g.DrawString(tr(L"UEX DATARUNNER"), -1, &markFont, Gdiplus::PointF(left, y), &textBrush);
        g.DrawString(tr(L"Esc to close"), -1, &headFont, Gdiplus::RectF(left, y, width, scaleF(24)), &rightLine,
                     &faintBrush);
        introLink(headFont, left, y, width);
        g.DrawString(tr(L"NO TERMINAL SCREENSHOTS TO CHECK"), -1, &headFont, Gdiplus::PointF(left, y + scaleF(32)),
                     &dimBrush);
        return;
    }
    if (drIndex_ < 0 || drIndex_ >= (int)datarunner_.shots.size()) drIndex_ = 0;
    using State = Datarunner::Shot::State;
    // The visit on the card: its pictures, oldest first, as one report
    const std::vector<std::vector<size_t>> visits = datarunnerVisits();
    const size_t visitAt = datarunnerVisitAt(visits);
    const std::vector<size_t>& visit = visits[visitAt];
    const std::vector<int> noHolds;
    auto blockedOf = [&](size_t i) { return i < datarunner_.blocked.size() ? datarunner_.blocked[i] : std::string(); };
    auto holdsOf = [&](size_t i) -> const std::vector<int>& {
        return i < datarunner_.holds.size() ? datarunner_.holds[i] : noHolds;
    };
    auto isOpen = [](const Datarunner::Shot& s) { return s.state != State::Sending && s.state != State::Sent; };
    // ...a picture's rows that go with Send: neither removed nor on UEX already
    auto toSendOf = [&](size_t i) {
        const Datarunner::Shot& s = *datarunner_.shots[i];
        const std::vector<int>& holds = holdsOf(i);
        int count = 0;
        for (size_t r = 0; r < s.rows.size(); r++) {
            if (!s.rows[r].removed && (r >= holds.size() || holds[r] != (int)Datarunner::Hold::Sent)) count++;
        }
        return count;
    };
    bool anyOpen = false, sending = false, sent = true;
    for (size_t i : visit) {
        const Datarunner::Shot& s = *datarunner_.shots[i];
        anyOpen = anyOpen || isOpen(s);
        sending = sending || s.state == State::Sending;
        sent = sent && s.state == State::Sent;
    }
    const long long now = (long long)std::time(nullptr);
    const POINT hover = hoverMain_;

    Gdiplus::Font markFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font headFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font textFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font chipFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font btnFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font rowBtnFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT), dimBrush(COL_TEXT_DIM), faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush greenBrush(COL_GREEN), yellowBrush(COL_YELLOW), redBrush(COL_RED);
    Gdiplus::StringFormat oneLine;
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    oneLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    Gdiplus::StringFormat rightLine;
    rightLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    rightLine.SetAlignment(Gdiplus::StringAlignmentFar);
    rightLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);

    // The whole window, but for a rim: the rows want the room
    const float cardX = scaleF(8), cardY = scaleF(8);
    const float cardW = (float)cw - 2 * cardX, cardH = (float)ch - 2 * cardY;
    drRect_ = Gdiplus::RectF(cardX, cardY, cardW, cardH);
    refplanGlassPane(g, drRect_, scaleF(R_CARD), scaleF(18), COL_CARD);
    const float left = cardX + scaleF(14);
    const float width = cardW - 2 * scaleF(14);
    auto measure = [&](const std::wstring& text, const Gdiplus::Font& font) {
        Gdiplus::RectF room;
        g.MeasureString(text.c_str(), -1, &font, Gdiplus::PointF(0, 0), &room);
        return room.Width;
    };
    auto button = [&](const wchar_t* label, float x, float top, float w, float h, const Gdiplus::Font& font,
                      ButtonKind kind, int hitKind, int row, int shot = 0) {
        const Gdiplus::RectF box(x, top, w, h);
        drawButton(g, box, label, font, kind, hitKind > 0 && isHot(hover, box), scaleF(R_CONTROL));
        if (hitKind > 0) drHits_.push_back({box, hitKind, row, 0, shot});
        return box;
    };

    // The title, and the way out
    float y = cardY + scaleF(12);
    g.DrawString(tr(L"UEX DATARUNNER"), -1, &markFont, Gdiplus::PointF(left, y), &textBrush);
    g.DrawString(tr(L"Esc to close"), -1, &headFont, Gdiplus::RectF(left, y, width, scaleF(24)), &rightLine, &faintBrush);
    introLink(headFont, left, y, width);
    y += scaleF(32);

    // Which visit, when its pictures were taken - and the way to see the
    // one picture whole (with more, each row's piece is the way to its own)
    {
        std::wstring which;
        if (visits.size() > 1) which = std::to_wstring(visitAt + 1) + tr(L" OF ") + std::to_wstring(visits.size());
        long long first = 0, last = 0;
        for (size_t i : visit) {
            const long long taken = datarunner_.shots[i]->taken;
            if (taken <= 0) continue;
            first = first == 0 ? taken : (std::min)(first, taken);
            last = (std::max)(last, taken);
        }
        if (first > 0) {
            const std::wstring from = upperWords(clockOf(first, now)), until = upperWords(clockOf(last, now));
            which += (which.empty() ? std::wstring() : std::wstring(L"  \u00B7  ")) + tr(L"TAKEN ") + from +
                     (until != from ? L" - " + until : std::wstring());
        }
        const Datarunner::Shot& one = *datarunner_.shots[visit.front()];
        const bool link = visit.size() == 1 && (!one.shown.empty() || (!one.file.empty() && !one.own));
        const std::wstring words = tr(L"Open picture");
        const float linkW = link ? measure(words, headFont) : 0.0f;
        g.DrawString(which.c_str(), -1, &headFont, Gdiplus::RectF(left, y, width - linkW - scaleF(12), scaleF(16)),
                     &oneLine, &dimBrush);
        if (link) {
            const Gdiplus::RectF at(left + width - linkW - scaleF(2), y, linkW + scaleF(2), scaleF(16));
            Gdiplus::SolidBrush linkBrush(isHot(hover, at) ? COL_ACCENT_HI : COL_ACCENT);
            g.DrawString(words.c_str(), -1, &headFont, at, &rightLine, &linkBrush);
            drHits_.push_back({at, 16, -1, 0, one.id});
        }
        y += scaleF(22);
    }

    // The terminal: the visit's, picked for all of its pictures
    {
        const std::wstring label = tr(L"TERMINAL");
        const float labelW = measure(label, headFont) + scaleF(8);
        g.DrawString(label.c_str(), -1, &headFont, Gdiplus::RectF(left, y, labelW, scaleF(24)), &oneLine, &faintBrush);
        int terminal = 0;
        bool known = true;
        const std::vector<std::pair<int, std::string>>* fits = nullptr;
        for (size_t i : visit) {
            const Datarunner::Shot& s = *datarunner_.shots[i];
            if (terminal == 0 && s.terminal > 0) terminal = s.terminal;
            if (s.terminal <= 0 && isOpen(s)) known = false;
            if (!fits && !s.terminals.empty()) fits = &s.terminals;
        }
        known = known && terminal > 0;
        std::wstring name;
        if (fits) {
            for (const auto& [id, written] : *fits) {
                if (id == terminal) name = toW(written);
            }
        }
        if (name.empty() && terminal > 0 && datarunner_.terminals) {
            for (const auto& [id, written] : *datarunner_.terminals) {
                if (id == terminal) name = toW(written);
            }
        }
        if (terminal <= 0) {
            const size_t count = fits ? fits->size() : 0;
            name = count > 1 ? tr(L"Select terminal  \u00B7  ") + std::to_wstring(count) + tr(L" at this place")
                             : std::wstring(tr(L"Select terminal"));
        }
        const Gdiplus::RectF box(left + labelW, y, width - labelW, scaleF(24));
        drListAnchor_ = drListKind_ == 9 ? box : drListAnchor_;
        const bool editable = anyOpen && !sending;
        const bool hot = editable && isHot(hover, box);
        const Gdiplus::Color tone = known ? COL_GREEN : COL_RED;
        fillRoundRect(g, box, scaleF(R_CONTROL), drListKind_ == 9 ? COL_CARD_HI : tint(tone, 26));
        strokeRoundRect(g, box, scaleF(R_CONTROL), drListKind_ == 9 ? COL_ACCENT : tint(tone, hot ? 255 : 170));
        Gdiplus::SolidBrush ink(known ? COL_TEXT : COL_RED);
        g.DrawString(name.c_str(), -1, &textFont,
                     Gdiplus::RectF(box.X + scaleF(8), box.Y, box.Width - scaleF(14), box.Height), &oneLine, &ink);
        if (editable) drHits_.push_back({box, 11, -1, 0});
        y += scaleF(30);
    }

    // Where, and of which game
    {
        std::string place, channel, version;
        for (size_t i : visit) {
            const Datarunner::Shot& s = *datarunner_.shots[i];
            if (place.empty()) place = s.place;
            if (channel.empty()) channel = s.channel;
            if (version.empty() && i < datarunner_.versions.size()) version = datarunner_.versions[i];
        }
        std::wstring where = tr(L"PLACE  ") + (place.empty() ? std::wstring(tr(L"NOT KNOWN")) : upperWords(toW(place)));
        where += tr(L"  \u00B7  GAME ") + (version.empty() ? std::wstring(tr(L"VERSION NOT KNOWN"))
                                                       : toW(version) + L" " + upperWords(toW(channel)));
        g.DrawString(where.c_str(), -1, &headFont, Gdiplus::RectF(left, y, width, scaleF(16)), &oneLine, &faintBrush);
        y += scaleF(24);
    }

    // The columns the values stand in, under their names
    const float gap = scaleF(4);
    const float nameW = std::floor(width * 0.41f), levelW = std::floor(width * 0.26f);
    const float stockW = std::floor(width * 0.15f);
    const float priceW = width - nameW - levelW - stockW - 3 * gap;
    const float colX[4] = {left, left + nameW + gap, left + nameW + levelW + 2 * gap,
                           left + nameW + levelW + stockW + 3 * gap};
    const float colW[4] = {nameW, levelW, stockW, priceW};
    {
        const wchar_t* heads[4] = {tr(L"COMMODITY"), tr(L"INVENTORY"), tr(L"SCU"), tr(L"aUEC / SCU")};
        for (int c = 0; c < 4; c++) {
            // a name wider than its column (the price's, in the narrowest
            // window) starts as much further left, at most at the column's
            // edge, and stays whole
            const float over = (std::min)(scaleF(6), (std::max)(0.0f, lineWidth(g, heads[c], headFont) - colW[c]));
            g.DrawString(heads[c], -1, &headFont, Gdiplus::RectF(colX[c] + scaleF(6) - over, y, colW[c] + over, scaleF(14)),
                         &oneLine, &faintBrush);
        }
        y += scaleF(18);
    }

    // The foot first: it decides how much room the rows have. One Send for
    // the visit, once nothing stands in the way of any of its pictures
    // (Datarunner::visitToSend, the same rule): the rows of them all; a
    // picture with none left to send goes with it
    int rowsToGo = 0, picturesToGo = 0;
    std::string inTheWay, nothingLeft;   // ...of a picture with rows to send; of one with none
    std::wstring said;                   // UEX's word on a picture of it
    const Gdiplus::SolidBrush* saidBrush = &yellowBrush;
    for (size_t i : visit) {
        const Datarunner::Shot& s = *datarunner_.shots[i];
        if (!isOpen(s)) continue;
        if (said.empty() && s.state == State::Partly) said = tr(L"PARTLY SENT - ") + shownW(s.note);
        if (said.empty() && (s.state == State::Refused || s.state == State::Failed)) {
            said = (s.state == State::Refused ? tr(L"NOT TAKEN - ") : tr(L"NOT SENT - ")) + shownW(s.note);
            saidBrush = &redBrush;
        }
        const std::string blocked = blockedOf(i);
        if (toSendOf(i) == 0) {
            if (nothingLeft.empty()) nothingLeft = blocked;
        } else if (!blocked.empty()) {
            if (inTheWay.empty()) inTheWay = blocked;
        } else {
            picturesToGo++;
            rowsToGo += toSendOf(i);
        }
    }
    const bool ready = anyOpen && !sending && inTheWay.empty() && picturesToGo > 0;
    std::wstring status;
    const Gdiplus::SolidBrush* statusBrush = &yellowBrush;
    if (sending) {
        status = tr(L"SENDING - Waiting for UEX");
        statusBrush = &dimBrush;
    } else if (sent) {
        status = tr(L"SENT - The report is on UEX");
        statusBrush = &greenBrush;
    } else {
        status = said;
        statusBrush = saidBrush;
        const std::string why = !inTheWay.empty() ? inTheWay : picturesToGo == 0 ? nothingLeft : std::string();
        if (!ready && !why.empty()) {
            status = status.empty() ? shownW(why) : status + L"  \u00B7  " + shownW(why);
        } else if (ready && status.empty()) {
            status = datarunnerReadyWords(rowsToGo);
            statusBrush = &greenBrush;
        }
    }
    Gdiplus::RectF statusRoom;
    g.MeasureString(status.c_str(), -1, &textFont, Gdiplus::RectF(0, 0, width, scaleF(200)), nullptr, &statusRoom);
    const float statusH = (std::max)(scaleF(18), statusRoom.Height + scaleF(2));
    const float signUpH = datarunner_.signUp ? scaleF(30) : 0.0f;
    const float buttonsH = scaleF(30);
    const float footY = cardY + cardH - scaleF(12) - buttonsH;
    const float rowsBottom = footY - scaleF(10) - statusH - signUpH - scaleF(4);

    // The rows, list by list - BUY, SELL, one not made out -, the pictures
    // of a list one after the other: each row its piece of the picture, and
    // under it what was read
    const float snipH = scaleF(54), chipH = scaleF(20);
    const float rowH = snipH + scaleF(4) + chipH + scaleF(12);
    const float headH = scaleF(28);
    const float sideW = scaleF(80);
    auto listOf = [](const Datarunner::Shot& s) { return s.side == 1 || s.side == 2 ? s.side : 0; };
    struct Item {
        size_t picture;
        int row;        // -1: the list's heading
        int list;
        float top, height;
    };
    std::vector<Item> items;
    float total = 0;
    for (int list : {1, 2, 0}) {
        bool begun = false;
        for (size_t i : visit) {
            const Datarunner::Shot& s = *datarunner_.shots[i];
            if (listOf(s) != list) continue;
            if (!begun) {
                items.push_back({i, -1, list, total, headH});
                total += headH;
                begun = true;
            }
            for (size_t r = 0; r < s.rows.size(); r++) {
                items.push_back({i, (int)r, list, total, rowH});
                total += rowH;
            }
        }
    }
    drRows_ = Gdiplus::RectF(left, y, width, (std::max)(0.0f, rowsBottom - y));
    const float scrollMost = (std::max)(0.0f, total - drRows_.Height);
    drScroll_ = (std::max)(0.0f, (std::min)(drScroll_, scrollMost));
    // whole within the rows' room: what can be pressed
    auto visible = [&](const Gdiplus::RectF& r) { return r.Y >= drRows_.Y - 0.5f && r.GetBottom() <= drRows_.GetBottom() + 0.5f; };
    g.SetClip(Gdiplus::RectF(cardX, drRows_.Y, cardW, drRows_.Height));
    for (const Item& item : items) {
        const float ry = drRows_.Y - drScroll_ + item.top;
        if (ry + item.height < drRows_.Y || ry > drRows_.GetBottom()) continue;
        const Datarunner::Shot& shot = *datarunner_.shots[item.picture];
        if (item.row < 0) {
            // A list's heading, with its rows - in red where it was not made
            // out; BUY and SELL to pick from where it was not read off the
            // picture's tab, for each picture of that list
            int count = 0;
            bool sure = item.list != 0, open = false;
            for (size_t i : visit) {
                const Datarunner::Shot& s = *datarunner_.shots[i];
                if (listOf(s) != item.list) continue;
                count += (int)s.rows.size();
                sure = sure && s.sideSure;
                open = open || isOpen(s);
            }
            const std::wstring words = std::wstring(item.list == 1 ? tr(L"BUY") : item.list == 2 ? tr(L"SELL") : tr(L"LIST NOT KNOWN")) +
                                       L"  \u00B7  " + std::to_wstring(count) + (count == 1 ? tr(L" ROW") : tr(L" ROWS"));
            const float top = ry + scaleF(2);
            const float pairW = scaleF(52);
            const bool pick = !sure && open && !sending;
            g.DrawString(words.c_str(), -1, &headFont, Gdiplus::RectF(left, top, width - (pick ? 2 * pairW : 0.0f), scaleF(22)),
                         &oneLine, item.list == 0 ? &redBrush : &dimBrush);
            if (pick) {
                const Gdiplus::RectF pair(left + width - 2 * pairW, top, 2 * pairW, scaleF(22));
                const bool can = visible(pair);
                button(tr(L"BUY"), pair.X, top, pairW, pair.Height, rowBtnFont,
                       item.list == 1 ? ButtonKind::Selected : ButtonKind::Secondary, can ? 12 : 0, -1, shot.id);
                button(tr(L"SELL"), pair.X + pairW, top, pairW, pair.Height, rowBtnFont,
                       item.list == 2 ? ButtonKind::Selected : ButtonKind::Secondary, can ? 13 : 0, -1, shot.id);
                if (item.list == 0) strokeRoundRect(g, pair, scaleF(R_CONTROL), COL_RED);
            }
            continue;
        }
        const size_t i = (size_t)item.row;
        const Datarunner::Row& row = shot.rows[i];
        const std::vector<int>& holds = holdsOf(item.picture);
        const bool open = isOpen(shot);
        const int hold = i < holds.size() ? holds[i] : 0;
        const bool already = hold == (int)Datarunner::Hold::Sent;
        const bool gone = row.removed || already;
        const bool editable = open && !gone;
        // the piece of the picture
        float snipW = width - sideW - scaleF(10);
        if (!row.snippet.empty()) snipW = (std::min)(snipW, snipH * (float)row.snippet.cols / (float)row.snippet.rows);
        const Gdiplus::RectF snip(left, ry, std::floor(snipW), snipH);
        if (Gdiplus::Bitmap* piece = datarunnerSnippet(shot, i, (int)snip.Width, (int)snip.Height)) {
            g.DrawImage(piece, snip);
        } else {
            fillRoundRect(g, snip, scaleF(3), COL_CARD_HI);
        }
        strokeRoundRect(g, snip, scaleF(3), COL_BORDER);
        if (gone) fillRoundRect(g, snip, scaleF(3), tint(COL_CARD, 170));
        // ...with more pictures than one, the way to its own, whole
        if (visit.size() > 1 && (!shot.shown.empty() || (!shot.file.empty() && !shot.own)) && visible(snip)) {
            if (isHot(hover, snip)) strokeRoundRect(g, snip, scaleF(3), COL_ACCENT);
            drHits_.push_back({snip, 16, -1, 0, shot.id});
        }
        // beside it: Confirm what is to check, Remove (or Restore) the row
        const float bx = left + width - sideW;
        if (already) {
            g.DrawString(tr(L"ALREADY SENT"), -1, &headFont, Gdiplus::RectF(bx, ry, sideW, scaleF(20)), &rightLine,
                         &faintBrush);
        } else if (open) {
            bool toCheck = false;
            for (Certainty sure : {row.nameSure, row.levelSure, row.stockSure, row.priceSure}) {
                toCheck = toCheck || sure == Certainty::Check;
            }
            if (toCheck && !row.removed) {
                const Gdiplus::RectF box(bx, ry, sideW, scaleF(20));
                button(tr(L"Confirm"), box.X, box.Y, box.Width, box.Height, rowBtnFont, ButtonKind::Secondary,
                       visible(box) ? 6 : 0, (int)i, shot.id);
            }
            const Gdiplus::RectF box(bx, ry + scaleF(24), sideW, scaleF(20));
            button(row.removed ? tr(L"Restore") : tr(L"Remove"), box.X, box.Y, box.Width, box.Height, rowBtnFont,
                   ButtonKind::Ghost, visible(box) ? 5 : 0, (int)i, shot.id);
        }
        // the values, each in the colour of how sure it is
        const float cy = ry + snipH + scaleF(4);
        auto chip = [&](int column, std::wstring text, Certainty sure, int field, int hitKind) {
            const Gdiplus::RectF box(colX[column], cy, colW[column], chipH);
            const bool editing =
                (field == 6 || field == 7) && drEditShot_ == shot.id && drEditRow_ == (int)i && drEditField_ == field;
            const bool listed =
                (field == 5 || field == 8) && drListShot_ == shot.id && drListRow_ == (int)i && drListKind_ == field;
            if (listed) drListAnchor_ = box;
            const Gdiplus::Color tone = sure == Certainty::Sure ? COL_GREEN : sure == Certainty::Check ? COL_YELLOW : COL_RED;
            const bool hot = editable && hitKind > 0 && isHot(hover, box);
            fillRoundRect(g, box, scaleF(R_CONTROL), editing || listed ? COL_CARD_HI : tint(tone, gone ? 8 : 26));
            strokeRoundRect(g, box, scaleF(R_CONTROL),
                            editing || listed ? COL_ACCENT : gone ? COL_BORDER : tint(tone, hot ? 255 : 170));
            Gdiplus::SolidBrush ink(gone ? COL_TEXT_FAINT : sure == Certainty::Sure ? COL_TEXT : tone);
            if (editing) {
                // the figure as typed, or the one there faint until a key is
                Gdiplus::SolidBrush typed(COL_TEXT);
                const std::wstring shown = drEntry_.empty() ? text : drEntry_;
                const Gdiplus::RectF inside(box.X + scaleF(6), box.Y, box.Width - scaleF(10), box.Height);
                g.DrawString(shown.c_str(), -1, &chipFont, inside, &oneLine, drEntry_.empty() ? &faintBrush : &typed);
                const float caret = (std::min)(inside.GetRight() - scaleF(1),
                                               typedCaretX(g, shown, shown.size(), chipFont, Gdiplus::PointF(inside.X, inside.Y),
                                                           &oneLine));
                Gdiplus::Pen caretPen(COL_ACCENT, scaleF(1.2f));
                g.DrawLine(&caretPen, caret, box.Y + scaleF(4), caret, box.GetBottom() - scaleF(4));
            } else {
                g.DrawString(text.c_str(), -1, &chipFont,
                             Gdiplus::RectF(box.X + scaleF(6), box.Y, box.Width - scaleF(10), box.Height), &oneLine, &ink);
            }
            if (editable && hitKind > 0 && visible(box)) drHits_.push_back({box, hitKind, (int)i, 0, shot.id});
        };
        std::wstring name = row.commodity > 0 ? toW(row.name) : toW(row.read);
        if (name.empty()) name = tr(L"Select commodity");
        chip(0, name, row.commodity > 0 ? row.nameSure : Certainty::Missing, 8, 7);
        // the level in the game's words, without the INVENTORY its column
        // says: MAX, VERY LOW, OUT OF STOCK
        std::wstring level = tr(L"Select level");
        if (row.level >= 1 && row.level <= 7) {
            level = shownW(commodityLevelWords(row.level));
            const std::wstring tail = tr(L" INVENTORY");
            if (level.size() > tail.size() && level.compare(level.size() - tail.size(), tail.size(), tail) == 0) {
                level.erase(level.size() - tail.size());
            }
        }
        chip(1, level, row.level >= 1 && row.level <= 7 ? row.levelSure : Certainty::Missing, 5, 8);
        chip(2, row.stock >= 0 ? formatNumber(row.stock) : std::wstring(tr(L"Type")),
             row.stock >= 0 ? row.stockSure : Certainty::Missing, 6, 9);
        if (row.perUnit) {
            // a cargo box picked: the price is one box's, as the game says
            // "/Units", and cannot be had here
            chip(3, tr(L"PER UNIT"), Certainty::Missing, 0, 0);
        } else {
            chip(3, row.price >= 0 ? formatNumber(row.price) : std::wstring(tr(L"Type")),
                 row.price >= 0 ? row.priceSure : Certainty::Missing, 7, 10);
        }
    }
    g.ResetClip();
    if (scrollMost > 0) {
        // how far down the rows are: a thin bar at the card's edge
        const float barX = cardX + cardW - scaleF(8);
        const float barH = (std::max)(scaleF(24), drRows_.Height * drRows_.Height / total);
        const float barY = drRows_.Y + (drRows_.Height - barH) * (drScroll_ / scrollMost);
        fillRoundRect(g, Gdiplus::RectF(barX, drRows_.Y, scaleF(3), drRows_.Height), scaleF(1.5f), tint(COL_BORDER, 120));
        fillRoundRect(g, Gdiplus::RectF(barX, barY, scaleF(3), barH), scaleF(1.5f), COL_TEXT_FAINT);
    }

    // What stands in the way, or what came of it
    float fy = rowsBottom + scaleF(6);
    hairline(g, left, fy - scaleF(4), left + width);
    if (datarunner_.signUp) {
        const float signW = scaleF(124);
        g.DrawString(tr(L"UEX takes reports from registered datarunners only"), -1, &textFont,
                     Gdiplus::RectF(left, fy, width - signW - scaleF(8), scaleF(24)), &oneLine, &redBrush);
        button(tr(L"Sign up on UEX"), left + width - signW, fy, signW, scaleF(24), rowBtnFont, ButtonKind::Secondary, 15, -1);
        fy += signUpH;
    }
    g.DrawString(status.c_str(), -1, &textFont, Gdiplus::RectF(left, fy, width, statusH), nullptr, statusBrush);

    // Send and Discard, for the whole visit; Back and Next where there are
    // more visits
    const float buttonW = scaleF(100);
    if (sent) {
        button(tr(L"Close"), left, footY, buttonW, buttonsH, btnFont, ButtonKind::Secondary, 2, -1);
    } else {
        button(tr(L"Send"), left, footY, buttonW, buttonsH, btnFont, ready ? ButtonKind::Primary : ButtonKind::Ghost,
               ready ? 1 : 0, -1);
        button(tr(L"Discard"), left + buttonW + scaleF(10), footY, buttonW, buttonsH, btnFont, ButtonKind::Secondary,
               sending ? 0 : 2, -1);
    }
    if (visits.size() > 1) {
        const float stepW = scaleF(64);
        const bool later = visitAt + 1 < visits.size();
        button(tr(L"Next"), left + width - stepW, footY, stepW, buttonsH, btnFont, later ? ButtonKind::Secondary : ButtonKind::Ghost,
               later ? 4 : 0, -1);
        button(tr(L"Back"), left + width - 2 * stepW - scaleF(8), footY, stepW, buttonsH, btnFont,
               visitAt > 0 ? ButtonKind::Secondary : ButtonKind::Ghost, visitAt > 0 ? 3 : 0, -1);
    }

    // A dropped list lies over everything: the levels, the commodities, the
    // terminals - the last two with the letters typed to narrow them
    if (drListKind_ != 0 && drListAnchor_.Width > 0) {
        const auto entries = datarunnerListEntries();
        const bool typed = drListKind_ != 5;
        const float entryH = scaleF(22);
        // as wide as its longest entry, within the card: a terminal's name
        // is the place, the outpost and the planet
        float widest = 0;
        for (const auto& entry : entries) widest = (std::max)(widest, lineWidth(g, entry.first, textFont));
        const float listW = (std::min)(width, (std::max)({drListAnchor_.Width, scaleF(260), widest + scaleF(16) + scaleF(4)}));
        const float listH = (typed ? entryH + scaleF(4) : 0.0f) + entryH * (float)(std::max)((size_t)1, entries.size()) +
                            scaleF(8);
        float lx = (std::min)(drListAnchor_.X, left + width - listW);
        float ly = drListAnchor_.GetBottom() + scaleF(2);
        if (ly + listH > cardY + cardH - scaleF(8)) ly = drListAnchor_.Y - scaleF(2) - listH;
        drList_ = Gdiplus::RectF(lx, ly, listW, listH);
        dropShadow(g, drList_, scaleF(R_CONTROL), scaleF(10));
        fillRoundRect(g, drList_, scaleF(R_CONTROL), COL_CARD_HI);
        float ey = ly + scaleF(4);
        if (typed) {
            const std::wstring shown = drFilter_.empty() ? std::wstring(tr(L"Type to filter")) : drFilter_;
            const Gdiplus::RectF field(lx + scaleF(8), ey, listW - scaleF(16), entryH);
            g.DrawString(shown.c_str(), -1, &textFont, field, &oneLine, drFilter_.empty() ? &faintBrush : &textBrush);
            if (!drFilter_.empty()) {
                const float caret = (std::min)(field.GetRight(), typedCaretX(g, drFilter_, drFilter_.size(), textFont,
                                                                             Gdiplus::PointF(field.X, field.Y), &oneLine));
                Gdiplus::Pen caretPen(COL_ACCENT, scaleF(1.2f));
                g.DrawLine(&caretPen, caret, field.Y + scaleF(5), caret, field.GetBottom() - scaleF(5));
            }
            hairline(g, lx + scaleF(6), ey + entryH + scaleF(1), lx + listW - scaleF(6));
            ey += entryH + scaleF(4);
        }
        if (entries.empty()) {
            g.DrawString(tr(L"No match"), -1, &textFont, Gdiplus::RectF(lx + scaleF(8), ey, listW - scaleF(16), entryH),
                         &oneLine, &faintBrush);
        }
        for (const auto& [text, value] : entries) {
            const Gdiplus::RectF entry(lx + scaleF(4), ey, listW - scaleF(8), entryH);
            if (isHot(hover, entry)) fillRoundRect(g, entry, scaleF(4), COL_HOVER);
            g.DrawString(text.c_str(), -1, &textFont,
                         Gdiplus::RectF(entry.X + scaleF(4), entry.Y, entry.Width - scaleF(8), entry.Height), &oneLine,
                         &textBrush);
            drHits_.push_back({entry, 14, drListRow_, value});
            ey += entryH;
        }
    }
}

}  // namespace SCMiner
