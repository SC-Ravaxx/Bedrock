// The keys of a field the window paints itself (FieldKeys.h)
#include "FieldKeys.h"
#include "GuiInternal.h"   // putOnClipboard

#include <algorithm>

namespace SCMiner {

size_t wideAt(const std::u32string& text, size_t at) {
    return Chars::toWide(text.substr(0, (std::min)(at, text.size()))).size();
}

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

FieldKey fieldKey(TextField& field, WPARAM key, HWND owner, bool locked) {
    const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    const bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0 && !alt;   // (AltGr is both, and types a character)
    return fieldKey(field, key, shift, ctrl, owner, locked);
}

FieldKey fieldKey(TextField& field, WPARAM key, bool shift, bool ctrl, HWND owner, bool locked) {
    const auto copy = [&]() {
        if (!field.marked()) return;
        std::wstring text = Chars::toWide(field.markedText());
#ifdef _WIN32
        // (a line break on Windows' clipboard is CR LF)
        std::wstring lines;
        for (wchar_t ch : text) {
            if (ch == L'\n') lines += L'\r';
            lines += ch;
        }
        text.swap(lines);
#endif
        putOnClipboard(owner, text);
    };
    const auto edited = [](bool changed) { return changed ? FieldKey::Edited : FieldKey::Kept; };
    switch (key) {
        case VK_LEFT:
            field.left(shift, ctrl);
            return FieldKey::Moved;
        case VK_RIGHT:
            field.right(shift, ctrl);
            return FieldKey::Moved;
        case VK_HOME:
        case VK_END:
            field.moveTo(key == VK_HOME ? 0 : field.text().size(), shift);
            return FieldKey::Moved;
        case VK_BACK:
            return edited(!locked && field.backspace(ctrl));
        case VK_DELETE:
            if (locked) return FieldKey::Kept;
            if (shift && field.marked()) copy();   // Shift+Del cuts
            return edited(field.erase(ctrl));
        case VK_INSERT:
            if (ctrl) copy();
            else if (shift && !locked) return edited(field.put(clipboardTyped(owner)));
            return FieldKey::Kept;
        case 'A':
            if (!ctrl) return FieldKey::Other;
            field.markAll();
            return FieldKey::Moved;
        case 'C':
            if (!ctrl) return FieldKey::Other;
            copy();
            return FieldKey::Kept;
        case 'X':
            if (!ctrl) return FieldKey::Other;
            if (locked) return FieldKey::Kept;
            copy();
            return edited(field.cut());
        case 'V':
            if (!ctrl) return FieldKey::Other;
            return edited(!locked && field.put(clipboardTyped(owner)));
        case 'Z':
            if (!ctrl) return FieldKey::Other;
            return edited(!locked && (shift ? field.redo() : field.undo()));
        case 'Y':
            if (!ctrl) return FieldKey::Other;
            return edited(!locked && field.redo());
        default:
            return FieldKey::Other;
    }
}

bool fieldChar(TextField& field, WPARAM typed, char32_t& half, bool locked) {
    char32_t c = (char32_t)typed;
    // Windows sends a character beyond the Basic Multilingual Plane as its
    // two halves, one after the other
    if (c >= 0xD800 && c <= 0xDBFF) {
        half = c;
        return false;
    }
    if (c >= 0xDC00 && c <= 0xDFFF) {
        if (half == 0) return false;
        c = 0x10000 + ((half - 0xD800) << 10) + (c - 0xDC00);
    }
    half = 0;
    // Enter, Backspace, Tab and Esc are keys, and Ctrl with a letter comes
    // as a control character as well: none of them is typed
    if (c < 0x20 || c == 0x7F) return false;
    return !locked && field.type(c);
}

}  // namespace SCMiner
