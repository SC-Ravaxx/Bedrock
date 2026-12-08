// The link form on the Community page's Crews tab, in the crews' place: the
// handle off the game, the code /link gives in Bedrock's Discord typed into
// a field of one line the window paints itself (TextField.h), Link and
// Cancel, and what came of a code sent. Link account on the Discord card
// opens it; the link's state and the rep are CommunityPage.cpp's. The keys,
// the caret's blink and the focus go the post form's way (crewTyping).
#include "GuiInternal.h"
#include "Lang.h"

namespace SCMiner {

namespace {

// What the form says of a code the service did not take
std::wstring linkRefusalWords(const DiscordLink::Sent& sent) {
    using O = DiscordLink::Outcome;
    switch (sent.outcome) {
        case O::BadCode:
            return tr(L"That code doesn't work. Type /link for a new one.");
        case O::Taken:
            return tr(L"This in-game name is linked to another Discord account. Ask in #help.");
        case O::Limited:
            return tr(L"Too many tries. Try again later.");
        case O::NoConnection:
            return tr(L"No connection. Try again.");
        case O::Linked:
        case O::Refused:
            break;
    }
    // (the post form's words for it)
    return tr(L"The server turned it down (") + std::to_wstring(sent.status) + L")";
}

}  // namespace

void MinerGUI::openLinkForm() {
    // one form at a time, on the Crews tab
    if (crewForm_) closeCrewForm();
    pickCommunityTab(0);
    linkForm_ = true;
    // what came of an earlier code gone; one on its way still says so
    if (linkState_ == LinkSendState::Refused) linkState_ = LinkSendState::Idle;
    crewClicks_ = 0;
    crewTouched(hwnd_, false);
}

void MinerGUI::closeLinkForm() {
    linkForm_ = false;
    if (!hwnd_) return;
    KillTimer(hwnd_, TIMER_CREW_CARET);
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::sendLinkForm() {
    if (linkState_ == LinkSendState::Linking || !linkCalls_.link) return;
    const std::string typed = Chars::toUtf8(linkCode_.text());
    if (DiscordLink::code(typed).empty() || !Crews::handleFits(crewHandle_)) return;
    linkState_ = LinkSendState::Linking;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
    linkCalls_.link(typed);   // (the answer may come at once)
}

bool MinerGUI::pressLinkForm(HWND hwnd, float px, float py) {
    if (linkSendRect_.Contains(px, py)) {
        sendLinkForm();
        return true;
    }
    if (linkCancelRect_.Contains(px, py)) {
        closeLinkForm();
        return true;
    }
    if (!linkCodeRect_.Contains(px, py)) return false;
    // the caret where the field was clicked; a second click on the spot marks the code
    Gdiplus::Bitmap scratch(1, 1, PixelFormat32bppPARGB);
    Gdiplus::Graphics g(&scratch);
    prepareGraphics(g);
    Gdiplus::Font font(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    const float insideX = linkCodeRect_.X + scaleF(10);
    const std::u32string& text = linkCode_.text();
    const TextLine all{0, text.size(), true};
    const size_t at = placeAt(all, px - insideX, [&](size_t place) { return typedAcross(g, font, text, all, place, insideX); });
    const DWORD now = GetTickCount();
    const bool again = crewClicks_ > 0 && now - crewClickAt_ <= GetDoubleClickTime() &&
                       std::abs(px - (float)crewClickPlace_.x) <= scaleF(4) &&
                       std::abs(py - (float)crewClickPlace_.y) <= scaleF(4);
    crewClicks_ = again ? crewClicks_ + 1 : 1;
    crewClickAt_ = now;
    crewClickPlace_ = {(LONG)std::lround(px), (LONG)std::lround(py)};
    if (crewClicks_ >= 2) linkCode_.markAll();
    else linkCode_.moveTo(at, false);
    if (!headless_) SetFocus(hwnd);   // the letters have to land here
    crewTouched(hwnd, false);
    return true;
}

void MinerGUI::linkChar(HWND hwnd, WPARAM typedChar) {
    // on its way, a code stays as it went
    if (!fieldChar(linkCode_, typedChar, crewHalf_, linkState_ == LinkSendState::Linking)) return;
    // a code changed after it was turned down is a new one
    if (linkState_ == LinkSendState::Refused) linkState_ = LinkSendState::Idle;
    crewTouched(hwnd, false);
}

bool MinerGUI::linkKey(HWND hwnd, WPARAM key) {
    switch (key) {
        case VK_RETURN:
            // the code goes, where it can
            sendLinkForm();
            return true;
        case VK_ESCAPE:
            // the form goes - and only the form: Bedrock stays (typingHere)
            closeLinkForm();
            return true;
        case VK_TAB:
        case VK_UP:
        case VK_DOWN:
            return true;   // (one field: nowhere to go)
        default:
            break;
    }
    switch (fieldKey(linkCode_, key, hwnd, linkState_ == LinkSendState::Linking)) {
        case FieldKey::Other:
            return false;
        case FieldKey::Kept:
            return true;
        case FieldKey::Moved:
            break;
        case FieldKey::Edited:
            if (linkState_ == LinkSendState::Refused) linkState_ = LinkSendState::Idle;
            break;
    }
    crewTouched(hwnd, false);
    return true;
}

void MinerGUI::drawLinkForm(Gdiplus::Graphics& g, int cw, int ch) {
    (void)ch;
    Gdiplus::Font labelFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font nameFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font textFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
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
    const float left = M + scaleF(6), right = (float)cw - M - scaleF(6);
    // the ink inside the card: a little in from where its controls start
    const float inkL = left + scaleF(2), inkR = right - scaleF(3);
    const float radius = scaleF(R_CONTROL);
    const float top = (float)scale(LY_COMMUNITY);
    const float pitch = crewPitch();

    // ---- where everything goes: the field, Link and Cancel under it, and
    // what came of a code beside them - or under them, where it needs more
    // than a line there
    linkCodeRect_ = Gdiplus::RectF(left, top + scaleF(113), scaleF(200), scaleF(28));
    const float buttonsY = linkCodeRect_.GetBottom() + scaleF(18);
    linkSendRect_ = Gdiplus::RectF(left, buttonsY, scaleF(100), scaleF(30));
    linkCancelRect_ = Gdiplus::RectF(left + scaleF(108), buttonsY, scaleF(100), scaleF(30));
    const bool linking = linkState_ == LinkSendState::Linking;
    std::wstring state;
    Gdiplus::Color stateInk = COL_TEXT_DIM;
    if (linking) {
        state = tr(L"LINKING");
    } else if (linkState_ == LinkSendState::Refused) {
        state = linkRefusalWords(linkRefusal_);
        stateInk = COL_RED;
    }
    const float besideX = linkCancelRect_.GetRight() + scaleF(12), besideRoom = right - besideX;
    const Fitted beside = fitLines(g, state, textFont, besideRoom - scaleF(4));
    const bool under = !state.empty() && beside.text.find(L'\n') != std::wstring::npos;
    const std::vector<std::wstring> underRows =
        under ? fittedRows(fitLines(g, state, textFont, inkR - inkL - scaleF(4), L"\n")) : std::vector<std::wstring>();
    const float underBase = linkSendRect_.GetBottom() + scaleF(22);
    const float cardBottom = under ? underBase + pitch * (float)(underRows.size() - 1) + scaleF(16)
                                   : linkSendRect_.GetBottom() + scaleF(20);
    const Gdiplus::RectF card(cardX, top, cardW, cardBottom - top);
    mainscanCard(g, card, px);

    // ---- what it is, and the handle off the game - or why there is none yet
    drawOnBaseline(g, tr(L"LINK YOUR DISCORD ACCOUNT"), nameFont, textBrush, inkL, top + scaleF(26));
    drawOnBaseline(g, tr(L"IN-GAME NAME  \u00B7  FROM YOUR GAME"), labelFont, faintBrush, inkL, top + scaleF(54));
    if (Crews::handleFits(crewHandle_)) {
        drawOnBaseline(g, toW(crewHandle_), nameFont, textBrush, inkL, top + scaleF(76));
    } else {
        Gdiplus::SolidBrush whyBrush(COL_YELLOW);
        drawOnBaseline(g, tr(L"Not known yet - start Star Citizen"), textFont, whyBrush, inkL, top + scaleF(76));
    }

    // ---- the code: one line, with the caret
    drawOnBaseline(g, tr(L"CODE  \u00B7  TYPE /link IN BEDROCK'S DISCORD"), labelFont, faintBrush, inkL, top + scaleF(104));
    const bool typing = crewTyping();
    fillRoundRect(g, linkCodeRect_, radius, COL_CARD_HI);
    strokeRoundRect(g, linkCodeRect_, radius, tint(COL_ACCENT, 220));
    {
        const float pad = lineLead(textFont);
        const float caretW = (std::max)(1.0f, std::floor(scaleF(1.5f)));
        const float caretH = std::round(scaleF(15));
        const float inkAt = inkMiddle(tr(L"H"), textFamily(), Gdiplus::FontStyleRegular, scaleF(Type::BODY));
        const float x0 = linkCodeRect_.X + scaleF(10);
        const std::u32string& text = linkCode_.text();
        const TextLine whole{0, text.size(), true};
        const auto across = [&](size_t at) { return typedAcross(g, textFont, text, whole, at, x0); };
        const float middle = linkCodeRect_.Y + linkCodeRect_.Height / 2;
        const Gdiplus::GraphicsState unclipped = g.Save();
        g.SetClip(Gdiplus::RectF(x0 - scaleF(2), linkCodeRect_.Y, linkCodeRect_.Width - scaleF(16), linkCodeRect_.Height));
        if (linkCode_.marked()) {
            const float x1 = std::round(x0 + across(linkCode_.markFrom())), x2 = std::round(x0 + across(linkCode_.markTo()));
            g.FillRectangle(&markBrush, Gdiplus::RectF(x1, std::round(middle - pitch / 2), x2 - x1, pitch));
        }
        if (!text.empty()) {
            const std::wstring shown = Chars::toWide(text);
            g.DrawString(shown.c_str(), (INT)shown.size(), &textFont, Gdiplus::PointF(x0 - pad, std::round(middle - inkAt)),
                         &typedLine, &textBrush);
        }
        if (typing && crewCaretOn_) {
            const float caretX = linkCode_.caret() == text.size() ? across(text.size()) : across(linkCode_.caret());
            g.FillRectangle(&textBrush, Gdiplus::RectF(std::round(x0 + caretX), std::round(middle - caretH / 2), caretW, caretH));
        }
        g.Restore(unclipped);
    }

    // ---- Link - off until the code can go -, Cancel, and what came of it
    const bool ready = !linking && Crews::handleFits(crewHandle_) &&
                       !DiscordLink::code(Chars::toUtf8(linkCode_.text())).empty();
    if (ready) {
        drawButton(g, linkSendRect_, tr(L"Link"), buttonFont, ButtonKind::Primary, isHot(hoverMain_, linkSendRect_), radius);
    } else {
        // nothing to send yet, or one on its way: its outline, as Post has
        strokeRoundRect(g, linkSendRect_, radius, COL_BORDER);
        g.DrawString(tr(L"Link"), -1, &buttonFont, linkSendRect_, &centred, &faintBrush);
    }
    drawButton(g, linkCancelRect_, tr(L"Cancel"), buttonFont, ButtonKind::Secondary, isHot(hoverMain_, linkCancelRect_),
               radius);
    if (state.empty()) return;
    Gdiplus::SolidBrush stateBrush(stateInk);
    if (!under) {
        Gdiplus::RectF all;
        g.MeasureString(beside.text.c_str(), -1, &textFont, Gdiplus::RectF(0, 0, 100000.0f, 100000.0f), &all);
        const float stateH = std::ceil(all.Height);
        g.DrawString(beside.text.c_str(), -1, &textFont,
                     Gdiplus::RectF(besideX, std::round(linkSendRect_.Y + (linkSendRect_.Height - stateH) / 2), besideRoom,
                                    stateH),
                     &lines, &stateBrush);
        return;
    }
    for (size_t k = 0; k < underRows.size(); k++) {
        drawOnBaseline(g, underRows[k], textFont, stateBrush, inkL, underBase + pitch * (float)k);
    }
}

void MinerGUI::linkFormForShot(bool open, const std::wstring& code, int state, const DiscordLink::Sent& answer) {
    linkCode_.set(Chars::fromWide(code));
    linkState_ = state == 1 ? LinkSendState::Linking : state == 2 ? LinkSendState::Refused : LinkSendState::Idle;
    linkRefusal_ = answer;
    if (open) {
        crewForm_ = false;
        linkForm_ = true;
        crewCaretOn_ = true;
        crewClicks_ = 0;
    } else {
        linkForm_ = false;
    }
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

}  // namespace SCMiner
