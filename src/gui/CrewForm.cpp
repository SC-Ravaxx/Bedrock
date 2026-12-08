// The post form on the Community page's Crews tab: the handle off the game,
// the Discord name, the crew's name and the text typed into three fields the
// window paints itself (TextField.h), what goes along with a post, Post and
// Cancel, and what came of a post. The list, the player's own crew and the page around
// them are CommunityPage.cpp's.
#include "GuiInternal.h"
#include "Lang.h"

namespace SCMiner {

namespace {

// The text's field shows three lines, more where the text needs them
constexpr size_t TEXT_ROWS = 3;

// What the form says of a post the service did not take - a link put down
// to the crew's name where the name may hold one (the code is the same for
// the name and the text)
std::wstring refusalWords(const Crews::Answer& answer, const std::string& name) {
    using R = Crews::PostRefusal;
    std::wstring why;
    switch (Crews::postRefusal(answer.outcome, answer.code)) {
        case R::NoConnection:
            why = tr(L"No connection. Try again.");
            break;
        case R::Limited:
            why = tr(L"Too many posts. Try again later.");
            break;
        case R::Link:
            why = Crews::mayHoldLink(Crews::crewName(name)) ? tr(L"No links in the name") : tr(L"No links in the text");
            break;
        case R::Words:
            why = tr(L"A word in it is not allowed");
            break;
        case R::Discord:
            why = tr(L"Not a Discord user name");
            break;
        case R::Text:
            why = tr(L"Check the text");
            break;
        case R::Name:
            why = tr(L"Check the name");
            break;
        case R::Other:
            // (the Feedback page's words for it)
            why = tr(L"The server turned it down (") + std::to_wstring(answer.status) + L")";
            break;
    }
    return tr(L"NOT POSTED - ") + why;
}

}  // namespace

// A line of the text, top to top
float MinerGUI::crewPitch() const {
    return std::round(scaleF(16));
}

// Where a field's text stands: in from its edges - the text's as far in
// as the Feedback page's message, so its lines break where the mockup's do
Gdiplus::RectF MinerGUI::crewInside(int field) const {
    if (field == 1 || field == 3) {
        const Gdiplus::RectF& r = field == 1 ? crewNameRect_ : crewTitleRect_;
        return Gdiplus::RectF(r.X + scaleF(10), r.Y, r.Width - scaleF(20), r.Height);
    }
    return Gdiplus::RectF(crewTextRect_.X + scaleF(10), crewTextRect_.Y + scaleF(8), crewTextRect_.Width - scaleF(24),
                          crewTextRect_.Height - scaleF(10));
}

const std::vector<TextLine>& MinerGUI::crewLines(Gdiplus::Graphics& g, const Gdiplus::Font& font, float room) {
    if (crewLinesOf_ != crewText_.changes() || crewLinesRoom_ != room || crewLinesSize_ != font.GetSize()) {
        const std::u32string& text = crewText_.text();
        crewLines_ = wrapLines(text, room, [&](size_t from, size_t to) { return typedRoom(typedWidth(g, font, text, from, to)); });
        crewLinesOf_ = crewText_.changes();
        crewLinesRoom_ = room;
        crewLinesSize_ = font.GetSize();
    }
    return crewLines_;
}

size_t MinerGUI::crewPlaceAt(Gdiplus::Graphics& g, int field, float px, float py, bool& atEnd) {
    atEnd = false;
    Gdiplus::Font font(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    const Gdiplus::RectF inside = crewInside(field);
    if (field == 1 || field == 3) {
        const std::u32string& text = (field == 1 ? crewName_ : crewTitle_).text();
        const TextLine all{0, text.size(), true};
        return placeAt(all, px - inside.X + (field == 1 ? crewNameScroll_ : crewTitleScroll_),
                       [&](size_t at) { return typedAcross(g, font, text, all, at, inside.X); });
    }
    const std::u32string& text = crewText_.text();
    const std::vector<TextLine>& lines = crewLines(g, font, inside.Width);
    const float down = py - inside.Y;
    const size_t k = down <= 0 ? 0 : (std::min)(lines.size() - 1, (size_t)(down / crewPitch()));
    const TextLine& line = lines[k];
    size_t at = placeAt(line, px - inside.X, [&](size_t place) { return typedAcross(g, font, text, line, place, inside.X); });
    // a line the field's width broke ends before the spaces it ends in -
    // and one broken inside a word keeps the caret at its own end
    if (!line.hard) {
        at = (std::min)(at, lineEnd(text, line));
        atEnd = at == line.to;
    }
    return at;
}

void MinerGUI::crewTouched(HWND hwnd, bool edited) {
    crewCaretOn_ = true;
    crewToCaret_ = true;
    // a post changed after it was turned down is a new one
    if (edited && crewPostState_ == CrewPostState::Refused) crewPostState_ = CrewPostState::Idle;
    if (!hwnd) return;
    // (the blink starts over: the caret shows while it is typed at)
    if (!headless_) SetTimer(hwnd, TIMER_CREW_CARET, GetCaretBlinkTime(), nullptr);
    InvalidateRect(hwnd, nullptr, FALSE);
}

void MinerGUI::openCrewForm() {
    crewForm_ = true;
    linkForm_ = false;   // (one form at a time)
    // the Discord name the last post went with, where none is typed
    if (crewName_.empty() && !crewDiscord_.empty()) crewName_.set(Chars::fromUtf8(crewDiscord_));
    // the caret in the first field still empty - a linked handle's name is
    // not typed -, else in the text
    crewTyping_ = crewName_.empty() && !ownLinked() ? 1 : crewTitle_.empty() ? 3 : 2;
    // what came of an earlier post gone; one on its way still says so
    if (crewPostState_ == CrewPostState::Refused) crewPostState_ = CrewPostState::Idle;
    crewCaretAtEnd_ = false;
    crewGoalX_ = -1.0f;
    crewDragging_ = false;
    crewClicks_ = 0;
    crewTouched(hwnd_, false);
}

void MinerGUI::closeCrewForm() {
    crewForm_ = false;
    const bool dragging = crewDragging_;
    crewDragging_ = false;
    if (!hwnd_) return;
    KillTimer(hwnd_, TIMER_CREW_CARET);
    if (dragging && GetCapture() == hwnd_) ReleaseCapture();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::postCrewForm() {
    if (crewPostState_ == CrewPostState::Posting || !crewCalls_.post) return;
    const std::string name = crewDiscordSent(), title = Chars::toUtf8(crewTitle_.text()),
                      text = Chars::toUtf8(crewText_.text());
    if (Crews::fault(crewHandle_, name, title, text) != Crews::Fault::None) return;
    crewPostState_ = CrewPostState::Posting;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
    crewCalls_.post(name, title, text);   // (the answer may come at once)
}

bool MinerGUI::pressCrewForm(HWND hwnd, float px, float py, bool shift) {
    if (linkForm_) return pressLinkForm(hwnd, px, py);   // (the link form, in its place)
    const int field = crewNameRect_.Contains(px, py)    ? 1
                      : crewTitleRect_.Contains(px, py) ? 3
                      : crewTextRect_.Contains(px, py)  ? 2
                                                        : 0;
    if (field == 0) {
        // Post and Cancel; beside everything the caret stays where it is
        if (crewPostRect_.Contains(px, py)) {
            postCrewForm();
            return true;
        }
        if (crewCancelRect_.Contains(px, py)) {
            closeCrewForm();
            return true;
        }
        return false;
    }
    Gdiplus::Bitmap scratch(1, 1, PixelFormat32bppPARGB);
    Gdiplus::Graphics g(&scratch);
    prepareGraphics(g);
    bool atEnd = false;
    const size_t at = crewPlaceAt(g, field, px, py, atEnd);
    // a second click on the spot marks the word, a third all of it (one line)
    const DWORD now = GetTickCount();
    const bool again = field == crewTyping_ && crewClicks_ > 0 && now - crewClickAt_ <= GetDoubleClickTime() &&
                       std::abs(px - (float)crewClickPlace_.x) <= scaleF(4) &&
                       std::abs(py - (float)crewClickPlace_.y) <= scaleF(4);
    crewClicks_ = again ? crewClicks_ + 1 : 1;
    crewClickAt_ = now;
    crewClickPlace_ = {(LONG)std::lround(px), (LONG)std::lround(py)};
    crewTyping_ = field;
    TextField& typed = crewField();
    if (crewClicks_ == 2) typed.markWord(at);
    else if (crewClicks_ >= 3) typed.markAll();
    else typed.moveTo(at, shift);
    crewCaretAtEnd_ = crewClicks_ == 1 && atEnd;
    crewGoalX_ = -1.0f;
    // the button held and the pointer moved marks from here
    crewDragging_ = crewClicks_ == 1;
    if (!headless_) {
        if (crewDragging_) SetCapture(hwnd);
        SetFocus(hwnd);   // the letters have to land here
    }
    crewTouched(hwnd, false);
    return true;
}

void MinerGUI::dragCrewForm(HWND hwnd, float px, float py) {
    Gdiplus::Bitmap scratch(1, 1, PixelFormat32bppPARGB);
    Gdiplus::Graphics g(&scratch);
    prepareGraphics(g);
    bool atEnd = false;
    const size_t at = crewPlaceAt(g, crewTyping_, px, py, atEnd);
    TextField& typed = crewField();
    if (at == typed.caret()) return;
    typed.moveTo(at, true);
    crewCaretAtEnd_ = atEnd;
    crewGoalX_ = -1.0f;
    crewTouched(hwnd, false);
}

void MinerGUI::crewChar(HWND hwnd, WPARAM typedChar) {
    if (linkForm_) {
        linkChar(hwnd, typedChar);
        return;
    }
    // on its way, a post stays as it went
    if (!fieldChar(crewField(), typedChar, crewHalf_, crewPostState_ == CrewPostState::Posting)) return;
    crewCaretAtEnd_ = false;
    crewGoalX_ = -1.0f;
    crewTouched(hwnd, true);
}

bool MinerGUI::crewKey(HWND hwnd, WPARAM key) {
    if (linkForm_) return linkKey(hwnd, key);
    const bool text = crewTyping_ == 2;
    TextField& typed = crewField();
    const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    const bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0 && !alt;   // (AltGr is both, and types a character)
    const bool locked = crewPostState_ == CrewPostState::Posting;         // on its way: it stays as it went
    bool edited = false, moved = false, keepGoal = false;

    // The caret a line of the text up or down, at the place nearest to where
    // it stood across - or, `toEdge`, to the line's start or its end before
    // the spaces a broken line ends in
    const auto byLines = [&](int count, int toEdge) {
        Gdiplus::Bitmap scratch(1, 1, PixelFormat32bppPARGB);
        Gdiplus::Graphics g(&scratch);
        prepareGraphics(g);
        Gdiplus::Font font(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        const std::u32string& words = crewText_.text();
        const Gdiplus::RectF inside = crewInside(2);
        const std::vector<TextLine>& lines = crewLines(g, font, inside.Width);
        const size_t k = lineOfCaret(lines, crewText_.caret(), crewCaretAtEnd_);
        if (toEdge != 0) {
            const size_t at = toEdge < 0 ? lines[k].from : lineEnd(words, lines[k]);
            crewText_.moveTo(at, shift);
            crewCaretAtEnd_ = toEdge > 0 && !lines[k].hard && at == lines[k].to;
            return;
        }
        const long long wanted = (long long)k + count;
        const size_t to = (size_t)std::clamp<long long>(wanted, 0, (long long)lines.size() - 1);
        if (to == k) return;
        if (crewGoalX_ < 0) crewGoalX_ = typedAcross(g, font, words, lines[k], crewText_.caret(), inside.X);
        size_t at = placeAt(lines[to], crewGoalX_,
                            [&](size_t place) { return typedAcross(g, font, words, lines[to], place, inside.X); });
        bool atEnd = false;
        if (!lines[to].hard) {
            at = (std::min)(at, lineEnd(words, lines[to]));
            atEnd = at == lines[to].to;
        }
        crewText_.moveTo(at, shift);
        crewCaretAtEnd_ = atEnd;
    };

    switch (key) {
        case VK_UP:
        case VK_DOWN:
            if (text) {
                byLines(key == VK_UP ? -1 : 1, 0);
                keepGoal = true;
            }
            moved = true;
            break;
        case VK_RETURN:
            // the post goes, where it can
            postCrewForm();
            return true;
        case VK_TAB:
            // from one field to the next - with Shift the one before -, each
            // caret where it was
            crewTyping_ = nextCrewField(crewTyping_, shift);
            crewCaretAtEnd_ = false;
            moved = true;
            break;
        case VK_ESCAPE:
            // the form goes - and only the form: Bedrock stays (typingHere)
            closeCrewForm();
            return true;
        default:
            // Home and End in the text: its line's start and end; with Ctrl,
            // and in the name, the whole text's (fieldKey)
            if ((key == VK_HOME || key == VK_END) && text && !ctrl) {
                byLines(0, key == VK_HOME ? -1 : 1);
                moved = true;
                break;
            }
            // the keys every painted field takes alike
            switch (fieldKey(typed, key, hwnd, locked)) {
                case FieldKey::Other:
                    return false;
                case FieldKey::Kept:
                    break;
                case FieldKey::Moved:
                    crewCaretAtEnd_ = false;
                    moved = true;
                    break;
                case FieldKey::Edited:
                    edited = true;
                    break;
            }
    }
    if (edited) crewCaretAtEnd_ = false;
    if (edited || moved) {
        if (!keepGoal) crewGoalX_ = -1.0f;
        crewTouched(hwnd, edited);
    }
    return true;
}

void MinerGUI::drawCrewForm(Gdiplus::Graphics& g, int cw, int ch) {
    (void)ch;
    Gdiplus::Font labelFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font nameFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font textFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font smallFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font countFont(&numeralFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush markBrush(tint(COL_ACCENT, 77));
    Gdiplus::StringFormat typedLine;   // (a typed space moves the caret on)
    typedLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap | Gdiplus::StringFormatFlagsMeasureTrailingSpaces);
    Gdiplus::StringFormat lines;       // a text fitLines broke: as it is
    Gdiplus::StringFormat centred;
    centred.SetAlignment(Gdiplus::StringAlignmentCenter);
    centred.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    centred.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

    const float px = scaleF(1.0f);
    const float M = (float)scale(MARGIN);
    const float cardX = M - scaleF(6), cardW = (float)cw - 2 * M + scaleF(12);
    const float left = M + scaleF(6), right = (float)cw - M - scaleF(6), wide = right - left;
    // the ink inside the card: a little in from where its controls start
    const float inkL = left + scaleF(2), inkR = right - scaleF(3);
    const float radius = scaleF(R_CONTROL);
    const float top = (float)scale(LY_COMMUNITY);
    const float pitch = crewPitch(), smallStep = scaleF(15);
    // how tall a text fitLines broke stands
    const auto heightOf = [&](const Fitted& fit, const Gdiplus::Font& font) {
        Gdiplus::RectF all;
        g.MeasureString(fit.text.c_str(), -1, &font, Gdiplus::RectF(0, 0, 100000.0f, 100000.0f), &all);
        return std::ceil(all.Height);
    };

    // ---- where everything goes: the text's field as tall as its lines,
    // three at least; what goes along under it; the card ends under Post
    crewNameRect_ = Gdiplus::RectF(left, top + scaleF(78), wide, scaleF(28));
    crewTitleRect_ = Gdiplus::RectF(left, top + scaleF(138), wide, scaleF(28));
    crewTextRect_ = Gdiplus::RectF(left, top + scaleF(198), wide, 0.0f);
    const std::vector<TextLine>& rows = crewLines(g, textFont, crewTextRect_.Width - scaleF(24));
    crewTextRect_.Height = scaleF(10) + pitch * (float)(std::max)(TEXT_ROWS, rows.size());
    const std::vector<std::wstring> along =
        fittedRows(fitLines(g, tr(L"Shown with it: ") + toW(Crews::metaLine(crewAlong_)), smallFont, inkR - inkL - scaleF(4)));
    const float alongBase = crewTextRect_.GetBottom() + scaleF(22);
    const float buttonsY = alongBase + smallStep * (float)(along.size() - 1) + scaleF(18);
    crewPostRect_ = Gdiplus::RectF(left, buttonsY, scaleF(100), scaleF(30));
    crewCancelRect_ = Gdiplus::RectF(left + scaleF(108), buttonsY, scaleF(100), scaleF(30));
    const Gdiplus::RectF card(cardX, top, cardW, buttonsY + scaleF(30 + 20) - top);
    mainscanCard(g, card, px);

    // ---- the handle off the game - or why there is none yet
    drawOnBaseline(g, tr(L"IN-GAME NAME  \u00B7  FROM YOUR GAME"), labelFont, faintBrush, inkL, top + scaleF(21));
    if (Crews::handleFits(crewHandle_)) {
        drawOnBaseline(g, toW(crewHandle_), nameFont, textBrush, inkL, top + scaleF(43));
    } else {
        Gdiplus::SolidBrush whyBrush(COL_YELLOW);
        drawOnBaseline(g, tr(L"Not known yet - start Star Citizen"), textFont, whyBrush, inkL, top + scaleF(43));
    }

    const bool typing = crewTyping();
    const float pad = lineLead(textFont);
    const float caretW = (std::max)(1.0f, std::floor(scaleF(1.5f)));
    const float caretH = std::round(scaleF(15));
    // the letters' middle below the top of their line (inkMiddle), for the
    // capitals to stand in the middle of a line and of a field
    const float inkAt = inkMiddle(tr(L"H"), textFamily(), Gdiplus::FontStyleRegular, scaleF(Type::BODY));
    const auto surface = [&](int which, const Gdiplus::RectF& r) {
        const bool has = crewTyping_ == which;
        fillRoundRect(g, r, radius, !has && isHot(hoverMain_, r) ? COL_HOVER : COL_CARD_HI);
        if (has) strokeRoundRect(g, r, radius, tint(COL_ACCENT, 220));
    };

    // A field of one line - the Discord name, the crew's name -, moved to
    // the left under its field where it is longer than the field
    const auto lineField = [&](int which, const TextField& field, const Gdiplus::RectF& rect, float& scroll) {
        const Gdiplus::RectF inside = crewInside(which);
        const std::u32string& text = field.text();
        const TextLine whole{0, text.size(), true};
        const auto across = [&](size_t at) { return typedAcross(g, textFont, text, whole, at, inside.X); };
        const float middle = rect.Y + rect.Height / 2;
        const float textTop = std::round(middle - inkAt);
        const float all = across(text.size());
        const float caretX = field.caret() == text.size() ? all : across(field.caret());
        if (crewToCaret_ && crewTyping_ == which) {
            if (caretX < scroll) scroll = caretX;
            if (caretX > scroll + inside.Width) scroll = caretX - inside.Width;
        }
        scroll = std::clamp(scroll, 0.0f, (std::max)(0.0f, all - inside.Width));
        const float x0 = inside.X - std::round(scroll);

        const Gdiplus::GraphicsState unclipped = g.Save();
        g.SetClip(Gdiplus::RectF(inside.X - scaleF(2), rect.Y, inside.Width + scaleF(4), rect.Height));
        if (field.marked()) {
            const float x1 = std::round(x0 + across(field.markFrom())), x2 = std::round(x0 + across(field.markTo()));
            g.FillRectangle(&markBrush, Gdiplus::RectF(x1, std::round(middle - pitch / 2), x2 - x1, pitch));
        }
        if (!text.empty()) {
            const std::wstring shown = Chars::toWide(text);
            g.DrawString(shown.c_str(), (INT)shown.size(), &textFont, Gdiplus::PointF(x0 - pad, textTop), &typedLine,
                         &textBrush);
        }
        if (typing && crewTyping_ == which && crewCaretOn_) {
            g.FillRectangle(&textBrush,
                            Gdiplus::RectF(std::round(x0 + caretX), std::round(middle - caretH / 2), caretW, caretH));
        }
        g.Restore(unclipped);
    };
    // How much of its room a field takes, at the right of its label: in
    // yellow where it is full - and the crew's name while it is too short
    const auto taken = [&](size_t count, size_t most, bool short_, float baseline) {
        const std::wstring words = std::to_wstring(count) + L" / " + std::to_wstring(most);
        Gdiplus::SolidBrush countBrush(count >= most || short_ ? COL_YELLOW : COL_TEXT_FAINT);
        drawOnBaselineRight(g, words, countFont, countBrush, inkL, inkR, baseline);
    };

    // ---- the Discord name - or, the player's handle linked, the linked
    // account's name, which the post goes with
    if (ownLinked()) {
        crewNameRect_ = Gdiplus::RectF();
        drawOnBaseline(g, tr(L"DISCORD NAME  \u00B7  LINKED"), labelFont, faintBrush, inkL, top + scaleF(69));
        drawOnBaseline(g, toW(ownLink_.discord), nameFont, textBrush, inkL, top + scaleF(91));
    } else {
        drawOnBaseline(g, tr(L"DISCORD NAME"), labelFont, faintBrush, inkL, top + scaleF(69));
        surface(1, crewNameRect_);
        lineField(1, crewName_, crewNameRect_, crewNameScroll_);
    }

    // ---- the crew's name: its title in the list, and its voice channel's
    const std::string titleSaid = Chars::toUtf8(crewTitle_.text());
    const size_t named = Crews::characters(Crews::crewName(titleSaid));
    drawOnBaseline(g, tr(L"CREW NAME"), labelFont, faintBrush, inkL, top + scaleF(129));
    taken(crewTitle_.text().size(), Crews::NAME_MOST, named > 0 && named < Crews::NAME_LEAST, top + scaleF(129));
    surface(3, crewTitleRect_);
    lineField(3, crewTitle_, crewTitleRect_, crewTitleScroll_);

    // ---- the text, with how much of its room it takes
    drawOnBaseline(g, tr(L"ABOUT YOUR CREW"), labelFont, faintBrush, inkL, top + scaleF(189));
    taken(crewText_.text().size(), Crews::TEXT_MOST, false, top + scaleF(189));
    surface(2, crewTextRect_);
    {
        const Gdiplus::RectF inside = crewInside(2);
        const std::u32string& text = crewText_.text();
        const auto across = [&](const TextLine& row, size_t at) { return typedAcross(g, textFont, text, row, at, inside.X); };
        const size_t caretRow = lineOfCaret(rows, crewText_.caret(), crewCaretAtEnd_);
        const float textDy = std::round(pitch / 2 - inkAt);
        const size_t markFrom = crewText_.markFrom(), markTo = crewText_.markTo();
        for (size_t k = 0; k < rows.size(); k++) {
            const TextLine& row = rows[k];
            const float rowY = inside.Y + pitch * (float)k;
            if (crewText_.marked() && markFrom <= row.to && markTo > row.from) {
                const size_t a = (std::max)(markFrom, row.from), b = (std::min)(markTo, row.to);
                const float x1 = std::round(inside.X + across(row, a)), x2 = std::round(inside.X + across(row, b));
                if (x2 > x1) g.FillRectangle(&markBrush, Gdiplus::RectF(x1, rowY, x2 - x1, pitch));
            }
            if (row.to > row.from) {
                const std::wstring shown = Chars::toWide(text.substr(row.from, row.to - row.from));
                g.DrawString(shown.c_str(), (INT)shown.size(), &textFont, Gdiplus::PointF(inside.X - pad, rowY + textDy),
                             &typedLine, &textBrush);
            }
            if (typing && crewTyping_ == 2 && crewCaretOn_ && k == caretRow) {
                const float x = inside.X + across(row, crewText_.caret());
                g.FillRectangle(&textBrush, Gdiplus::RectF(std::round(x), rowY + std::round((pitch - caretH) / 2), caretW,
                                                           caretH));
            }
        }
    }
    crewToCaret_ = false;

    // ---- what goes along with it
    for (size_t k = 0; k < along.size(); k++) {
        drawOnBaseline(g, along[k], smallFont, dimBrush, inkL, alongBase + smallStep * (float)k);
    }

    // ---- Post - off until what was typed can go -, Cancel, and beside them
    // what stands in the way or what came of the post
    const bool posting = crewPostState_ == CrewPostState::Posting;
    const std::string name = crewDiscordSent(), said = Chars::toUtf8(crewText_.text());
    const bool ready = !posting && Crews::fault(crewHandle_, name, titleSaid, said) == Crews::Fault::None;
    if (ready) {
        drawButton(g, crewPostRect_, tr(L"Post"), buttonFont, ButtonKind::Primary, isHot(hoverMain_, crewPostRect_), radius);
    } else {
        // nothing to post yet, or one on its way: its outline, as the
        // Feedback page's Send has
        strokeRoundRect(g, crewPostRect_, radius, COL_BORDER);
        g.DrawString(tr(L"Post"), -1, &buttonFont, crewPostRect_, &centred, &faintBrush);
    }
    drawButton(g, crewCancelRect_, tr(L"Cancel"), buttonFont, ButtonKind::Secondary, isHot(hoverMain_, crewCancelRect_),
               radius);
    std::wstring state;
    Gdiplus::Color stateInk = COL_TEXT_DIM;
    if (posting) {
        state = tr(L"POSTING");
    } else if (crewPostState_ == CrewPostState::Refused) {
        state = refusalWords(crewRefusal_, titleSaid);
        stateInk = COL_RED;
    } else {
        // what was typed and cannot go, told before it is sent - the
        // Discord name once the caret has left it, not at its first letter,
        // and a crew's name too short once the caret has left it
        const std::string asSent = Crews::discordName(name), textAsSent = Crews::crewText(said);
        if (crewTyping_ != 1 && !asSent.empty() && !Crews::discordFits(asSent)) state = tr(L"Not a Discord user name");
        else if (Crews::hasLink(Crews::crewName(titleSaid))) state = tr(L"No links in the name");
        else if (named > Crews::NAME_MOST || (crewTyping_ != 3 && named > 0 && named < Crews::NAME_LEAST))
            state = tr(L"3 to 32 characters");
        else if (Crews::hasLink(textAsSent)) state = tr(L"No links in the text");
        else if (Crews::characters(textAsSent) > Crews::TEXT_MOST) state = tr(L"140 characters at most");
        stateInk = COL_YELLOW;
    }
    if (!state.empty()) {
        // on the buttons' middle; too long for one line there, the state
        // stands over what explains it
        const float stateX = crewCancelRect_.GetRight() + scaleF(12), room = right - stateX;
        const Fitted fit = fitLines(g, state, textFont, room - scaleF(4), L" - ");
        const float stateH = heightOf(fit, textFont);
        Gdiplus::SolidBrush stateBrush(stateInk);
        g.DrawString(fit.text.c_str(), -1, &textFont,
                     Gdiplus::RectF(stateX, std::round(crewPostRect_.Y + (crewPostRect_.Height - stateH) / 2), room, stateH),
                     &lines, &stateBrush);
    }

    // ---- under the card: where it is shown, and how long
    const std::vector<std::wstring> note = fittedRows(
        fitLines(g, tr(L"Shown in Bedrock and #crew-finder until you close Bedrock."), smallFont,
                 inkR - inkL - scaleF(4)));
    for (size_t k = 0; k < note.size(); k++) {
        drawOnBaseline(g, note[k], smallFont, dimBrush, inkL, card.GetBottom() + scaleF(23) + smallStep * (float)k);
    }
}

void MinerGUI::crewFormForShot(bool open, const std::wstring& discord, const std::wstring& text, int typing, int state,
                               const Crews::Answer& answer) {
    crewName_.set(Chars::fromWide(discord));
    crewText_.set(Chars::fromWide(text));
    crewPostState_ = state == 1 ? CrewPostState::Posting : state == 2 ? CrewPostState::Refused : CrewPostState::Idle;
    crewRefusal_ = answer;
    if (open) {
        crewForm_ = true;
        crewTyping_ = std::clamp(typing, 1, 3);
        crewCaretOn_ = true;
        crewCaretAtEnd_ = false;
        crewGoalX_ = -1.0f;
        crewNameScroll_ = 0.0f;
        crewTitleScroll_ = 0.0f;
        crewToCaret_ = true;
        crewDragging_ = false;
        crewClicks_ = 0;
    } else {
        crewForm_ = false;
    }
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::crewNameForShot(const std::wstring& name) {
    crewTitle_.set(Chars::fromWide(name));
    crewTitleScroll_ = 0.0f;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

int MinerGUI::nextCrewField(int from, bool back) const {
    // the order on the form: the Discord name, the crew's name, the text
    const int order[] = {1, 3, 2};
    int at = 0;
    while (at < 3 && order[at] != from) at++;
    for (int step = 1; step <= 3; step++) {
        const int next = order[((at + (back ? -step : step)) % 3 + 3) % 3];
        if (next != 1 || !ownLinked()) return next;
    }
    return 2;
}

}  // namespace SCMiner
