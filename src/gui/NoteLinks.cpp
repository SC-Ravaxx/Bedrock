// Links in a note: the link table, suggesting a link while typing, the
// suggestion popup, styling links and opening what a link names.
#include "GuiInternal.h"
#include "Lang.h"

namespace SCMiner {

// ---- links in a note ------------------------------------------------------
// Nobody types markup. Write "Laranite at Daymar for the Palatino Arms" and
// all three are links, because the app already knows every ore, every mining
// place and every recipe name in the build. The text stays a plain text file
// with nothing in it but what was typed.
//
// How: the note is cut into words, and every run of up to six words is looked
// up in a table built once from the game data. Longest run wins, so
// "Palatino Arms" is one link and not two, and a hit has to stand on word
// boundaries, so "Ita" inside "capital" is not a place.

const std::map<std::wstring, MinerGUI::NoteLink>& MinerGUI::linkTable() {
    static const std::map<std::wstring, NoteLink> table = [] {
        std::map<std::wstring, NoteLink> t;
        // Systems first, then places, then recipes, then ores: an ore name
        // wins where two kinds share a name, because that is what a mining
        // note means by it, and a system loses to everything.
        // A system is not a place in this table, it is the column beside one,
        // so systems are added from that column on their own.
        for (const auto& row : ORE_LOCATIONS) {
            NoteLink link;
            link.name = row.system;
            link.kind = 3;
            t[normaliseName(toW(row.system))] = link;
        }
        for (const auto& row : ORE_LOCATIONS) {
            NoteLink link;
            link.name = row.location;
            link.kind = 2;
            t[normaliseName(toW(row.location))] = link;
        }
        for (int b = 0; b < CRAFT_BLUEPRINT_COUNT; b++) {
            NoteLink link;
            link.name = CRAFT_BLUEPRINTS[b].name;
            link.kind = 1;
            link.index = b;
            t[normaliseName(toW(CRAFT_BLUEPRINTS[b].name))] = link;
        }
        for (int m = 0; m < CRAFT_MATERIAL_COUNT; m++) {
            NoteLink link;
            link.name = CRAFT_MATERIALS[m].name;
            link.kind = 0;
            link.index = m;
            t[normaliseName(toW(CRAFT_MATERIALS[m].name))] = link;
        }
        // A name of one or two letters would light up half a sentence
        for (auto it = t.begin(); it != t.end();) {
            it = (it->first.size() < 3) ? t.erase(it) : std::next(it);
        }
        return t;
    }();
    return table;
}

// ---- suggesting a link ----------------------------------------------------
// Recognising names in a note by itself would light up words nobody meant -
// there is an item called STOP, and "the better stop" is not it. So the app
// suggests and the writer decides: type a name, a small list drops under the
// caret, Enter or a click turns it into a link, carrying on typing does not.
//
// A confirmed link is written into the text as [[Name]]. Nobody types those
// brackets - the suggestion puts them there - but they are what makes the
// link survive the file being opened in Notepad, mailed, or edited outside.

// As many as are worth scrolling through: "palatino" alone is 23 recipes,
// and a list cut at five would put most of them out of reach.
static constexpr size_t SUGGEST_MAX = 24;

std::vector<MinerGUI::NoteLink> MinerGUI::suggestionsAt(const std::wstring& text, int caret) {
    std::vector<NoteLink> out;
    if (caret <= 0 || caret > (int)text.size()) return out;
    // Inside brackets already? Then it is a link and needs no suggesting.
    const size_t open = text.rfind(L"[[", (size_t)caret);
    if (open != std::wstring::npos) {
        const size_t close = text.find(L"]]", open);
        if (close == std::wstring::npos || close >= (size_t)caret) return out;
    }
    // The words that end at the caret, longest run first
    struct Word { size_t at, end; };
    std::vector<Word> words;
    size_t i = (size_t)caret;
    while (words.size() < 6 && i > 0) {
        size_t end = i;
        while (end > 0 && !iswalnum(text[end - 1])) {
            if (end == (size_t)caret) break;    // the caret must sit on a word
            end--;
        }
        if (end == 0 || !iswalnum(text[end - 1])) break;
        size_t start = end;
        while (start > 0 && iswalnum(text[start - 1])) start--;
        words.insert(words.begin(), {start, end});
        i = start;
        // only a single space may separate the words of a name
        if (i > 0 && text[i - 1] != L' ') break;
    }

    const auto& table = linkTable();
    auto add = [&](NoteLink link, size_t from) {
        for (const auto& had : out) {
            if (had.kind == link.kind && had.name == link.name) return;
        }
        link.at = from;
        link.len = (size_t)caret - from;
        out.push_back(link);
    };

    // A whole name that has been typed out wins, longest run of words first
    for (int n = (int)words.size(); n >= 1 && out.size() < SUGGEST_MAX; n--) {
        const size_t from = words[words.size() - n].at;
        const auto it = table.find(normaliseName(text.substr(from, (size_t)caret - from)));
        if (it != table.end()) add(it->second, from);
    }
    // ...and then what is still being typed, the way a phone offers a word
    // before it is finished. Three letters, or half the alphabet turns up.
    for (int n = (int)words.size(); n >= 1 && out.size() < SUGGEST_MAX; n--) {
        const size_t from = words[words.size() - n].at;
        const std::wstring prefix = normaliseName(text.substr(from, (size_t)caret - from));
        if (prefix.size() < 3) continue;
        for (auto it = table.lower_bound(prefix); it != table.end(); ++it) {
            if (it->first.compare(0, prefix.size(), prefix) != 0) break;
            add(it->second, from);
            if (out.size() >= SUGGEST_MAX) break;
        }
    }
    // Last, a word from the MIDDLE or the end of a name. Nothing is called
    // "Daystar", but four recipes end in it, and knowing that they begin with
    // "Palatino Arms" is exactly what a suggestion is meant to spare you.
    // These come after the ones that start with what was typed, which is the
    // better guess, and the table is short enough to walk on a keystroke.
    for (int n = (int)words.size(); n >= 1 && out.size() < SUGGEST_MAX; n--) {
        const size_t from = words[words.size() - n].at;
        const std::wstring word = normaliseName(text.substr(from, (size_t)caret - from));
        if (word.size() < 3) continue;
        for (const auto& entry : table) {
            for (size_t p = entry.first.find(word); p != std::wstring::npos;
                 p = entry.first.find(word, p + 1)) {
                if (p == 0 || entry.first[p - 1] == L' ') {   // a word, not a fragment
                    add(entry.second, from);
                    break;
                }
            }
            if (out.size() >= SUGGEST_MAX) break;
        }
    }
    return out;
}

std::vector<MinerGUI::NoteLink> MinerGUI::bracketLinksIn(const std::wstring& text) {
    std::vector<NoteLink> out;
    size_t i = 0;
    while (true) {
        const size_t open = text.find(L"[[", i);
        if (open == std::wstring::npos) break;
        const size_t close = text.find(L"]]", open + 2);
        if (close == std::wstring::npos) break;
        const std::wstring name = text.substr(open + 2, close - open - 2);
        if (name.find_first_of(L"\r\n") == std::wstring::npos) {
            const auto& table = linkTable();
            const auto it = table.find(normaliseName(name));
            if (it != table.end()) {
                NoteLink link = it->second;
                link.at = open;
                link.len = close + 2 - open;
                out.push_back(link);
            }
        }
        i = close + 2;
    }
    return out;
}

LRESULT CALLBACK MinerGUI::SuggestProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (g_guiInstance) return g_guiInstance->handleSuggestMessage(hwnd, uMsg, wParam, lParam);
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

LRESULT MinerGUI::handleSuggestMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc;
            GetClientRect(hwnd, &rc);
            Gdiplus::Graphics g(hdc);
            g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
            // A raised surface over the note, lit along its top edge and
            // with a rim of light round it - the glass of the sheets, as far
            // as a square little window of its own can carry it. The rim is
            // drawn before the smoothing is on, so it lands on whole pixels.
            Gdiplus::SolidBrush back(COL_CARD_HI);
            g.FillRectangle(&back, 0, 0, rc.right, rc.bottom);
            {
                const Gdiplus::RectF sheen(0, 0, (float)rc.right, scaleF(28));
                Gdiplus::LinearGradientBrush light(sheen, tint(COL_GLASS_RIM, 16), tint(COL_GLASS_RIM, 0),
                                                   Gdiplus::LinearGradientModeVertical);
                g.FillRectangle(&light, sheen);
            }
            Gdiplus::Pen edge(COL_GLASS_RIM, 1.0f);
            g.DrawRectangle(&edge, 0, 0, rc.right - 1, rc.bottom - 1);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);

            Gdiplus::Font nameFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            Gdiplus::Font kindFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            Gdiplus::SolidBrush textBrush(COL_TEXT);
            Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
            Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
            Gdiplus::StringFormat rightAlign;
            rightAlign.SetAlignment(Gdiplus::StringAlignmentFar);

            const float rowH = scaleF(SUGGEST_ROW);
            const int found = (int)suggestions_.size();
            const int shown = (std::min)(found, SUGGEST_ROWS);
            for (int vis = 0; vis < shown; vis++) {
                const int i = suggestTop_ + vis;
                if (i >= found) break;
                const float y = scaleF(4) + vis * rowH;
                if (i == suggestChoice_) {
                    // the one Enter will take, marked the way the picked
                    // note is marked in the tree
                    selectionFrame(g, Gdiplus::RectF(scaleF(4), y, (float)rc.right - scaleF(8), rowH),
                                   scaleF(R_CONTROL));
                }
                const NoteLink& link = suggestions_[i];
                Gdiplus::SolidBrush dotBrush(linkColour(link));
                g.FillEllipse(&dotBrush, scaleF(10), y + rowH / 2 - scaleF(3), scaleF(6), scaleF(6));
                g.DrawString(toW(link.name).c_str(), -1, &nameFont,
                             Gdiplus::PointF(scaleF(24), y + scaleF(3)),
                             i == suggestChoice_ ? &textBrush : &dimBrush);
                const wchar_t* what = (link.kind == 0)   ? tr(L"ore")
                                     : (link.kind == 1) ? tr(L"recipe")
                                     : (link.kind == 3) ? tr(L"system")
                                                        : tr(L"location");
                Gdiplus::RectF r(0, y + scaleF(5), (float)rc.right - scaleF(10), rowH);
                g.DrawString(what, -1, &kindFont, r, &rightAlign,
                             i == suggestChoice_ ? &dimBrush : &faintBrush);
            }
            {
                Gdiplus::Font hintFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular,
                                       Gdiplus::UnitPixel);
                Gdiplus::RectF r(scaleF(8), (float)rc.bottom - scaleF(17), (float)rc.right - scaleF(16), scaleF(16));
                // With more found than fit, say where in the list you are -
                // otherwise the eight on screen look like all there is
                std::wstring hint = tr(L"Enter to link  ·  Keep typing to ignore");
                if (found > shown) {
                    hint = tr(L"Enter to link  ·  ") + std::to_wstring(suggestChoice_ + 1) +
                           tr(L" of ") + std::to_wstring(found) + tr(L"  ·  Scroll for more");
                }
                g.DrawString(hint.c_str(), -1, &hintFont, r, nullptr, &faintBrush);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_MOUSEMOVE: {
            const int row = (int)(((float)(short)HIWORD(lParam) - scaleF(4)) / scaleF(SUGGEST_ROW));
            const int i = suggestTop_ + row;
            if (row >= 0 && row < SUGGEST_ROWS && i < (int)suggestions_.size() && i != suggestChoice_) {
                suggestChoice_ = i;
                InvalidateRect(hwnd, nullptr, TRUE);
            }
            return 0;
        }
        case WM_LBUTTONDOWN: {
            const int row = (int)(((float)(short)HIWORD(lParam) - scaleF(4)) / scaleF(SUGGEST_ROW));
            const int i = suggestTop_ + row;
            if (row >= 0 && row < SUGGEST_ROWS && i < (int)suggestions_.size()) {
                suggestChoice_ = i;
                acceptSuggestion();
            }
            return 0;
        }
        case WM_MOUSEWHEEL:
            // Only arrives here if the list ever holds the focus; the note
            // holds it in practice, so the wheel is caught in the message loop
            moveSuggestion(GET_WHEEL_DELTA_WPARAM(wParam) > 0 ? -3 : 3, false);
            return 0;
        case WM_MOUSEACTIVATE:
            // Clicking the list must not take the caret out of the note
            return MA_NOACTIVATE;
    }
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

