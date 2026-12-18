// The Star Citizen page's field for Game Telemetry's passphrase, under the
// channels: for when the game turns its own down, or Bedrock finds none in
// its settings - the player pastes the one the game's options show. What is
// kept shows as dots, and as it is while the field has the keys. Kept as the
// field is let go of - Enter, a click elsewhere, the window shut -; Esc
// leaves what was kept. Which passphrase goes when is the app's
// (GameTelemetry::passphraseToSend).
#include "GuiInternal.h"
#include "Lang.h"

namespace SCMiner {

void MinerGUI::setTelemetryPassphrase(const std::string& passphrase) {
    telemetryPassphrase_ = passphrase;
    if (settings_) InvalidateRect(settings_, nullptr, FALSE);
}

void MinerGUI::setGameTelemetryTurnedDown(const std::string& channel) {
    telemetryTurnedDownChannel_ = channel;
    if (settings_) InvalidateRect(settings_, nullptr, FALSE);
}

// The caret shown, its blink begun anew: it shows while it is typed at
void MinerGUI::passphraseTouched(HWND hwnd) {
    passphraseCaretOn_ = true;
    if (!hwnd) return;
    if (!headless_) SetTimer(hwnd, TIMER_PASSPHRASE_CARET, GetCaretBlinkTime(), nullptr);
    InvalidateRect(hwnd, nullptr, FALSE);
}

// A click in the field: the first gives it the keys with what is kept marked
// - a passphrase pasted then takes its place -; one while it has them puts
// the caret where it was
void MinerGUI::passphraseClick(HWND hwnd, float px) {
    if (!passphraseTyping_) {
        passphraseTyping_ = true;
        passphraseField_.set(Chars::fromUtf8(telemetryPassphrase_));
        passphraseField_.markAll();
    } else {
        Gdiplus::Bitmap scratch(1, 1, PixelFormat32bppPARGB);
        Gdiplus::Graphics g(&scratch);
        prepareGraphics(g);
        Gdiplus::Font font(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        const float insideX = passphraseRect_.X + scaleF(10);
        const std::u32string& text = passphraseField_.text();
        const TextLine all{0, text.size(), true};
        passphraseField_.moveTo(placeAt(all, px - insideX + passphraseShift_,
                                        [&](size_t place) { return typedAcross(g, font, text, all, place, insideX); }),
                                false);
    }
    if (!headless_) SetFocus(hwnd);   // the letters have to land here
    passphraseTouched(hwnd);
}

bool MinerGUI::passphraseKey(HWND hwnd, WPARAM key) {
    switch (key) {
        case VK_RETURN:
            endPassphraseTyping(true);
            return true;
        case VK_ESCAPE:
            endPassphraseTyping(false);
            return true;
        case VK_TAB:
        case VK_UP:
        case VK_DOWN:
            return true;   // (one field: nowhere to go)
        default:
            break;
    }
    if (fieldKey(passphraseField_, key, hwnd) == FieldKey::Other) return false;
    passphraseTouched(hwnd);
    return true;
}

void MinerGUI::passphraseChar(HWND hwnd, WPARAM typed) {
    if (fieldChar(passphraseField_, typed, passphraseHalf_)) passphraseTouched(hwnd);
}

// The field let go of: what it holds kept, its spaces at the ends off - or
// with `keep` false, what was kept stays. Either way the text typed is held
// no longer.
void MinerGUI::endPassphraseTyping(bool keep) {
    if (!passphraseTyping_) return;
    passphraseTyping_ = false;
    passphraseHalf_ = 0;
    const std::string typed = Chars::toUtf8(Chars::trimmed(passphraseField_.text()));
    passphraseField_.set(U"");
    if (keep && typed != telemetryPassphrase_) {
        telemetryPassphrase_ = typed;
        if (onTelemetryPassphrase_) onTelemetryPassphrase_(typed);
    }
    if (!settings_) return;
    KillTimer(settings_, TIMER_PASSPHRASE_CARET);
    InvalidateRect(settings_, nullptr, FALSE);
}

// Its label at `y`, and the field under it, `w` wide from `x`
void MinerGUI::drawPassphraseField(Gdiplus::Graphics& g, float x, float y, float w) {
    Gdiplus::Font labelFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font textFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT), faintBrush(COL_TEXT_FAINT);
    Gdiplus::StringFormat typedLine;   // (a typed space moves the caret on)
    typedLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap | Gdiplus::StringFormatFlagsMeasureTrailingSpaces);
    g.DrawString(tr(L"PASSPHRASE"), -1, &labelFont, Gdiplus::PointF(x + scaleF(4), y + scaleF(8)), &faintBrush);

