// The Feedback page of the main window: typing the message and the name,
// the debug folder, sending, and drawing the page.
#include "GuiInternal.h"

namespace SCMiner {

// ---- the Feedback page ------------------------------------------------------
// A message for the developer, and who it is from: two fields the window
// paints itself. TextField.h holds what is typed, the caret and what is
// marked; here it is measured, drawn and given the keys and the pointer.
// Send hands both to the application (setFeedbackCallback), which answers
// with the service's status (feedbackAnswered). Nothing of it is written
// anywhere: what is typed stays until the app closes.

namespace {

// How wide a piece of a typed text measures on its own: from its first
// letter's left edge to its last one's right, a space at its end counted
float typedWidth(Gdiplus::Graphics& g, const Gdiplus::Font& font, const std::u32string& text, size_t from, size_t to) {
    to = (std::min)(to, text.size());
    if (to <= from) return 0.0f;
    const std::wstring part = Chars::toWide(text.substr(from, to - from));
    Gdiplus::StringFormat typed;
    typed.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap | Gdiplus::StringFormatFlagsMeasureTrailingSpaces);
    Gdiplus::RectF w;
    g.MeasureString(part.c_str(), (INT)part.size(), &font, Gdiplus::PointF(0, 0), &typed, &w);
    // (less GDI+'s room before and after a line, a sixth of the em each)
    return (std::max)(0.0f, w.Width - font.GetSize() / 3.0f);
}

// ...and as Windows lays it, which is what a field's lines are broken by:
// the Linux build measures at the font's advances, 3 % narrower (lineWidth),
// and its pictures are to break where Windows does
float typedRoom(float width) {
#ifdef _WIN32
    return width;
#else
    return width * 1.03f;
#endif
}

// How far into one of a field's lines the caret before letter `at` stands,
// as the line is drawn from `x` on (where the field's text starts). Not the
// piece before it measured on its own: GDI+ draws a line narrower than that,
// by more the more spaces it has (TypedLine.h)
float typedAcross(Gdiplus::Graphics& g, const Gdiplus::Font& font, const std::u32string& text, const TextLine& line,
                  size_t at, float x) {
    at = std::clamp(at, line.from, line.to);
    const std::wstring shown = Chars::toWide(text.substr(line.from, line.to - line.from));
    // (a letter beyond the Basic Multilingual Plane is two of the line's)
    const size_t before = Chars::toWide(text.substr(line.from, at - line.from)).size();
    // drawn less GDI+'s room before a line's first letter, as the page draws it
    return typedCaretX(g, shown, before, font, Gdiplus::PointF(x - font.GetSize() / 6.0f, 0.0f)) - x;
}

// The clipboard's text
std::u32string clipboardTyped(HWND owner) {
    std::wstring text;
    if (!OpenClipboard(owner)) return {};
    if (HANDLE data = GetClipboardData(CF_UNICODETEXT)) {
        if (const wchar_t* chars = static_cast<const wchar_t*>(GlobalLock(data))) {
            text = chars;
            GlobalUnlock(data);
        }
    }
    CloseClipboard();
    return Chars::fromWide(text);
}

constexpr int FEEDBACK_ROWS = 12;   // the lines of a message its field shows

}  // namespace

void MinerGUI::setFeedback(bool available, int gameVersion, bool installSent) {
    if (fbAvailable_ == available && fbGame_ == gameVersion && fbInstallSent_ == installSent) return;
    fbAvailable_ = available;
    fbGame_ = gameVersion;
    fbInstallSent_ = installSent;
    if (!available && feedbackPage_) toScanPage();
    railRepaint();   // the rail has its entry, or has it no more
}