void MinerGUI::styleNoteLinks() {
    if (!notesEdit_ || headless_) return;
    const std::wstring text = noteText();
    const auto links = bracketLinksIn(text);

    CHARRANGE keep = {0, 0};
    SendMessageW(notesEdit_, EM_EXGETSEL, 0, (LPARAM)&keep);
    styling_ = true;
    SendMessageW(notesEdit_, WM_SETREDRAW, FALSE, 0);

    auto format = [&](long from, long to, DWORD effects, COLORREF colour) {
        CHARRANGE r = {from, to};
        SendMessageW(notesEdit_, EM_EXSETSEL, 0, (LPARAM)&r);
        CHARFORMAT2W cf = {};
        cf.cbSize = sizeof(cf);
        cf.dwMask = CFM_COLOR | CFM_LINK | CFM_HIDDEN | CFM_UNDERLINE;
        cf.dwEffects = effects;
        cf.crTextColor = colour;
        SendMessageW(notesEdit_, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
    };

    // everything plain first, so a link that was edited away stops being one
    format(0, -1, 0, CR_EDIT_TEXT);
    for (const auto& link : links) {
        const long at = (long)link.at, end = (long)(link.at + link.len);
        if (hideBrackets_) {
            format(at, at + 2, CFE_HIDDEN, CR_EDIT_TEXT);
            format(end - 2, end, CFE_HIDDEN, CR_EDIT_TEXT);
        }
        const Gdiplus::Color tint = linkColour(link);
        format(at + 2, end - 2, CFE_LINK | CFE_UNDERLINE,
               RGB(tint.GetR(), tint.GetG(), tint.GetB()));
    }

    SendMessageW(notesEdit_, EM_EXSETSEL, 0, (LPARAM)&keep);
    SendMessageW(notesEdit_, WM_SETREDRAW, TRUE, 0);
    styling_ = false;
    InvalidateRect(notesEdit_, nullptr, TRUE);

    // The one thing that would be unforgivable: hidden text not coming back
    // out of the control, so that saving quietly drops every link. Checked
    // once, on the first note that has one, and hiding is given up if so.
    if (hideBrackets_ && !links.empty()) {
        if (bracketLinksIn(noteText()).size() != links.size()) {
            hideBrackets_ = false;
            styleNoteLinks();
        }
    }
}

Gdiplus::Color MinerGUI::linkColour(const NoteLink& link) {
    if (link.kind == 0) return getMineralColor(link.name);
    if (link.kind == 1) return COL_ACCENT;
    if (link.kind == 3) return COL_GREEN;    // a whole system, not one rock
    return COL_TEXT;
}

void MinerGUI::openLinkRange(long from, long to) {
    if (!notesEdit_ || to <= from) return;
    std::wstring buffer((size_t)(to - from) + 1, L' ');
    TEXTRANGEW range = {};
    range.chrg.cpMin = from;
    range.chrg.cpMax = to;
    range.lpstrText = buffer.data();
    const LRESULT got = SendMessageW(notesEdit_, EM_GETTEXTRANGE, 0, (LPARAM)&range);
    if (got <= 0) return;
    buffer.resize((size_t)got);
    const auto& table = linkTable();
    const auto it = table.find(normaliseName(buffer));
    if (it != table.end()) openLink(it->second);
}

void MinerGUI::moveSuggestion(int delta, bool wrap) {
    const int n = (int)suggestions_.size();
    if (n <= 0) return;
    int next = suggestChoice_ + delta;
    if (wrap) next = ((next % n) + n) % n;
    else next = std::clamp(next, 0, n - 1);
    suggestChoice_ = next;
    // Drag the drawn window along so the choice stays on screen
    const int shown = (std::min)(n, SUGGEST_ROWS);
    if (suggestChoice_ < suggestTop_) suggestTop_ = suggestChoice_;
    if (suggestChoice_ >= suggestTop_ + shown) suggestTop_ = suggestChoice_ - shown + 1;
    suggestTop_ = std::clamp(suggestTop_, 0, n - shown);
    if (notesSuggest_) InvalidateRect(notesSuggest_, nullptr, TRUE);
}

void MinerGUI::hideSuggestions() {
    suggestions_.clear();
    suggestChoice_ = 0;
    suggestTop_ = 0;
    if (notesSuggest_) ShowWindow(notesSuggest_, SW_HIDE);
}

void MinerGUI::updateSuggestions(bool forShot) {
    // Hidden windows offer nothing - except to the screenshot run, which
    // asks for the list on purpose (suggestInNoteForShot)
    if (!notesEdit_ || (headless_ && !forShot) || noteIndex_ < 0) return;
    DWORD from = 0, to = 0;
    SendMessageW(notesEdit_, EM_GETSEL, (WPARAM)&from, (LPARAM)&to);
    if (from != to) {                       // a selection is not a caret
        hideSuggestions();
        return;
    }
    suggestions_ = suggestionsAt(noteText(), (int)from);
    if (suggestions_.empty()) {
        hideSuggestions();
        return;
    }
    suggestChoice_ = 0;
    suggestTop_ = 0;
    if (!notesSuggest_) {
        notesSuggest_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"BedrockSuggest", L"",
                                        WS_POPUP, 0, 0, 10, 10, notes_, nullptr, hInstance_, nullptr);
        if (!notesSuggest_) return;
        roundPopupCorners(notesSuggest_);
    }
    // Under the caret, in screen coordinates
    POINTL caret = {};
    SendMessageW(notesEdit_, EM_POSFROMCHAR, (WPARAM)&caret, (LPARAM)from);
    POINT at = {caret.x, caret.y};
    ClientToScreen(notesEdit_, &at);

    int width = scale(190);
    {
        HDC dc = GetDC(notesSuggest_);
        Gdiplus::Graphics g(dc);
        Gdiplus::Font nameFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        for (const auto& link : suggestions_) {
            Gdiplus::RectF w;
            g.MeasureString(toW(link.name).c_str(), -1, &nameFont, Gdiplus::PointF(0, 0), &w);
            width = (std::max)(width, scale(90) + (int)w.Width);
        }
        ReleaseDC(notesSuggest_, dc);
    }
    const int shownRows = (std::min)((int)suggestions_.size(), SUGGEST_ROWS);
    const int height = scale(8) + shownRows * scale(SUGGEST_ROW) + scale(18);
    SetWindowPos(notesSuggest_, HWND_TOPMOST, at.x, at.y + scale(18), width, height,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(notesSuggest_, nullptr, TRUE);
}

void MinerGUI::acceptSuggestion() {
    if (suggestions_.empty() || !notesEdit_) return;
    NoteLink link = suggestions_[std::clamp(suggestChoice_, 0, (int)suggestions_.size() - 1)];

    // The list was worked out when the last letter arrived. A click or an
    // arrow key since then moves the caret and changes nothing else, so
    // nothing recomputes it - and the piece of text about to be cut out
    // would be the wrong one. It is worked out again here against what the
    // control holds at this moment, and if the name is not on offer there
    // any more, nothing is written: a note left alone beats a note cut in
    // the wrong place.
    DWORD caret = 0, other = 0;
    SendMessageW(notesEdit_, EM_GETSEL, (WPARAM)&caret, (LPARAM)&other);
    bool current = false;
    if (caret == other) {
        for (const auto& fresh : suggestionsAt(noteText(), (int)caret)) {
            if (fresh.kind == link.kind && fresh.name == link.name) {
                link = fresh;
                current = true;
                break;
            }
        }
    }
    hideSuggestions();
    if (!current) return;

    // Replace what was typed with the name as the table spells it, in
    // brackets. EM_REPLACESEL keeps this on the edit control's undo stack,
    // so ctrl+Z takes it back like any other typing.
    const std::wstring replacement = L"[[" + toW(link.name) + L"]]";
    SendMessageW(notesEdit_, EM_SETSEL, (WPARAM)link.at, (LPARAM)(link.at + link.len));
    SendMessageW(notesEdit_, EM_REPLACESEL, TRUE, (LPARAM)replacement.c_str());

    // Read back what actually went in. A link that opens and never closes is
    // worse than no link at all, because everything typed afterwards lands
    // inside it. If less went in than was handed over, the rest goes in
    // behind it.
    {
        std::wstring got(replacement.size() + 1, L'\0');
        TEXTRANGEW range = {};
        range.chrg.cpMin = (LONG)link.at;
        range.chrg.cpMax = (LONG)(link.at + replacement.size());
        range.lpstrText = got.data();
        const LRESULT read = SendMessageW(notesEdit_, EM_GETTEXTRANGE, 0, (LPARAM)&range);
        got.resize(read > 0 ? (size_t)read : 0);
        if (got != replacement && got.size() < replacement.size() &&
            replacement.compare(0, got.size(), got) == 0) {
            const long end = (long)(link.at + got.size());
            const std::wstring rest = replacement.substr(got.size());
            SendMessageW(notesEdit_, EM_SETSEL, (WPARAM)end, (LPARAM)end);
            SendMessageW(notesEdit_, EM_REPLACESEL, TRUE, (LPARAM)rest.c_str());
        }
    }
    SetFocus(notesEdit_);
    noteDirty_ = true;
    styleNoteLinks();
    if (notes_) InvalidateRect(notes_, nullptr, TRUE);
}

std::wstring MinerGUI::noteText() const {
    // Hidden windows read the note as filed - except while the screenshot
    // run types into one (suggestInNoteForShot): the letters are in the
    // editor, not yet in the file
    if (notesEdit_ && (!headless_ || typingForShot_)) {
        // Read in the control's own character space, where a paragraph break
        // is ONE character. WM_GETTEXT hands back CR+LF pairs, and every
        // position computed on that string is off by one per line above it,
        // so an accepted suggestion would replace the wrong letters.
        GETTEXTLENGTHEX lengthOf = {GTL_DEFAULT | GTL_NUMCHARS, 1200};
        const int length = (int)SendMessageW(notesEdit_, EM_GETTEXTLENGTHEX, (WPARAM)&lengthOf, 0);
        if (length <= 0) return {};
        std::wstring wide;
        wide.resize((size_t)length + 1);
        GETTEXTEX get = {};
        get.cb = (DWORD)((length + 1) * sizeof(wchar_t));
        get.flags = GT_DEFAULT;
        get.codepage = 1200;
        const int got = (int)SendMessageW(notesEdit_, EM_GETTEXTEX, (WPARAM)&get, (LPARAM)wide.data());
        wide.resize((size_t)(std::max)(0, got));
        return wide;
    }
    if (noteFolder_ < 0 || noteIndex_ < 0) return {};
    return toW(book_.body(noteFolder_, noteIndex_));
}

// What goes into the file: every kind of line break as CR+LF, the way every
// other Windows text file has it
std::wstring MinerGUI::toFileText(const std::wstring& s) {
    std::wstring out;
    out.reserve(s.size() + 16);
    for (size_t i = 0; i < s.size(); i++) {
        const wchar_t c = s[i];
        if (c == L'\r') {
            out += L"\r\n";
            if (i + 1 < s.size() && s[i + 1] == L'\n') i++;
        } else if (c == L'\n') {
            out += L"\r\n";
        } else {
            out += c;
        }
    }
    return out;
}

void MinerGUI::openLink(const NoteLink& link) {
    if (link.kind == 0) {
        showOreFinderFor(CRAFT_MATERIALS[link.index].locationName);
    } else if (link.kind == 1) {
        if (!craftingVisible_) toggleCrafting();
        openBlueprint(link.index);
        if (crafting_) {
            SetForegroundWindow(crafting_);
            InvalidateRect(crafting_, nullptr, TRUE);
        }
    } else if (link.kind == 2) {
        showPlaceFinderFor(link.name);
    } else if (link.kind == 3) {
        showSystemFinderFor(link.name);
    }
}

void MinerGUI::openLinkAt(int character) {
    if (character < 0) return;
    for (const auto& link : bracketLinksIn(noteText())) {
        if ((size_t)character >= link.at && (size_t)character <= link.at + link.len) {
            openLink(link);
            return;
        }
    }
}

void MinerGUI::showSystemFinderFor(const std::string& system) {
    // The Ore Finder already carries a row of systems along its top; a system
    // named in a note simply presses the one it names.
    std::string upper = system;
    for (auto& c : upper) c = (char)toupper((unsigned char)c);
    plannerPlace_.clear();
    plannerSystem_ = upper;
    // (the list of places stays on its tab, on a place of that system, and
    // the player's own system waits until they move on)
    plannerPresetFor_ = plannerPresetKey();
    if (plannerByPlace_) {
        plannerPlaceScroll_ = 0;
        settlePlannerPlace();
    }
    if (!plannerVisible_) togglePlanner();
    else if (planner_) {
        InvalidateRect(planner_, nullptr, TRUE);
        SetForegroundWindow(planner_);
    }
}

void MinerGUI::showPlaceFinderFor(const std::string& place) {
    const std::string named = placeNamed(place);
    plannerPlace_ = named.empty() ? place : named;
    plannerSystem_ = "ALL";
    // ...on the list of places, picked there and brought into view
    plannerByPlace_ = true;
    plannerUex_ = false;
    plannerPlacePick_ = plannerPlace_;
    plannerRevealPlace_ = true;
    plannerPresetFor_ = plannerPresetKey();
    if (!plannerVisible_) togglePlanner();
    else if (planner_) {
        InvalidateRect(planner_, nullptr, TRUE);
        SetForegroundWindow(planner_);
    }
}

}  // namespace SCMiner