    passphraseRect_ = Gdiplus::RectF(x, y + scaleF(24), w, scaleF(28));
    const float radius = scaleF(R_CONTROL);
    fillRoundRect(g, passphraseRect_, radius,
                  passphraseTyping_ || !isHot(hoverSettings_, passphraseRect_) ? COL_CARD_HI : COL_HOVER);
    if (passphraseTyping_) selectionFrame(g, passphraseRect_, radius);
    settingsHits_.push_back({passphraseRect_, HIT_PASSPHRASE, 0});

    const float x0 = passphraseRect_.X + scaleF(10), room = passphraseRect_.Width - scaleF(20);
    const float middle = passphraseRect_.Y + passphraseRect_.Height / 2;
    const float pad = lineLead(textFont);
    const float textY =
        std::round(middle - inkMiddle(tr(L"H"), textFamily(), Gdiplus::FontStyleRegular, scaleF(Type::BODY)));
    const Gdiplus::GraphicsState unclipped = g.Save();
    g.SetClip(Gdiplus::RectF(x0 - scaleF(2), passphraseRect_.Y, room + scaleF(4), passphraseRect_.Height));
    if (passphraseTyping_) {
        const std::u32string& text = passphraseField_.text();
        const TextLine whole{0, text.size(), true};
        const auto across = [&](size_t at) { return typedAcross(g, textFont, text, whole, at, x0); };
        const float caretX = across(passphraseField_.caret());
        passphraseShift_ = (std::max)(0.0f, caretX - room);
        const float left = x0 - passphraseShift_;
        if (passphraseField_.marked()) {
            Gdiplus::SolidBrush markBrush(tint(COL_ACCENT, 77));
            const float x1 = std::round(left + across(passphraseField_.markFrom()));
            const float x2 = std::round(left + across(passphraseField_.markTo()));
            const float markH = std::round(scaleF(18));
            g.FillRectangle(&markBrush, Gdiplus::RectF(x1, std::round(middle - markH / 2), x2 - x1, markH));
        }
        if (!text.empty()) {
            const std::wstring shown = Chars::toWide(text);
            g.DrawString(shown.c_str(), (INT)shown.size(), &textFont, Gdiplus::PointF(left - pad, textY), &typedLine,
                         &textBrush);
        }
        if (passphraseCaretOn_) {
            const float caretW = (std::max)(1.0f, std::floor(scaleF(1.5f)));
            const float caretH = std::round(scaleF(15));
            g.FillRectangle(&textBrush, Gdiplus::RectF(std::round(left + caretX), std::round(middle - caretH / 2),
                                                       caretW, caretH));
        }
    } else if (!telemetryPassphrase_.empty()) {
        // what is kept, a dot a character
        const std::wstring dots(Chars::fromUtf8(telemetryPassphrase_).size(), L'\u2022');
        g.DrawString(dots.c_str(), (INT)dots.size(), &textFont, Gdiplus::PointF(x0 - pad, textY), &typedLine,
                     &textBrush);
    } else {
        g.DrawString(tr(L"Read from the game"), -1, &textFont, Gdiplus::PointF(x0 - pad, textY), &typedLine,
                     &faintBrush);
    }
    g.Restore(unclipped);
}

}  // namespace SCMiner