void MinerGUI::showFeedbackPage() {
    closeOtherSheets(feedbackPage_);   // the scan page's lists and cards go
    endPluginTyping(false);
    pluginPage_ = false;
    gearPage_ = false;   // (one page at a time)
    leaveWalletPage();
    if (!feedbackPage_) {
        // a fresh look: the caret in the message, and what came of an
        // earlier one gone. What was typed and not sent is still there.
        fbTyping_ = 1;
        if (fbState_ == FeedbackState::Answered) fbState_ = FeedbackState::Idle;
        fbCaretOn_ = true;
        fbToCaret_ = true;
        fbDragging_ = false;
        fbClicks_ = 0;
        if (hwnd_ && !headless_) SetTimer(hwnd_, TIMER_FEEDBACK, GetCaretBlinkTime(), nullptr);
    }
    feedbackPage_ = true;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::leaveFeedbackPage() {
    if (!feedbackPage_) return;
    feedbackPage_ = false;
    const bool dragging = fbDragging_;
    fbDragging_ = false;
    if (!hwnd_) return;
    KillTimer(hwnd_, TIMER_FEEDBACK);
    if (dragging && GetCapture() == hwnd_) ReleaseCapture();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::feedbackAnswered(const Feedback::Result& result) {
    if (fbState_ != FeedbackState::Sending) return;
    fbState_ = FeedbackState::Answered;
    fbStatus_ = result.status;
    fbDebug_ = result.debug;
    fbDebugStatus_ = result.debugStatus;
    fbUpSent_ = fbUpTotal_ = 0;
    if (Feedback::outcome(result.status) == Feedback::Outcome::Sent) {
        // it went: the field is empty for the next one, the name stays
        fbText_.set(U"");
        fbScroll_ = 0.0f;
        if (fbTyping_ == 1) {
            fbCaretAtEnd_ = false;
            fbGoalX_ = -1.0f;
        }
    }
    fbCaretOn_ = true;
    if (hwnd_ && feedbackPage_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::feedbackProgress(std::int64_t sent, std::int64_t total) {
    if (fbState_ != FeedbackState::Sending) return;
    // drawn again only where what the page shows changes: whole MB
    const auto shown = [](std::int64_t s, std::int64_t t) {
        return t > 0 ? std::make_pair(Feedback::megabytes(s), Feedback::megabytes(t)) : std::make_pair(0, 0);
    };
    const bool changed = shown(sent, total) != shown(fbUpSent_, fbUpTotal_);
    fbUpSent_ = sent;
    fbUpTotal_ = total;
    if (changed && hwnd_ && feedbackPage_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::sendFeedback() {
    if (fbState_ == FeedbackState::Sending || !onFeedback_) return;
    const std::string text = Chars::toUtf8(fbText_.text()), name = Chars::toUtf8(fbName_.text());
    if (Feedback::fault(text, name) != Feedback::Fault::None) return;
    fbState_ = FeedbackState::Sending;
    fbStatus_ = 0;
    fbDebug_ = Feedback::DebugOutcome::None;
    fbDebugStatus_ = 0;
    fbUpSent_ = fbUpTotal_ = 0;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
    onFeedback_(text, name, fbAttach_);   // (the answer may come at once)
}

void MinerGUI::feedbackForShot(const std::wstring& text, const std::wstring& name, int typing, int state, int status) {
    fbText_.set(Chars::fromWide(text));
    fbName_.set(Chars::fromWide(name));
    fbTyping_ = std::clamp(typing, 0, 2);
    fbState_ = state == 1 ? FeedbackState::Sending : state == 2 ? FeedbackState::Answered : FeedbackState::Idle;
    fbStatus_ = status;
    fbAttach_ = true;
    fbDebug_ = Feedback::DebugOutcome::None;
    fbDebugStatus_ = 0;
    fbUpSent_ = fbUpTotal_ = 0;
    fbCaretOn_ = true;
    fbCaretAtEnd_ = false;
    fbGoalX_ = -1.0f;
    fbScroll_ = 0.0f;
    fbNameScroll_ = 0.0f;
    fbToCaret_ = true;
    fbDragging_ = false;
    fbClicks_ = 0;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::feedbackDebugForShot(bool attach, Feedback::DebugOutcome debug, int debugStatus, std::int64_t sent,
                                    std::int64_t total) {
    fbAttach_ = attach;
    fbDebug_ = debug;
    fbDebugStatus_ = debugStatus;
    fbUpSent_ = sent;
    fbUpTotal_ = total;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

std::string MinerGUI::feedbackStateForShot() const {
    const auto shown = [](const std::u32string& text) {
        std::string out;
        for (char c : Chars::toUtf8(text)) {
            if (c == '\n') out += "\\n";
            else out += c;
        }
        return out;
    };
    const auto field = [&](const char* what, const TextField& f) {
        std::string out = std::string(what) + " \"" + shown(f.text()) + "\" caret " + std::to_string(f.caret());
        if (f.marked()) out += " marked " + std::to_string(f.markFrom()) + "-" + std::to_string(f.markTo());
        return out;
    };
    return "typing " + std::to_string(fbTyping_) + ", " + field("message", fbText_) + ", " + field("name", fbName_) +
           ", lines " + std::to_string(fbLines_.size()) + ", scroll " + std::to_string((int)std::lround(fbScroll_)) +
           ", state " + std::to_string((int)fbState_) + " status " + std::to_string(fbStatus_) + ", attach " +
           std::to_string((int)fbAttach_) + ", debug " + std::to_string((int)fbDebug_) + " status " +
           std::to_string(fbDebugStatus_) + ", upload " + std::to_string(fbUpSent_) + " of " + std::to_string(fbUpTotal_) +
           (feedbackPage_ ? "" : ", page not up");
}

// A line of typed text, top to top
float MinerGUI::feedbackPitch() const {
    return std::round(scaleF(17));
}

// Where a field's text stands: in from its edges - and in the message's
// field short of the bar that says how far down it is scrolled, there or
// not, so that the lines do not break anew when it comes
Gdiplus::RectF MinerGUI::feedbackInside(int field) const {
    if (field == 2) {
        return Gdiplus::RectF(fbNameRect_.X + scaleF(10), fbNameRect_.Y, fbNameRect_.Width - scaleF(20), fbNameRect_.Height);
    }
    return Gdiplus::RectF(fbTextRect_.X + scaleF(10), fbTextRect_.Y + scaleF(8), fbTextRect_.Width - scaleF(24),
                          FEEDBACK_ROWS * feedbackPitch());
}

const std::vector<TextLine>& MinerGUI::feedbackLines(Gdiplus::Graphics& g, const Gdiplus::Font& font, float room) {
    if (fbLinesOf_ != fbText_.changes() || fbLinesRoom_ != room || fbLinesSize_ != font.GetSize()) {
        const std::u32string& text = fbText_.text();
        fbLines_ = wrapLines(text, room, [&](size_t from, size_t to) { return typedRoom(typedWidth(g, font, text, from, to)); });
        fbLinesOf_ = fbText_.changes();
        fbLinesRoom_ = room;
        fbLinesSize_ = font.GetSize();
    }
    return fbLines_;
}

size_t MinerGUI::feedbackPlaceAt(Gdiplus::Graphics& g, int field, float px, float py, bool& atEnd) {
    atEnd = false;
    Gdiplus::Font font(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    const Gdiplus::RectF inside = feedbackInside(field);
    if (field == 2) {
        const std::u32string& text = fbName_.text();
        const TextLine all{0, text.size(), true};
        return placeAt(all, px - inside.X + fbNameScroll_,
                       [&](size_t, size_t to) { return typedAcross(g, font, text, all, to, inside.X); });
    }
    const std::u32string& text = fbText_.text();
    const std::vector<TextLine>& lines = feedbackLines(g, font, inside.Width);
    const float down = py - inside.Y + fbScroll_;
    const size_t k = down <= 0 ? 0 : (std::min)(lines.size() - 1, (size_t)(down / feedbackPitch()));
    const TextLine& line = lines[k];
    size_t at = placeAt(line, px - inside.X, [&](size_t, size_t to) { return typedAcross(g, font, text, line, to, inside.X); });
    // a line the field's width broke ends before the spaces it ends in -
    // and one broken inside a word keeps the caret at its own end
    if (!line.hard) {
        at = (std::min)(at, lineEnd(text, line));
        atEnd = at == line.to;
    }
    return at;
}

void MinerGUI::feedbackTouched(HWND hwnd, bool edited) {
    fbCaretOn_ = true;
    fbToCaret_ = true;
    // a message changed after its answer is a new one
    if (edited && fbState_ == FeedbackState::Answered) fbState_ = FeedbackState::Idle;
    if (!hwnd) return;
    // (the blink starts over: the caret shows while it is typed at)
    if (!headless_) SetTimer(hwnd, TIMER_FEEDBACK, GetCaretBlinkTime(), nullptr);
    InvalidateRect(hwnd, nullptr, FALSE);
}

void MinerGUI::pressFeedback(HWND hwnd, float px, float py, bool shift) {
    const int field = fbTextRect_.Contains(px, py) ? 1 : fbNameRect_.Contains(px, py) ? 2 : 0;
    if (field == 0) {
        // Send, and the tick - not while a message is on its way, which
        // goes as it was sent; beside everything the caret stays where it
        // is, as it does beside a field of Windows' own
        if (fbSendRect_.Contains(px, py)) {
            sendFeedback();
        } else if (fbTickRect_.Contains(px, py) && fbState_ != FeedbackState::Sending) {
            fbAttach_ = !fbAttach_;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return;
    }
    Gdiplus::Bitmap scratch(1, 1, PixelFormat32bppPARGB);
    Gdiplus::Graphics g(&scratch);
    prepareGraphics(g);
    bool atEnd = false;
    const size_t at = feedbackPlaceAt(g, field, px, py, atEnd);
    // a second click on the spot marks the word, a third the paragraph
    const DWORD now = GetTickCount();
    const bool again = field == fbTyping_ && fbClicks_ > 0 && now - fbClickAt_ <= GetDoubleClickTime() &&
                       std::abs(px - (float)fbClickPlace_.x) <= scaleF(4) && std::abs(py - (float)fbClickPlace_.y) <= scaleF(4);
    fbClicks_ = again ? fbClicks_ + 1 : 1;
    fbClickAt_ = now;
    fbClickPlace_ = {(LONG)std::lround(px), (LONG)std::lround(py)};
    fbTyping_ = field;
    TextField& typed = feedbackField();
    if (fbClicks_ == 2) {
        typed.markWord(at);
    } else if (fbClicks_ >= 3) {
        const std::u32string& text = typed.text();
        const size_t before = at == 0 ? std::u32string::npos : text.rfind(U'\n', at - 1);
        const size_t after = text.find(U'\n', at);
        typed.moveTo(before == std::u32string::npos ? 0 : before + 1, false);
        typed.moveTo(after == std::u32string::npos ? text.size() : after, true);
    } else {
        typed.moveTo(at, shift);
    }
    fbCaretAtEnd_ = fbClicks_ == 1 && atEnd;
    fbGoalX_ = -1.0f;
    // the button held and the pointer moved marks from here
    fbDragging_ = fbClicks_ == 1;
    if (!headless_) {
        if (fbDragging_) SetCapture(hwnd);
        SetFocus(hwnd);   // the letters have to land here
    }
    feedbackTouched(hwnd, false);
}

void MinerGUI::dragFeedback(HWND hwnd, float px, float py) {
    if (fbTyping_ == 0) return;
    Gdiplus::Bitmap scratch(1, 1, PixelFormat32bppPARGB);
    Gdiplus::Graphics g(&scratch);
    prepareGraphics(g);
    bool atEnd = false;
    // (past the field's top or bottom the place is on a line out of sight,
    // and the painting brings it in: the message scrolls under the pointer)
    const size_t at = feedbackPlaceAt(g, fbTyping_, px, py, atEnd);
    TextField& typed = feedbackField();
    if (at == typed.caret()) return;
    typed.moveTo(at, true);
    fbCaretAtEnd_ = atEnd;
    fbGoalX_ = -1.0f;
    feedbackTouched(hwnd, false);
}

void MinerGUI::wheelFeedback(HWND hwnd, int notches) {
    // three lines a notch; held to the message's length as it is drawn
    fbScroll_ = (std::max)(0.0f, fbScroll_ - (float)notches * 3.0f * feedbackPitch());
    fbToCaret_ = false;
    InvalidateRect(hwnd, nullptr, FALSE);
}

void MinerGUI::feedbackChar(HWND hwnd, WPARAM typedChar) {
    char32_t c = (char32_t)typedChar;
    // Windows sends a character beyond the Basic Multilingual Plane as its
    // two halves, one after the other
    if (c >= 0xD800 && c <= 0xDBFF) {
        fbHalf_ = c;
        return;
    }
    if (c >= 0xDC00 && c <= 0xDFFF) {
        if (fbHalf_ == 0) return;
        c = 0x10000 + ((fbHalf_ - 0xD800) << 10) + (c - 0xDC00);
    }
    fbHalf_ = 0;
    // Enter, Backspace, Tab and Esc are keys (feedbackKey), and Ctrl with a
    // letter comes as a control character as well: none of them is typed
    if (c < 0x20 || c == 0x7F) return;
    if (fbState_ == FeedbackState::Sending) return;   // on its way: it stays as it went
    if (!feedbackField().type(c)) return;
    fbCaretAtEnd_ = false;
    fbGoalX_ = -1.0f;
    feedbackTouched(hwnd, true);
}

bool MinerGUI::feedbackKey(HWND hwnd, WPARAM key) {
    const bool message = fbTyping_ != 2;
    TextField& typed = feedbackField();
    const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    const bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0 && !alt;   // (AltGr is both, and types a character)
    const bool locked = fbState_ == FeedbackState::Sending;               // on its way: it stays as it went
    bool edited = false, moved = false, keepGoal = false;

    const auto copy = [&]() {
        if (!typed.marked()) return;
        std::wstring text = Chars::toWide(typed.markedText());
#ifdef _WIN32
        // (a line break on Windows' clipboard is CR LF)
        std::wstring lines;
        for (wchar_t ch : text) {
            if (ch == L'\n') lines += L'\r';
            lines += ch;
        }
        text.swap(lines);
#endif
        putOnClipboard(hwnd, text);
    };
    // The caret a number of lines up or down, at the place nearest to where
    // it stood across (the message only: a name is one line)
    const auto byLines = [&](int count, int toEdge) {
        Gdiplus::Bitmap scratch(1, 1, PixelFormat32bppPARGB);
        Gdiplus::Graphics g(&scratch);
        prepareGraphics(g);
        Gdiplus::Font font(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        const std::u32string& text = fbText_.text();
        const Gdiplus::RectF inside = feedbackInside(1);
        const std::vector<TextLine>& lines = feedbackLines(g, font, inside.Width);
        const size_t k = lineOfCaret(lines, fbText_.caret(), fbCaretAtEnd_);
        if (toEdge != 0) {
            // Home and End: the line's start, and its end before the spaces
            // a broken line ends in
            const size_t at = toEdge < 0 ? lines[k].from : lineEnd(text, lines[k]);
            fbText_.moveTo(at, shift);
            fbCaretAtEnd_ = toEdge > 0 && !lines[k].hard && at == lines[k].to;
            return;
        }
        const long long wanted = (long long)k + count;
        const size_t to = (size_t)std::clamp<long long>(wanted, 0, (long long)lines.size() - 1);
        if (to == k) return;
        if (fbGoalX_ < 0) fbGoalX_ = typedAcross(g, font, text, lines[k], fbText_.caret(), inside.X);
        size_t at = placeAt(lines[to], fbGoalX_,
                            [&](size_t, size_t place) { return typedAcross(g, font, text, lines[to], place, inside.X); });
        bool atEnd = false;
        if (!lines[to].hard) {
            at = (std::min)(at, lineEnd(text, lines[to]));
            atEnd = at == lines[to].to;
        }
        fbText_.moveTo(at, shift);
        fbCaretAtEnd_ = atEnd;
    };

    switch (key) {
        case VK_LEFT:
            typed.left(shift, ctrl);
            fbCaretAtEnd_ = false;
            moved = true;
            break;
        case VK_RIGHT:
            typed.right(shift, ctrl);
            fbCaretAtEnd_ = false;
            moved = true;
            break;
        case VK_UP:
        case VK_DOWN:
        case VK_PRIOR:
        case VK_NEXT:
            if (message) {
                const int page = FEEDBACK_ROWS - 1;
                byLines(key == VK_UP ? -1 : key == VK_DOWN ? 1 : key == VK_PRIOR ? -page : page, 0);
                keepGoal = true;
            }
            moved = true;
            break;
        case VK_HOME:
        case VK_END:
            if (ctrl || !message) {
                typed.moveTo(key == VK_HOME ? 0 : typed.text().size(), shift);
                fbCaretAtEnd_ = false;
            } else {
                byLines(0, key == VK_HOME ? -1 : 1);
            }
            moved = true;
            break;
        case VK_BACK:
            edited = !locked && typed.backspace(ctrl);
            break;
        case VK_DELETE:
            if (locked) break;
            if (shift && typed.marked()) copy();   // Shift+Del cuts
            edited = typed.erase(ctrl);
            break;
        case VK_RETURN:
            // a new line in the message; in the name it is no key
            edited = !locked && message && typed.type(U'\n');
            break;
        case VK_TAB:
            // from one field to the other, each caret where it was
            fbTyping_ = message ? 2 : 1;
            fbCaretAtEnd_ = false;
            moved = true;
            break;
        case VK_ESCAPE:
            // lets go of what is marked, and nothing else: the page stays
            if (typed.marked()) {
                typed.moveTo(typed.caret(), false);
                moved = true;
            }
            break;
        case VK_INSERT:
            if (ctrl) copy();
            else if (shift && !locked) edited = typed.put(clipboardTyped(hwnd));
            break;
        case 'A':
            if (ctrl) {
                typed.markAll();
                fbCaretAtEnd_ = false;
                moved = true;
            }
            break;
        case 'C':
            if (ctrl) copy();
            break;
        case 'X':
            if (ctrl && !locked) {
                copy();
                edited = typed.cut();
            }
            break;
        case 'V':
            if (ctrl && !locked) edited = typed.put(clipboardTyped(hwnd));
            break;
        case 'Z':
            if (ctrl && !locked) edited = shift ? typed.redo() : typed.undo();
            break;
        case 'Y':
            if (ctrl && !locked) edited = typed.redo();
            break;
        default:
            return false;
    }
    if (edited) fbCaretAtEnd_ = false;
    if (edited || moved) {
        if (!keepGoal) fbGoalX_ = -1.0f;
        feedbackTouched(hwnd, edited);
    }
    return true;
}

void MinerGUI::drawFeedbackPage(Gdiplus::Graphics& g, int cw, int ch) {
    Gdiplus::Font labelFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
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
    Gdiplus::StringFormat rightLine;
    rightLine.SetAlignment(Gdiplus::StringAlignmentFar);
    rightLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

    const float px = scaleF(1.0f);
    const float M = (float)scale(MARGIN);
    const float cardX = M - scaleF(6), cardW = (float)cw - 2 * M + scaleF(12);
    const float left = M + scaleF(6), right = (float)cw - M - scaleF(6), wide = right - left;
    const float radius = scaleF(R_CONTROL);
    const float top = (float)scale(LY_CONTEXT);
    const float pitch = feedbackPitch();
    // how tall a text fitLines broke stands
    const auto heightOf = [&](const Fitted& fit, const Gdiplus::Font& font) {
        Gdiplus::RectF all;
        g.MeasureString(fit.text.c_str(), -1, &font, Gdiplus::RectF(0, 0, 100000.0f, 100000.0f), &all);
        return std::ceil(all.Height);
    };

    // ---- where everything goes: the card ends under its button
    fbTextRect_ = Gdiplus::RectF(left, top + scaleF(26), wide, FEEDBACK_ROWS * pitch + 2 * scaleF(8));
    const float nameLabelY = fbTextRect_.GetBottom() + scaleF(14);
    fbNameRect_ = Gdiplus::RectF(left, nameLabelY + scaleF(16), wide, scaleF(28));
    // the debug folder's tick under the name, as wide as its words: a quiet
    // button carrying its box, as Settings has for the rock scans
    const wchar_t* tickWords = L"Attach debug folder";
    const float boxS = scaleF(11), boxPad = scaleF(10);
    fbTickRect_ = Gdiplus::RectF(left, fbNameRect_.GetBottom() + scaleF(12),
                                 std::ceil(boxPad + boxS + scaleF(7) + lineWidth(g, tickWords, buttonFont) + boxPad),
                                 scaleF(28));
    // what goes along with a message, broken where its parts meet (a few
    // pixels short of the room: fitLines' note on 110 %) - its room the
    // line's with the debug folder, for Send to stay put when the tick changes
    const Fitted along = fitLines(g, toW(Feedback::sentWith(BEDROCK_VERSION, fbGame_, fbInstallSent_, fbAttach_)),
                                  smallFont, wide - scaleF(4));
    const Fitted alongMost = fitLines(g, toW(Feedback::sentWith(BEDROCK_VERSION, fbGame_, fbInstallSent_, true)),
                                      smallFont, wide - scaleF(4));
    const float alongY = fbTickRect_.GetBottom() + scaleF(12), alongH = heightOf(alongMost, smallFont);
    fbSendRect_ = Gdiplus::RectF(left, alongY + alongH + scaleF(12), scaleF(100), scaleF(30));
    const Gdiplus::RectF card(cardX, top, cardW, fbSendRect_.GetBottom() + scaleF(16) - top);
    mainscanCard(g, card, px);

    // ---- the message
    g.DrawString(L"MESSAGE", -1, &labelFont, Gdiplus::PointF(left, top + scaleF(10)), &faintBrush);
    {
        // how much of its room is taken, once most of it is
        const size_t count = fbText_.text().size();
        if (count * 10 >= Feedback::TEXT_MOST * 9) {
            const std::wstring taken = formatNumber((int)count) + L" / " + formatNumber((int)Feedback::TEXT_MOST);
            Gdiplus::SolidBrush countBrush(count >= Feedback::TEXT_MOST ? COL_YELLOW : COL_TEXT_FAINT);
            g.DrawString(taken.c_str(), -1, &countFont, Gdiplus::RectF(left, top + scaleF(9), wide, scaleF(15)), &rightLine,
                         &countBrush);
        }
    }
    const bool typing = feedbackTyping();
    const float pad = textFont.GetSize() / 6.0f;   // GDI+'s room before a line's first letter
    const float caretW = (std::max)(1.0f, std::floor(scaleF(1.5f)));
    const float caretH = std::round(scaleF(16));
    // the letters' middle below the top of their line (inkMiddle), for the
    // capitals to stand in the middle of a line and of a field
    const float inkAt = inkMiddle(L"H", textFamily(), Gdiplus::FontStyleRegular, scaleF(Type::BODY));
    const auto surface = [&](int which, const Gdiplus::RectF& r) {
        const bool has = fbTyping_ == which;
        fillRoundRect(g, r, radius, !has && isHot(hoverMain_, r) ? COL_HOVER : COL_CARD_HI);
        if (has) strokeRoundRect(g, r, radius, tint(COL_ACCENT, 220));
    };
    surface(1, fbTextRect_);
    {
        const Gdiplus::RectF inside = feedbackInside(1);
        const std::u32string& text = fbText_.text();
        const std::vector<TextLine>& rows = feedbackLines(g, textFont, inside.Width);
        const auto across = [&](const TextLine& row, size_t at) { return typedAcross(g, textFont, text, row, at, inside.X); };
        const float all = pitch * (float)rows.size();
        const float scrollMost = (std::max)(0.0f, all - inside.Height);
        const size_t caretRow = lineOfCaret(rows, fbText_.caret(), fbCaretAtEnd_);
        if (fbToCaret_ && fbTyping_ == 1) {
            // the caret's line into view
            const float rowTop = pitch * (float)caretRow;
            if (rowTop < fbScroll_) fbScroll_ = rowTop;
            if (rowTop + pitch > fbScroll_ + inside.Height) fbScroll_ = rowTop + pitch - inside.Height;
        }
        fbScroll_ = std::clamp(fbScroll_, 0.0f, scrollMost);
        const float textDy = std::round(pitch / 2 - inkAt);

        const Gdiplus::GraphicsState unclipped = g.Save();
        g.SetClip(Gdiplus::RectF(fbTextRect_.X, inside.Y, fbTextRect_.Width, inside.Height));
        if (text.empty()) {
            g.DrawString(L"What went wrong, or what is missing?", -1, &textFont,
                         Gdiplus::PointF(inside.X - pad, inside.Y + textDy), &faintBrush);
        }
        const size_t markFrom = fbText_.markFrom(), markTo = fbText_.markTo();
        for (size_t k = 0; k < rows.size(); k++) {
            const TextLine& row = rows[k];
            const float rowY = inside.Y - fbScroll_ + pitch * (float)k;
            if (rowY + pitch <= inside.Y || rowY >= inside.GetBottom()) continue;
            // what is marked of it - and a little more where the mark runs
            // on over the line's end, for a line break marked to show
            if (fbText_.marked() && markFrom <= row.to && markTo > row.from) {
                const size_t a = (std::max)(markFrom, row.from), b = (std::min)(markTo, row.to);
                const float x1 = std::round(inside.X + across(row, a));
                float x2 = std::round(inside.X + across(row, b));
                if (markTo > row.to && row.hard) x2 += scaleF(5);
                if (x2 > x1) g.FillRectangle(&markBrush, Gdiplus::RectF(x1, rowY, x2 - x1, pitch));
            }
            if (row.to > row.from) {
                const std::wstring shown = Chars::toWide(text.substr(row.from, row.to - row.from));
                g.DrawString(shown.c_str(), (INT)shown.size(), &textFont, Gdiplus::PointF(inside.X - pad, rowY + textDy),
                             &typedLine, &textBrush);
            }
            if (typing && fbTyping_ == 1 && fbCaretOn_ && k == caretRow) {
                const float x = inside.X + across(row, fbText_.caret());
                g.FillRectangle(&textBrush, Gdiplus::RectF(std::round(x), rowY + std::round((pitch - caretH) / 2),
                                                           caretW, caretH));
            }
        }
        g.Restore(unclipped);
        // how far down it is, where there is more of it than the field shows
        if (scrollMost > 0.5f) {
            const float barH = (std::max)(scaleF(18), inside.Height * inside.Height / all);
            const float barY = inside.Y + (inside.Height - barH) * (fbScroll_ / scrollMost);
            fillRoundRect(g, Gdiplus::RectF(fbTextRect_.GetRight() - scaleF(8), barY, scaleF(3), barH), scaleF(1.5f),
                          COL_TEXT_FAINT);
        }
    }

    // ---- the name
    g.DrawString(L"NAME  \u00B7  OPTIONAL", -1, &labelFont, Gdiplus::PointF(left, nameLabelY), &faintBrush);
    surface(2, fbNameRect_);
    {
        const Gdiplus::RectF inside = feedbackInside(2);
        const std::u32string& text = fbName_.text();
        const TextLine whole{0, text.size(), true};
        const auto across = [&](size_t at) { return typedAcross(g, textFont, text, whole, at, inside.X); };
        const float middle = fbNameRect_.Y + fbNameRect_.Height / 2;
        const float textTop = std::round(middle - inkAt);
        const float all = across(text.size());
        const float caretX = across(fbName_.caret());
        if (fbToCaret_ && fbTyping_ == 2) {
            // the caret into view, a name longer than its field moved under it
            if (caretX < fbNameScroll_) fbNameScroll_ = caretX;
            if (caretX > fbNameScroll_ + inside.Width) fbNameScroll_ = caretX - inside.Width;
        }
        fbNameScroll_ = std::clamp(fbNameScroll_, 0.0f, (std::max)(0.0f, all - inside.Width));
        const float x0 = inside.X - std::round(fbNameScroll_);

        const Gdiplus::GraphicsState unclipped = g.Save();
        g.SetClip(Gdiplus::RectF(inside.X - scaleF(2), fbNameRect_.Y, inside.Width + scaleF(4), fbNameRect_.Height));
        if (text.empty()) {
            g.DrawString(L"Discord or Spectrum name", -1, &textFont, Gdiplus::PointF(inside.X - pad, textTop), &faintBrush);
        }
        if (fbName_.marked()) {
            const float x1 = std::round(x0 + across(fbName_.markFrom())), x2 = std::round(x0 + across(fbName_.markTo()));
            g.FillRectangle(&markBrush, Gdiplus::RectF(x1, std::round(middle - pitch / 2), x2 - x1, pitch));
        }
        if (!text.empty()) {
            const std::wstring shown = Chars::toWide(text);
            g.DrawString(shown.c_str(), (INT)shown.size(), &textFont, Gdiplus::PointF(x0 - pad, textTop), &typedLine,
                         &textBrush);
        }
        if (typing && fbTyping_ == 2 && fbCaretOn_) {
            g.FillRectangle(&textBrush, Gdiplus::RectF(std::round(x0 + caretX), std::round(middle - caretH / 2),
                                                       caretW, caretH));
        }
        g.Restore(unclipped);
    }
    fbToCaret_ = false;

    // ---- the debug folder's tick: locked, as the fields are, while a
    // message is on its way
    {
        const bool hot = fbState_ != FeedbackState::Sending && isHot(hoverMain_, fbTickRect_);
        drawButton(g, fbTickRect_, L"", buttonFont, ButtonKind::Secondary, hot, radius);
        const Gdiplus::RectF box(fbTickRect_.X + boxPad, fbTickRect_.Y + (fbTickRect_.Height - boxS) / 2.0f, boxS, boxS);
        if (fbAttach_) {
            fillRoundRect(g, box, scaleF(2), COL_ACCENT);
            Gdiplus::Pen tick(COL_ACCENT_INK, scaleF(1.8f));
            g.DrawLine(&tick, box.X + scaleF(2.5f), box.Y + scaleF(5.5f), box.X + scaleF(4.5f), box.Y + scaleF(8));
            g.DrawLine(&tick, box.X + scaleF(4.5f), box.Y + scaleF(8), box.X + scaleF(8.5f), box.Y + scaleF(3));
        } else {
            strokeRoundRect(g, box, scaleF(2), hot ? COL_TEXT_DIM : COL_TEXT_FAINT);
        }
        Gdiplus::StringFormat middleLeft;
        middleLeft.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        middleLeft.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        Gdiplus::SolidBrush ink(hot ? COL_TEXT : tint(COL_TEXT, 215));
        g.DrawString(tickWords, -1, &buttonFont,
                     Gdiplus::RectF(box.GetRight() + scaleF(7), fbTickRect_.Y, fbTickRect_.GetRight() - box.GetRight(),
                                    fbTickRect_.Height),
                     &middleLeft, &ink);
    }

    // ---- what goes along, Send, and what came of it
    g.DrawString(along.text.c_str(), -1, &smallFont, Gdiplus::RectF(left, alongY, wide, alongH), &lines, &dimBrush);
    const bool sending = fbState_ == FeedbackState::Sending;
    const bool ready = !sending &&
                       Feedback::fault(Chars::toUtf8(fbText_.text()), Chars::toUtf8(fbName_.text())) == Feedback::Fault::None;
    if (ready) {
        drawButton(g, fbSendRect_, L"Send", buttonFont, ButtonKind::Primary, isHot(hoverMain_, fbSendRect_), radius);
    } else {
        // nothing to send, or one on its way: its outline, as Edit ship
        // has without a ship
        strokeRoundRect(g, fbSendRect_, radius, COL_BORDER);
        g.DrawString(L"Send", -1, &buttonFont, fbSendRect_, &centred, &faintBrush);
    }
    std::wstring state;
    Gdiplus::Color stateInk = COL_TEXT_DIM;
    if (sending) {
        state = L"SENDING";
        // ...and once the debug folder goes up, how far it is
        if (fbUpTotal_ > 0) {
            state += L"  \u00B7  " + std::to_wstring(Feedback::megabytes(fbUpSent_)) + L" / " +
                     std::to_wstring(Feedback::megabytes(fbUpTotal_)) + L" MB";
        }
    } else if (fbState_ == FeedbackState::Answered) {
        // the message went and its debug folder did not: yellow, between
        // the green of all sent and the red of nothing
        const std::wstring folderNot = L"SENT - Debug folder not sent: ";
        switch (Feedback::shown(Feedback::outcome(fbStatus_), fbDebug_)) {
            case Feedback::Shown::Sent:
                state = L"SENT - Thank you";
                stateInk = COL_GREEN;
                break;
            case Feedback::Shown::DebugNoConnection:
                state = folderNot + L"no connection";
                stateInk = COL_YELLOW;
                break;
            case Feedback::Shown::DebugTooLarge:
                state = folderNot + L"too large";
                stateInk = COL_YELLOW;
                break;
            case Feedback::Shown::DebugFull:
                state = folderNot + L"the server is full";
                stateInk = COL_YELLOW;
                break;
            case Feedback::Shown::DebugTurnedDown:
                state = folderNot + L"turned down (" + std::to_wstring(fbDebugStatus_) + L")";
                stateInk = COL_YELLOW;
                break;
            case Feedback::Shown::DebugRefused:
                state = folderNot + L"refused";
                stateInk = COL_YELLOW;
                break;
            case Feedback::Shown::NoConnection:
                state = L"NOT SENT - No connection to Bedrock's server. Try again.";
                stateInk = COL_RED;
                break;
            case Feedback::Shown::Limited:
                state = L"NOT SENT - Too many messages. Try again later.";
                stateInk = COL_RED;
                break;
            case Feedback::Shown::Refused:
                state = L"NOT SENT - The server turned it down (" + std::to_wstring(fbStatus_) + L")";
                stateInk = COL_RED;
                break;
        }
    }
    if (!state.empty()) {
        // beside the button, on its middle; too long for one line there, the
        // state stands over what explains it
        const float stateX = fbSendRect_.GetRight() + scaleF(12), room = right - stateX;
        const Fitted fit = fitLines(g, state, textFont, room - scaleF(4), L" - ");
        const float stateH = heightOf(fit, textFont);
        Gdiplus::SolidBrush stateBrush(stateInk);
        g.DrawString(fit.text.c_str(), -1, &textFont,
                     Gdiplus::RectF(stateX, std::round(fbSendRect_.Y + (fbSendRect_.Height - stateH) / 2), room, stateH), &lines,
                     &stateBrush);
    }

    // ---- under the card: what to do first where Bedrock read something wrong
    const Fitted hint = fitLines(g, L"For a wrong reading, press Ctrl+Alt+S in the game first, then send with the debug "
                                    L"folder attached.",
                                 smallFont, wide - scaleF(4));
    // (its box reaches down to the page's foot rather than ending under the
    // last line: at 110 % the Linux build sets 12.1 px as 12, and the two
    // lines it measures come out a fraction short of Windows' two)
    const float hintY = card.GetBottom() + scaleF(12);
    g.DrawString(hint.text.c_str(), -1, &smallFont,
                 Gdiplus::RectF(left, hintY, wide, (std::max)(heightOf(hint, smallFont), (float)ch - hintY)), &lines,
                 &dimBrush);
}

}  // namespace SCMiner
