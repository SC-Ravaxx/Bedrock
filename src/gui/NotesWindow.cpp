// The notes window: making and placing it, opening, saving and naming a
// note, painting the notebook, and the window's messages. Pictures, links
// and files of notes are in NotesMedia.cpp, NoteLinks.cpp and DataFiles.cpp.
#include "Cockpit.h"
#include "GuiInternal.h"
#include "Lang.h"

namespace SCMiner {

#define ID_EDIT_NOTE       1030
#define ID_EDIT_NOTE_NAME  1031
#define TIMER_NOTE_SAVE    7

#define TIMER_CONFIRM      9

// ===================== Blueprints =====================================
// What the mined ore is FOR. The left column is every material a recipe in
// this build asks for, with the number of recipes behind it; the right one
// is those recipes, with every slot spelled out. Typing filters by name.

// ---- the notebook ---------------------------------------------------------
// Folders on the left, the note itself on the right in a real edit control -
// so selection, the clipboard, undo and the mouse wheel all behave the way
// they do everywhere else, instead of being reinvented badly. What is drawn
// here is the tree and the frame around it.

namespace {

// The edit control hands back CRLF; the files keep it, and a file written
// elsewhere with bare newlines is brought up to CRLF on the way in, or the
// control shows a row of boxes instead of line breaks.
std::wstring toCrLf(const std::wstring& s) {
    std::wstring out;
    out.reserve(s.size() + 16);
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == L'\n' && (i == 0 || s[i - 1] != L'\r')) out += L'\r';
        out += s[i];
    }
    return out;
}

}  // namespace

std::string MinerGUI::fromW(const std::wstring& s) {
    if (s.empty()) return {};
    const int need = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    if (need <= 0) return {};
    std::string out;
    out.resize((size_t)need);
    WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), out.data(), need, nullptr, nullptr);
    return out;
}

LRESULT CALLBACK MinerGUI::NotesProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (g_guiInstance) return g_guiInstance->handleNotesMessage(hwnd, uMsg, wParam, lParam);
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

bool MinerGUI::createNotes() {
    if (notes_) return true;
    // no taller than the screen the main window is on (ToolWindows.cpp)
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_SIZEBOX | WS_CLIPCHILDREN;
    const SIZE size = toolWindowSize(style, NOTES_WIDTH, NOTES_HEIGHT, 0, workAreaOf(hwnd_));
    notes_ = CreateWindowExW(0, L"SCMinerNotes", tr(L"Bedrock · Notes"),
                             style, CW_USEDEFAULT, CW_USEDEFAULT, size.cx, size.cy,
                             hwnd_, nullptr, hInstance_, nullptr);
    if (!notes_) {
        std::cerr << "[GUI] notes window failed: " << GetLastError() << std::endl;
        return false;
    }
    BOOL darkMode = TRUE;
    DwmSetWindowAttribute(notes_, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &darkMode, sizeof(darkMode));

    // Monospaced, because half of what anyone writes down here is coordinates
    // and quantities that only line up in a fixed pitch
    if (!notesFont_) {
        notesFont_ = CreateFontW(-scale(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                 CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
    }
    // Rich edit, for one reason only: it can hide characters and mark a run
    // as a link, which is what lets a note read "Daymar" and still be a plain
    // file that says [[Daymar]].
    // Every message to this control goes through SendMessageW, not
    // SendMessage: this build does not define UNICODE, so SendMessage is
    // the ANSI entry point, and a wide string handed to a Unicode window
    // through it arrives as its first character and a terminator.
    static HMODULE richEditDll = LoadLibraryW(L"Msftedit.dll");
    (void)richEditDll;
    notesEdit_ = CreateWindowExW(0, L"RICHEDIT50W", L"",
                                 WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE |
                                     ES_AUTOVSCROLL | ES_WANTRETURN | ES_NOHIDESEL,
                                 0, 0, 10, 10, notes_, (HMENU)ID_EDIT_NOTE, hInstance_, nullptr);
    notesName_ = CreateWindowExW(0, L"EDIT", L"",
                                 WS_CHILD | ES_AUTOHSCROLL,
                                 0, 0, 10, 10, notes_, (HMENU)ID_EDIT_NOTE_NAME, hInstance_, nullptr);
    if (notesFont_) SendMessage(notesName_, WM_SETFONT, (WPARAM)controlFont_, TRUE);
    SendMessageW(notesEdit_, EM_EXLIMITTEXT, 0, 0x400000);   // no 32k cap
    SendMessageW(notesEdit_, EM_SETBKGNDCOLOR, 0, (LPARAM)CR_NOTE_BG);
    SendMessageW(notesEdit_, EM_AUTOURLDETECT, FALSE, 0);
    // EN_LINK is how a click on a link reaches us; EN_CHANGE the typing
    SendMessageW(notesEdit_, EM_SETEVENTMASK, 0, ENM_CHANGE | ENM_LINK);
    {
        // The face and colour of ordinary text. A rich edit control ignores
        // WM_CTLCOLOREDIT, so this is where it is said.
        CHARFORMAT2W cf = {};
        cf.cbSize = sizeof(cf);
        cf.dwMask = CFM_FACE | CFM_SIZE | CFM_COLOR | CFM_BOLD | CFM_ITALIC | CFM_UNDERLINE;
        cf.yHeight = 10 * 20;                 // ten points, in twips
        cf.crTextColor = CR_EDIT_TEXT;
        wcscpy_s(cf.szFaceName, L"Consolas");
        SendMessageW(notesEdit_, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);
    }
    // Rich edit has no margins message; a smaller text rectangle is the way
    {
        RECT inset = {0, 0, 0, 0};
        SendMessageW(notesEdit_, EM_SETRECT, 0, (LPARAM)&inset);
    }
    SendMessage(notesName_, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(8, 8));
    book_.load();
    placeNotes();
    layoutNotes();
    return true;
}

void MinerGUI::placeNotes() {
    if (headless_) {
        SetWindowPos(notes_, HWND_BOTTOM, -32000, -31000, 0, 0,
                     SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        return;
    }
    RECT main, mine;
    GetWindowRect(hwnd_, &main);
    GetWindowRect(notes_, &mine);
    const int w = mine.right - mine.left, h = mine.bottom - mine.top;
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi);
    int x = main.right + scale(12);
    if (x + w > mi.rcWork.right) x = (std::max)((long)mi.rcWork.left, main.left - w - scale(12));
    int y = main.top;
    if (y + h > mi.rcWork.bottom) y = (std::max)((long)mi.rcWork.top, mi.rcWork.bottom - h);
    SetWindowPos(notes_, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void MinerGUI::toggleNotes() {
    if (!notes_ && !createNotes()) return;
    notesVisible_ = !notesVisible_;
    railRepaint();   // the rail shows it open or shut
    if (notesVisible_) {
        book_.load();
        // Reopening lands where it was left, when that note is still there
        if (noteFolder_ >= (int)book_.folders().size()) noteFolder_ = -1;
        if (noteFolder_ >= 0 && noteIndex_ >= (int)book_.folders()[noteFolder_].notes.size()) {
            noteIndex_ = -1;
        }
        placeNotes();
        // Over the game it comes up without the keys (bringUpOverGame).
        // With no note open the window itself listens, so that the first
        // letter can start one; with a note open the caret belongs in it.
        if (!bringUpOverGame(notes_)) {
            ShowWindow(notes_, SW_SHOW);
            SetForegroundWindow(notes_);
            if (noteIndex_ < 0) SetFocus(notes_);
            else if (notesEdit_ && !headless_) SetFocus(notesEdit_);
        }
        layoutNotes();
        InvalidateRect(notes_, nullptr, TRUE);
    } else {
        saveNote();
        hideSuggestions();
        ShowWindow(notes_, SW_HIDE);
    }
}

void MinerGUI::layoutNotes() {
    if (!notes_) return;
    RECT rc;
    GetClientRect(notes_, &rc);
    const int M = scale(MARGIN);
    const int leftW = scale(NOTES_TREE_WIDTH);
    const int editX = M + leftW + scale(14);
    const int top = scale(100);
    if (notesEdit_) {
        const bool show = (noteIndex_ >= 0) && !headless_;
        // Hiding the control that holds the focus leaves the focus nowhere, and a
        // key pressed after that reaches no window at all - typing to start a note
        // would then do nothing.
        if (!show && notesVisible_ && GetFocus() == notesEdit_) SetFocus(notes_);
        ShowWindow(notesEdit_, show ? SW_SHOW : SW_HIDE);
        const int rail = (int)mediaRailWidth() + (mediaRailWidth() > 0 ? scale(10) : 0);
        MoveWindow(notesEdit_, editX + scale(8), top + scale(8),
                   (std::max)(scale(40), (int)rc.right - M - editX - scale(16) - rail),
                   (std::max)(scale(40), (int)rc.bottom - top - scale(46)), TRUE);
    }
}

void MinerGUI::openNote(int folder, int note) {
    saveNote();
    hideSuggestions();
    noteFolder_ = folder;
    noteIndex_ = note;
    noteDirty_ = false;
    noteReveal_ = true;
    if (notesEdit_) {
        loadingNote_ = true;
        if (note >= 0) {
            SetWindowTextW(notesEdit_, toCrLf(toW(book_.body(folder, note))).c_str());
        } else {
            SetWindowTextW(notesEdit_, L"");
        }
        loadingNote_ = false;
    }
    styleNoteLinks();
    layoutNotes();
    // Whoever opened it wants to write in it: the caret goes where the
    // typing is expected to land, rather than leaving it on the window.
    if (note >= 0 && notesVisible_ && !headless_ && notesEdit_) SetFocus(notesEdit_);
    if (notes_) InvalidateRect(notes_, nullptr, TRUE);
}

void MinerGUI::saveNote() {
    if (!noteDirty_ || !notesEdit_ || noteIndex_ < 0) return;
    // A save that cannot be written marks the note (NoteBook::saveOf): the
    // line under its name says so, and the typed text stays in the editor for
    // the next save. Left set, noteDirty_ would carry the typing into
    // whatever note the indexes point at after a move.
    book_.writeBody(noteFolder_, noteIndex_, fromW(toFileText(noteText())));
    noteDirty_ = false;
    if (notes_) InvalidateRect(notes_, nullptr, TRUE);
}

bool MinerGUI::startTypedNote() {
    // Somewhere to put it: the folder that is picked, else the first one,
    // else one made for the purpose.
    int folder = noteFolder_;
    if (folder < 0 || folder >= (int)book_.folders().size()) {
        folder = book_.folders().empty() ? book_.addFolder("Notes") : 0;
    }
    if (folder < 0) return false;

    const std::time_t now = std::time(nullptr);
    std::tm local = {};
    localtime_s(&local, &now);
    char today[16] = {};
    std::strftime(today, sizeof(today), "%Y-%m-%d", &local);

    const int made = book_.addNote(folder, std::string("New Note ") + today);
    if (made < 0) return false;
    noteFolder_ = folder;
    openNote(folder, made);
    if (notesEdit_) SetFocus(notesEdit_);
    return true;
}

void MinerGUI::startNaming(int mode, const std::wstring& initial) {
    if (!notesName_) return;
    nameMode_ = mode;
    const int M = scale(MARGIN);
    // Inset into the card drawn behind it: a single-line edit control puts
    // its text at the top of its own rectangle, so the padding has to come
    // from making the control smaller than the box the eye sees.
    MoveWindow(notesName_, M + scale(7), scale(66), scale(NOTES_TREE_WIDTH) - scale(14),
               scale(22), TRUE);
    SetWindowTextW(notesName_, initial.c_str());
    ShowWindow(notesName_, SW_SHOW);
    SetFocus(notesName_);
    SendMessage(notesName_, EM_SETSEL, 0, -1);
    InvalidateRect(notes_, nullptr, TRUE);
}

void MinerGUI::commitNaming() {
    if (!nameMode_ || !notesName_) return;
    wchar_t buffer[256] = {};
    GetWindowTextW(notesName_, buffer, 255);
    const std::string name = fromW(buffer);
    const int mode = nameMode_;
    nameMode_ = 0;
    ShowWindow(notesName_, SW_HIDE);
    if (!name.empty()) {
        if (mode == 1) {
            const int made = book_.addFolder(name);
            if (made >= 0) {
                noteFolder_ = made;
                noteIndex_ = -1;
                noteReveal_ = true;
            }
        } else if (mode == 2 && noteFolder_ >= 0) {
            const int made = book_.addNote(noteFolder_, name);
            if (made >= 0) openNote(noteFolder_, made);
        } else if (mode == 3 && noteFolder_ >= 0) {
            book_.renameFolder(noteFolder_, name);
        } else if (mode == 4 && noteFolder_ >= 0 && noteIndex_ >= 0) {
            book_.renameNote(noteFolder_, noteIndex_, name);
        }
    }
    SetFocus(notes_);
    layoutNotes();
    InvalidateRect(notes_, nullptr, TRUE);
}

void MinerGUI::paintNotesTo(HDC hdc) {
    paintNotes(hdc);
}

void MinerGUI::paintNotes(HDC hdc) {
    RECT rc;
    GetClientRect(notes_, &rc);
    const int cw = rc.right, ch = rc.bottom;

    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBitmap = CreateCompatibleBitmap(hdc, cw, ch);
    HBITMAP oldBitmap = (HBITMAP)SelectObject(memDC, memBitmap);
    {
        Gdiplus::Graphics g(memDC);
        prepareGraphics(g);
        Gdiplus::SolidBrush bgBrush(COL_BG);
        g.FillRectangle(&bgBrush, 0, 0, cw, ch);
        noteHits_.clear();
        drawNotes(g, cw, ch);
    }
    BitBlt(hdc, 0, 0, cw, ch, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBitmap);
    DeleteObject(memBitmap);
    DeleteDC(memDC);
}

namespace {

// The left column, px at 100 % (mockup_notes_cockpit.py)
constexpr float NOTE_ROW = 44.0f;          // a note's row, and a thrown-away thing's
constexpr float NOTE_PANEL_GAP = 12.0f;    // between two panels
constexpr float NOTE_PANEL_FOOT = 8.0f;    // under a panel's last row, clear of its cut corner
constexpr float NOTE_PANEL_SHUT = 34.0f;   // a closed or empty panel: the head alone

float notePanelHeight(int rows, float s) {
    return rows > 0 ? (cockpit::HEAD_H + 1.0f + NOTE_ROW * (float)rows + NOTE_PANEL_FOOT) * s : NOTE_PANEL_SHUT * s;
}

// The part of a row the column's view shows: what of it can be clicked
Gdiplus::RectF inView(const Gdiplus::RectF& r, const Gdiplus::RectF& view) {
    const float top = (std::max)(r.Y, view.Y), bottom = (std::min)(r.GetBottom(), view.GetBottom());
    return Gdiplus::RectF(r.X, top, r.Width, (std::max)(0.0f, bottom - top));
}

// A raised ground with a 2 px mark at its left, inside a panel's cut corners where it has them: a picked folder's
// head, the foot's result strip. The kit's rowGround is square, and amber or green only.
void drawNoteMarked(Gdiplus::Graphics& g, float s, const Gdiplus::RectF& r, float cutTop, float cutBottom,
                    const Gdiplus::Color& mark) {
    const float right = r.GetRight(), bottom = r.GetBottom();
    const Gdiplus::PointF at[] = {{r.X + cutTop, r.Y},        {right, r.Y},  {right, bottom - cutBottom},
                                  {right - cutBottom, bottom}, {r.X, bottom}, {r.X, r.Y + cutTop}};
    Gdiplus::GraphicsPath shape;
    for (size_t i = 0; i + 1 < std::size(at); i++) shape.AddLine(at[i].X, at[i].Y, at[i + 1].X, at[i + 1].Y);
    shape.CloseFigure();
    Gdiplus::SolidBrush ground(COL_CARD_HI), marked(mark);
    g.FillPath(&ground, &shape);
    g.FillRectangle(&marked, r.X, r.Y + cutTop, std::round(2.0f * s), r.Height - cutTop);
}

}  // namespace

std::wstring MinerGUI::noteBare(const std::wstring& words) {
    const wchar_t* between = L" \u00B7-:";
    const size_t from = words.find_first_not_of(between);
    if (from == std::wstring::npos) return L"";
    return words.substr(from, words.find_last_not_of(between) - from + 1);
}

std::vector<MinerGUI::NotePanel> MinerGUI::noteTreeLayout(const std::vector<int>& rows, float s) {
    std::vector<NotePanel> out;
    float y = 0.0f;
    for (const int shown : rows) {
        out.push_back({y, notePanelHeight(shown, s)});
        y += out.back().height + NOTE_PANEL_GAP * s;
    }
    return out;
}

float MinerGUI::noteScrolled(float scroll, float content, float view) {
    return (std::max)(0.0f, (std::min)(scroll, content - view));
}

float MinerGUI::noteRevealed(float scroll, float top, float height, float view) {
    if (top < scroll) return top;
    return (std::max)(scroll, top + height - view);
}

// The column between the two buttons and the foot: a panel a folder, the trash at its end. It scrolls with the
// wheel; the shut trash stays at the bottom edge, an open one goes with the folders.
void MinerGUI::drawNoteTree(Gdiplus::Graphics& g, float top, float bottom) {
    namespace K = cockpit;
    const float px = scaleF(1.0f), x = (float)scale(MARGIN), w = (float)scale(NOTES_TREE_WIDTH);
    const auto& folders = book_.folders();
    trashList_ = book_.trashed();
    std::vector<int> rows;
    for (const auto& folder : folders) rows.push_back(folder.open ? (int)folder.notes.size() : 0);
    const std::vector<NotePanel> panels = noteTreeLayout(rows, px);
    const float foldersEnd = panels.empty() ? 0.0f : panels.back().top + panels.back().height + NOTE_PANEL_GAP * px;
    const float trashH = notePanelHeight(trashOpen_ ? (int)trashList_.size() : 0, px);
    const float view = (std::max)(0.0f, trashOpen_ ? bottom - top : bottom - top - trashH - NOTE_PANEL_GAP * px);
    const float content = trashOpen_ ? foldersEnd + trashH : foldersEnd - NOTE_PANEL_GAP * px;
    if (noteReveal_ && noteFolder_ >= 0 && noteFolder_ < (int)panels.size()) {
        const bool row = noteIndex_ >= 0 && rows[noteFolder_] > 0;
        const float at = panels[noteFolder_].top + (row ? (K::HEAD_H + 1.0f + NOTE_ROW * (float)noteIndex_) * px : 0.0f);
        noteScroll_ = noteRevealed(noteScroll_, at, (row ? NOTE_ROW : NOTE_PANEL_SHUT) * px, view);
    }
    noteReveal_ = false;
    noteScroll_ = noteScrolled(noteScroll_, content, view);
    noteColumn_ = Gdiplus::RectF(x, top, w, view);

    g.SetClip(Gdiplus::RectF(x - 1.0f, top, w + 2.0f, view));
    if (folders.empty()) {
        Gdiplus::Font rowFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::SolidBrush dim(COL_TEXT_DIM);
        g.DrawString(tr(L"No folders yet - Create one with New folder"), -1, &rowFont, Gdiplus::PointF(x, top), &dim);
    }
    for (int f = 0; f < (int)panels.size(); f++) {
        const float y = top + panels[f].top - noteScroll_;
        if (y < top + view && y + panels[f].height > top) drawNoteFolder(g, f, std::round(y), panels[f].height);
    }
    if (trashOpen_) {
        const float y = (std::max)(bottom - trashH, top + foldersEnd - noteScroll_);
        drawNoteTrash(g, std::round(y), trashH, noteColumn_);
    }
    g.ResetClip();
    if (!trashOpen_) {
        drawNoteTrash(g, std::round(bottom - trashH), trashH, Gdiplus::RectF(x, bottom - trashH, w, trashH));
    }
    if (content > view) {
        const float thumb = (std::max)(scaleF(24), view * view / content);
        scrollBar(g, Gdiplus::RectF(x + w + scaleF(5), top, scaleF(4), view),
                  (view - thumb) * noteScroll_ / (content - view), thumb);
    }
}

void MinerGUI::drawNoteFolder(Gdiplus::Graphics& g, int f, float y, float h) {
    namespace K = cockpit;
    const float px = scaleF(1.0f), x = (float)scale(MARGIN), w = (float)scale(NOTES_TREE_WIDTH);
    const auto& folder = book_.folders()[f];
    const bool shows = folder.open && !folder.notes.empty();
    const bool picked = (noteFolder_ == f);
    // One thing is picked at a time: the open note when it can be seen, and the folder itself when no note is
    // open in it (or it is shut) - mid-drag, the folder the note would land in
    const bool holdsOpen = picked && noteIndex_ >= 0 && folder.open;
    const float headY = shows ? y : y + std::round(px);
    const float band = shows ? K::HEAD_H * px : h;
    K::panel(g, px, x, y, w, h);
    if ((dragging_ && dropFolder_ == f) || (picked && !holdsOpen && !dragging_)) {
        const float cut = K::PANEL_CUT * px;
        drawNoteMarked(g, px, Gdiplus::RectF(x + 1.0f, y + 1.0f, w - 2.0f, band - (shows ? 1.0f : 2.0f)), cut,
                       shows ? 0.0f : cut, COL_ACCENT);
    }
    K::HeadParts parts;
    parts.right = std::to_wstring((int)folder.notes.size());
    parts.rightColour = COL_TEXT_DIM;
    parts.keepCase = true;
    parts.fold = folder.open ? K::Fold::Open : K::Fold::Closed;
    parts.rule = shows;
    K::panelHead(g, px, x, headY, w, K::Icon::Folder, toW(folder.name), parts);
    // the chevron's hit first: it folds on one click, the rest of the head picks
    noteHit(inView(Gdiplus::RectF(x + w - scaleF(36), y, scaleF(36), band), noteColumn_), 6, f);
    noteHit(inView(Gdiplus::RectF(x, y, w, band), noteColumn_), 0, f);
    if (!shows) return;

    float ry = y + std::round(K::HEAD_H * px) + 1.0f;
    const float left = x + K::PANEL_PAD * px;
    for (int n = 0; n < (int)folder.notes.size(); n++, ry += NOTE_ROW * px) {
        if (ry > noteColumn_.GetBottom() || ry + NOTE_ROW * px < noteColumn_.Y) continue;
        const auto& note = folder.notes[n];
        const bool open = (noteFolder_ == f && noteIndex_ == n);
        // the one being carried: an empty outline, so the eye can see both where it came from and that it is no
        // longer sitting there
        const bool lifted = dragging_ && f == dragFolder_ && n == dragNote_;
        if (n) K::rowRule(g, px, x, ry, w);
        if (lifted) {
            Gdiplus::Pen outline(COL_BORDER, 1.0f);
            g.DrawRectangle(&outline, x + 2.0f, ry + 2.0f, w - 5.0f, NOTE_ROW * px - 4.0f);
        } else if (open) {
            K::rowGround(g, px, x, ry, w, NOTE_ROW * px);
        }
        K::text(g, px, left, ry + scaleF(18),
                K::cut(g, px, toW(note.name), K::Style::Strong, x + w - scaleF(12) - left), K::Style::Strong,
                lifted ? COL_TEXT_FAINT : COL_TEXT);
        const float after = K::iconValue(g, px, left, ry + scaleF(35), K::Icon::Clock, toW(note.modified),
                                         lifted ? COL_TEXT_FAINT : COL_TEXT_DIM) + scaleF(12);
        K::text(g, px, after, ry + scaleF(35),
                K::cut(g, px, toW(note.preview), K::Style::Small, x + w - scaleF(12) - after), K::Style::Small,
                open && !lifted ? COL_TEXT_DIM : COL_TEXT_FAINT);
        noteHit(inView(Gdiplus::RectF(x, ry, w, NOTE_ROW * px), noteColumn_), 1, f * 1000 + n);
    }
}

// The trash: how much is in it on its head; open, every thing thrown away with a way back
void MinerGUI::drawNoteTrash(Gdiplus::Graphics& g, float y, float h, const Gdiplus::RectF& view) {
    namespace K = cockpit;
    const float px = scaleF(1.0f), x = (float)scale(MARGIN), w = (float)scale(NOTES_TREE_WIDTH);
    const bool rows = trashOpen_ && !trashList_.empty();
    K::panel(g, px, x, y, w, h);
    K::HeadParts parts;
    parts.right = trashList_.empty() ? std::wstring(tr(L"Empty")) : std::to_wstring((int)trashList_.size());
    parts.rightStyle = trashList_.empty() ? K::Style::Small : K::Style::Value;
    parts.rightColour = COL_TEXT_DIM;
    parts.fold = trashOpen_ ? K::Fold::Open : K::Fold::Closed;
    parts.rule = rows;
    K::panelHead(g, px, x, rows ? y : y + std::round(px), w, K::Icon::Trash, tr(L"Trash"), parts);
    noteHit(inView(Gdiplus::RectF(x, y, w, rows ? K::HEAD_H * px : h), view), 10, 0);
    if (!rows) return;

    float ry = y + std::round(K::HEAD_H * px) + 1.0f;
    const float left = x + K::PANEL_PAD * px;
    for (int i = 0; i < (int)trashList_.size(); i++, ry += NOTE_ROW * px) {
        if (ry > view.GetBottom() || ry + NOTE_ROW * px < view.Y) continue;
        const auto& t = trashList_[i];
        if (i) K::rowRule(g, px, x, ry, w);
        K::Button look;
        look.hover = hoverNotes_;
        const Gdiplus::RectF restore =
            K::button(g, px, x + w - scaleF(12), ry + scaleF(15), tr(L"Restore"), look);
        noteHit(inView(restore, view), 11, i);
        // beside the button for the name; the line under it has the row's whole width (German "Zurückholen")
        const float right = restore.X - scaleF(8), end = x + w - scaleF(12);
        K::text(g, px, left, ry + scaleF(18), K::cut(g, px, toW(t.name), K::Style::Strong, right - left),
                K::Style::Strong, COL_TEXT_DIM);
        const float after =
            K::iconValue(g, px, left, ry + scaleF(35), K::Icon::Clock, toW(t.when)) + scaleF(12);
        std::wstring what;
        if (t.isFolder) {
            what = noteBare(tr(L"  ·  folder, ")) + L" " + std::to_wstring(t.notes) +
                   (t.notes == 1 ? tr(L" note") : tr(L" notes"));
        } else if (!t.folder.empty()) {
            what = noteBare(tr(L"  ·  from ")) + L" " + toW(t.folder);
        }
        K::text(g, px, after, ry + scaleF(35), K::cut(g, px, what, K::Style::Small, end - after), K::Style::Small,
                COL_TEXT_FAINT);
    }
}

void MinerGUI::noteHit(const Gdiplus::RectF& r, int kind, int value) {
    if (r.Width > 0 && r.Height > 0) noteHits_.push_back({r, kind, value});
}

int MinerGUI::noteHitAt(const POINT& at) const {
    for (int i = 0; i < (int)noteHits_.size(); i++) {
        if (noteHits_[i].rect.Contains((float)at.x, (float)at.y)) return i;
    }
    return -1;
}

// A repaint only where the pointer came onto something else or left it: a paint reads the trash from the disk
void MinerGUI::trackNoteHover(HWND hwnd, LPARAM lParam) {
    TRACKMOUSEEVENT leave = {sizeof(leave), TME_LEAVE, hwnd, 0};
    TrackMouseEvent(&leave);
    const POINT at = {(LONG)(short)LOWORD(lParam), (LONG)(short)HIWORD(lParam)};
    const bool same = noteHitAt(hoverNotes_) == noteHitAt(at);
    hoverNotes_ = at;
    if (!same) InvalidateRect(hwnd, nullptr, FALSE);
}

// The wheel goes to whatever has the keys - the note's text - so the message loop hands it over while the pointer
// is over the left column
bool MinerGUI::scrollNotesTree(const MSG& msg) {
    if (msg.message != WM_MOUSEWHEEL || !notesVisible_ || (msg.hwnd != notes_ && msg.hwnd != notesEdit_)) return false;
    POINT at = msg.pt;
    ScreenToClient(notes_, &at);
    if (!noteColumn_.Contains((float)at.x, (float)at.y)) return false;
    noteScroll_ -= (float)GET_WHEEL_DELTA_WPARAM(msg.wParam) / WHEEL_DELTA * scaleF(NOTE_ROW);
    InvalidateRect(notes_, nullptr, FALSE);
    return true;
}

// An armed delete: today's danger button at the kit's place and height
Gdiplus::RectF MinerGUI::drawNoteDanger(Gdiplus::Graphics& g, float xr, float mid, const std::wstring& word) {
    namespace K = cockpit;
    const float px = scaleF(1.0f), wide = K::buttonWidth(g, px, word), high = K::CONTROL_H * px;
    const Gdiplus::RectF r(xr - wide, mid - high / 2, wide, high);
    drawButton(g, r, word.c_str(), K::font(K::Style::Button, px), ButtonKind::Danger,
               r.Contains((float)hoverNotes_.x, (float)hoverNotes_.y), scaleF(R_CONTROL));
    return r;
}

void MinerGUI::drawNotes(Gdiplus::Graphics& g, int cw, int ch) {
    Gdiplus::Font markFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font nameFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font rowFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);

    const float M = (float)scale(MARGIN);
    const float leftW = (float)scale(NOTES_TREE_WIDTH);
    const float editX = M + leftW + scaleF(14);

    // A button measured to its words and set against a right-hand edge;
    // hands back its left edge, so the next one can line up against it.
    auto buttonAt = [&](const wchar_t* label, float rightEdge, float top, float high,
                        const Gdiplus::Font& font, ButtonKind kind, int hit, int value) {
        Gdiplus::RectF w;
        g.MeasureString(label, -1, &font, Gdiplus::PointF(0, 0), &w);
        const float pad = high > scaleF(22) ? scaleF(24) : scaleF(18);
        const Gdiplus::RectF b(rightEdge - w.Width - pad, top, w.Width + pad, high);
        drawButton(g, b, label, font, kind, false, scaleF(R_CONTROL));
        noteHits_.push_back({b, hit, value});
        return b.X;
    };
    // ---- the head ----
    g.FillRectangle(&accentBrush, M, (float)scale(18), scaleF(8), scaleF(8));
    g.DrawString(tr(L"Notes"), -1, &markFont, Gdiplus::PointF(M + scaleF(14), (float)scale(8)), &textBrush);
    {
        const int nf = (int)book_.folders().size(), nn = book_.noteCount();
        std::wstring sub = std::to_wstring(nf) + (nf == 1 ? tr(L" folder  ·  ") : tr(L" folders  ·  ")) +
                           std::to_wstring(nn) + (nn == 1 ? tr(L" note") : tr(L" notes")) +
                           tr(L"  ·  Stored as text files in notes\\");
        g.DrawString(sub.c_str(), -1, &subFont, Gdiplus::PointF(M + scaleF(15), (float)scale(36)), &dimBrush);
    }

    // ---- the book as a whole: out to a file, and back in ----
    // At the top and on the right, because these two are about all of it
    // rather than the note in hand. Nobody should have to know where
    // %LOCALAPPDATA% is to send somebody a route.
    {
        const float ix = buttonAt(tr(L"Import"), (float)cw - M, (float)scale(14), scaleF(24), buttonFont,
                                  ButtonKind::Secondary, 13, 0);
        buttonAt(tr(L"Export all"), ix - scaleF(8), (float)scale(14), scaleF(24), buttonFont,
                 ButtonKind::Secondary, 12, 0);
    }

    // ---- what can be done ----
    namespace K = cockpit;
    const float px = scaleF(1.0f), actionsMid = scaleF(75);
    if (!nameMode_) {
        // A new note is what this window is for, and it can only be made in a folder: amber once there is one
        // to put it in
        K::Button half;
        half.w = leftW / 2 - scaleF(3);
        half.hover = hoverNotes_;
        noteHit(K::button(g, px, M + half.w, actionsMid, tr(L"New folder"), half), 2, 0);
        noteHit(noteFolder_ >= 0 ? K::primaryButton(g, px, M + leftW, actionsMid, tr(L"New note"), half)
                                 : K::button(g, px, M + leftW, actionsMid, tr(L"New note"), half),
                3, 0);
    } else {
        // the card the naming box sits in - see startNaming(). Its surface is the edit control's own, so the two
        // read as one field; a soft ring of amber round it says it has the keys.
        const float by = (float)scale(62);
        Gdiplus::RectF box(M, by - scaleF(2), leftW, scaleF(30));
        Gdiplus::RectF halo(box.X - scaleF(2), box.Y - scaleF(2), box.Width + scaleF(4), box.Height + scaleF(4));
        fillRoundRect(g, halo, scaleF(R_CONTROL + 2), tint(COL_ACCENT, 34));
        fillRoundRect(g, box, scaleF(R_CONTROL), COL_CARD_HI);
        strokeRoundRect(g, box, scaleF(R_CONTROL), tint(COL_ACCENT, 200));
        // the naming box sits here; say what it is for
        const wchar_t* what = (nameMode_ == 1)   ? tr(L"New folder name - Enter to create, Esc to cancel")
                              : (nameMode_ == 2) ? tr(L"New note name - Enter to create, Esc to cancel")
                              : (nameMode_ == 3) ? tr(L"New folder name - Enter to rename, Esc to cancel")
                                                 : tr(L"New note name - Enter to rename, Esc to cancel");
        g.DrawString(what, -1, &subFont, Gdiplus::PointF(M, by + scaleF(34)), &faintBrush);
    }

    drawNoteTree(g, (float)scale(nameMode_ ? 120 : 100), (float)ch - scaleF(30));
    const auto& folders = book_.folders();

    // ---- the note itself ----
    // (No line down between the tree and the page: the page's own edge
    // says where the one ends and the other begins.)
    const float top = (float)scale(100);
    // The rail takes its width off the note's right-hand edge, so the two
    // never overlap and the text simply has less room while it is open
    refreshMedia();
    const float railW = mediaRailWidth();
    const float railGap = railW > 0 ? scaleF(10) : 0.0f;
    Gdiplus::RectF pane(editX, top, (float)cw - M - editX - railW - railGap,
                        (float)ch - top - scaleF(30));
    // The page is the note control's own colour, so the control sits in it
    // without a second frame showing round its edge
    const Gdiplus::Color page(GetRValue(CR_NOTE_BG), GetGValue(CR_NOTE_BG), GetBValue(CR_NOTE_BG));
    K::panel(g, px, pane.X, pane.Y, pane.Width, pane.Height, page);
    if (railW > 0) drawMediaRail(g, pane.GetRight() + railGap, pane.Y, pane.GetBottom());

    // A button of the note's head, as wide as the sheet's or as its word asks; the armed one asks in red
    auto action = [&](const wchar_t* label, float rightEdge, float design, int kind) {
        const bool armed = (kind == 5 && confirmDelete_ == 1) || (kind == 8 && confirmDelete_ == 2);
        K::Button look;
        look.w = (std::max)(design * px, K::buttonWidth(g, px, label));
        look.hover = hoverNotes_;
        const Gdiplus::RectF r = armed ? drawNoteDanger(g, rightEdge, actionsMid, label)
                                       : K::button(g, px, rightEdge, actionsMid, label, look);
        noteHit(r, kind, 0);
        return r.X;
    };
    const float metaBase = scaleF(94), metaLeft = editX + scaleF(4);

    if (noteFolder_ >= 0 && noteIndex_ >= 0 &&
        noteFolder_ < (int)folders.size() && noteIndex_ < (int)folders[noteFolder_].notes.size()) {
        const auto& note = folders[noteFolder_].notes[noteIndex_];

        // The buttons are measured and drawn FIRST, so the name knows where to
        // stop: a long note name is not an odd case, it is what a useful name
        // looks like. Against the window's right edge, over the media rail as
        // well as the page, so the name has the whole width left of them.
        const float x1 = action(confirmDelete_ == 1 ? tr(L"Confirm delete") : tr(L"Delete"), (float)cw - M, 63, 5);
        const float x2 = action(tr(L"Rename"), x1 - scaleF(8), 72, 4);
        const float x3 = action(tr(L"Export"), x2 - scaleF(8), 64, 14);

        // ...and now the name, in whatever room the buttons left it
        {
            Gdiplus::StringFormat oneLine;
            oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
            const float room = (std::max)(scaleF(80), x3 - scaleF(10) - editX);
            g.DrawString(toW(note.name).c_str(), -1, &markFont,
                         Gdiplus::RectF(editX, (float)scale(53), room, scaleF(30)), &oneLine,
                         &textBrush);
        }
        // where it is and when it was written; a failed save in the export's words, in the red of the foot's
        // refusals
        const float metaEnd = x3 - scaleF(10);
        const std::wstring when = toW(note.modified);
        const float named = K::iconValue(
            g, px, metaLeft, metaBase, K::Icon::Folder,
            K::cut(g, px, toW(folders[noteFolder_].name), K::Style::Small,
                   metaEnd - metaLeft - scaleF(35) - K::iconValueWidth(g, px, when)));
        float at = K::iconValue(g, px, named + scaleF(16), metaBase, K::Icon::Clock, when) + scaleF(16);
        const NoteBook::Save save = NoteBook::saveOf(note, noteDirty_);
        if (save == NoteBook::Save::Failed) {
            const std::wstring why = std::wstring(tr(L"Cannot write to ")) + toW(note.path.filename().string());
            K::text(g, px, at, metaBase, K::cut(g, px, why, K::Style::Small, metaEnd - at), K::Style::Small, COL_RED);
        } else if (save == NoteBook::Save::Waiting) {
            K::text(g, px, at, metaBase, noteBare(tr(L"  ·  unsaved")), K::Style::Small, COL_ACCENT);
        }

        // Headless has no edit control on screen, so the text is drawn - that
        // is what makes a screenshot of this window worth anything
        if (headless_) {
            // The rich edit control is not on screen here, so the note is
            // drawn the way that control shows it: brackets hidden, the name
            // inside them underlined in its own colour.
            Gdiplus::Font bodyFont(&numeralFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular,
                                   Gdiplus::UnitPixel);
            Gdiplus::Font linkFont(&numeralFamily(), scaleF(Type::BODY), Gdiplus::FontStyleUnderline,
                                   Gdiplus::UnitPixel);
            const std::wstring text = toW(book_.body(noteFolder_, noteIndex_));
            const auto links = bracketLinksIn(text);
            Gdiplus::StringFormat flat;
            flat.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap |
                                Gdiplus::StringFormatFlagsMeasureTrailingSpaces);
            float ty = pane.Y + scaleF(10);
            size_t lineStart = 0;
            while (lineStart <= text.size() && ty < pane.GetBottom() - scaleF(16)) {
                size_t lineEnd = text.find(L'\n', lineStart);
                if (lineEnd == std::wstring::npos) lineEnd = text.size();
                float tx = pane.X + scaleF(10);
                size_t at = lineStart;
                auto piece = [&](size_t from, size_t to, bool isLink, const NoteLink* link) {
                    if (to <= from) return;
                    std::wstring run = text.substr(from, to - from);
                    while (!run.empty() && run.back() == L'\r') run.pop_back();
                    if (run.empty()) return;
                    Gdiplus::SolidBrush brush(isLink ? linkColour(*link) : COL_TEXT);
                    g.DrawString(run.c_str(), -1, isLink ? &linkFont : &bodyFont,
                                 Gdiplus::PointF(tx, ty), &flat, &brush);
                    Gdiplus::RectF w;
                    g.MeasureString(run.c_str(), -1, isLink ? &linkFont : &bodyFont,
                                    Gdiplus::PointF(0, 0), &flat, &w);
                    tx += w.Width;
                };
                for (const auto& link : links) {
                    if (link.at < at || link.at >= lineEnd) continue;
                    piece(at, link.at, false, nullptr);
                    piece(link.at + 2, link.at + link.len - 2, true, &link);
                    at = link.at + link.len;
                }
                piece(at, lineEnd, false, nullptr);
                if (lineEnd >= text.size()) noteEndShown_ = Gdiplus::PointF(tx, ty);   // for the shot's list
                ty += scaleF(15);
                lineStart = lineEnd + 1;
            }
        }
    } else if (noteFolder_ >= 0 && noteFolder_ < (int)folders.size()) {
        // A folder with nothing open: name it, or throw the whole thing away
        const auto& folder = folders[noteFolder_];
        g.DrawString(toW(folder.name).c_str(), -1, &markFont,
                     Gdiplus::PointF(editX, (float)scale(53)), &textBrush);
        std::wstring what = std::to_wstring((int)folder.notes.size());
        what += (folder.notes.size() == 1) ? tr(L" note in it") : tr(L" notes in it");
        K::iconValue(g, px, metaLeft, metaBase, K::Icon::Folder, what);
        const float x1 = action(confirmDelete_ == 2 ? tr(L"Confirm: delete folder and notes") : tr(L"Delete folder"),
                                (float)cw - M, 0, 8);
        action(tr(L"Rename folder"), x1 - scaleF(8), 0, 7);
        g.DrawString(tr(L"Select a note on the left, or create one with New note"), -1, &rowFont,
                     Gdiplus::PointF(pane.X + scaleF(12), pane.Y + scaleF(12)), &faintBrush);
    } else {
        g.DrawString(tr(L"Select a folder on the left, or create one with New folder"), -1, &rowFont,
                     Gdiplus::PointF(editX, (float)scale(60)), &faintBrush);
    }

    // ---- what the hand is carrying ----
    // Drawn last, so it sits over the tree the way a picked-up thing does.
    // Without it a drag looks exactly like a click that did nothing.
    if (dragging_ && dragFolder_ >= 0 && dragFolder_ < (int)folders.size() &&
        dragNote_ >= 0 && dragNote_ < (int)folders[dragFolder_].notes.size()) {
        const std::wstring name = toW(folders[dragFolder_].notes[dragNote_].name);
        std::wstring into;
        if (dropFolder_ >= 0 && dropFolder_ < (int)folders.size()) {
            into = tr(L"Into ") + toW(folders[dropFolder_].name);
        }
        Gdiplus::RectF nw, iw;
        g.MeasureString(name.c_str(), -1, &nameFont, Gdiplus::PointF(0, 0), &nw);
        if (!into.empty()) g.MeasureString(into.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &iw);
        const float wide = (std::max)(nw.Width, iw.Width) + scaleF(22);
        const float high = into.empty() ? scaleF(26) : scaleF(42);
        float cx = (float)dragAt_.x + scaleF(14);
        float cy = (float)dragAt_.y + scaleF(10);
        if (cx + wide > (float)cw - scaleF(4)) cx = (float)cw - scaleF(4) - wide;
        if (cy + high > (float)ch - scaleF(4)) cy = (float)ch - scaleF(4) - high;
        // lifted off the page: a shadow under it and a rim of light, amber
        // once it is over a folder that will take it
        Gdiplus::RectF chip(cx, cy, wide, high);
        dropShadow(g, chip, scaleF(R_CONTROL), scaleF(10));
        fillRoundRect(g, chip, scaleF(R_CONTROL), COL_CARD_HI);
        strokeRoundRect(g, chip, scaleF(R_CONTROL), dropFolder_ >= 0 ? tint(COL_ACCENT, 200) : COL_GLASS_RIM);
        g.DrawString(name.c_str(), -1, &nameFont,
                     Gdiplus::PointF(chip.X + scaleF(11), chip.Y + scaleF(4)), &textBrush);
        if (!into.empty()) {
            g.DrawString(into.c_str(), -1, &subFont,
                         Gdiplus::PointF(chip.X + scaleF(11), chip.Y + scaleF(23)), &accentBrush);
        }
    }

    drawNoteFoot(g, cw, ch);
}

std::vector<std::wstring> MinerGUI::noteParts(const std::wstring& line) {
    std::vector<std::wstring> out;
    size_t from = 0;
    while (from <= line.size()) {
        const size_t dot = (std::min)(line.find(L'\u00B7', from), line.size());
        const std::wstring part = noteBare(line.substr(from, dot - from));
        if (!part.empty()) out.push_back(part);
        from = dot + 1;
    }
    return out;
}

// The foot: the three hints, or how the last export or import went - until the next click, so a refusal can be read
void MinerGUI::drawNoteFoot(Gdiplus::Graphics& g, int cw, int ch) {
    namespace K = cockpit;
    const float px = scaleF(1.0f), M = (float)scale(MARGIN), base = (float)ch - scaleF(8);
    const bool said = !noteNotice_.empty() || !noteNoticeHead_.empty();
    K::rowRule(g, px, M, (float)ch - scaleF(said ? 27.0f : 25.0f), (float)cw - 2 * M);
    if (said) {
        drawNoteResult(g, cw, ch);
        return;
    }
    const std::wstring files = tr(L"One .txt file per note");
    const float right = (float)cw - M - scaleF(2) - K::iconValueWidth(g, px, files);
    const K::Icon signs[] = {K::Icon::Pencil, K::Icon::Move, K::Icon::Link};
    const std::vector<std::wstring> hints = noteParts(tr(L"Type to start a note  ·  Drag a note onto a folder to move it  "
                                                         L"·  Type an ore, location or recipe and press Enter to link it"));
    float x = M + scaleF(2);
    for (size_t i = 0; i < hints.size(); i++) {
        // what is left beside the line at the right, less the icon's own 19 px
        const float room = right - x - scaleF(31);
        if (room < scaleF(40)) break;
        x = K::iconValue(g, px, x, base, signs[(std::min)(i, std::size(signs) - 1)],
                         K::cut(g, px, hints[i], K::Style::Small, room), COL_TEXT_FAINT) +
            scaleF(18);
    }
    K::iconValue(g, px, right, base, K::Icon::Document, files, COL_TEXT_FAINT);
}

// What happened first - as the kit's light where it is a fixed word, never a name in capitals - then the note it
// was about, then why
void MinerGUI::drawNoteResult(Gdiplus::Graphics& g, int cw, int ch) {
    namespace K = cockpit;
    const float px = scaleF(1.0f), M = (float)scale(MARGIN), base = (float)ch - scaleF(8);
    const Gdiplus::Color mark = noteNoticeBad_ ? COL_RED : COL_GREEN;
    drawNoteMarked(g, px, Gdiplus::RectF(M - 1.0f, (float)ch - scaleF(23), (float)cw - 2 * M + 2.0f, scaleF(22)), 0.0f,
                   0.0f, mark);
    const float end = (float)cw - M - scaleF(8), next = scaleF(16);
    float x = K::stateLight(g, px, M + scaleF(14), base, noteNoticeHead_, mark, K::Align::Left);
    auto words = [&](const std::wstring& text, const Gdiplus::Color& colour) {
        if (end - x < scaleF(24)) return;
        x = K::text(g, px, x, base, K::cut(g, px, text, K::Style::Small, end - x), K::Style::Small, colour) + next;
    };
    if (noteNoticeHead_.empty()) {
        const std::vector<std::wstring> parts = noteParts(noteNotice_);
        for (size_t i = 0; i < parts.size(); i++) words(parts[i], i ? COL_TEXT_DIM : COL_TEXT);
        return;
    }
    x += next;
    if (!noteNoticeName_.empty()) {
        const Gdiplus::Color sign = COL_TEXT_DIM;
        x = K::iconValue(g, px, x, base, K::Icon::Document,
                         K::cut(g, px, noteNoticeName_, K::Style::Small, scaleF(240)), COL_TEXT, K::Style::Small,
                         &sign) +
            next;
    }
    words(noteNotice_, COL_TEXT_DIM);
}

void MinerGUI::noteInfoForShot(bool on) {
    hoverNotes_ = on ? POINT{(LONG)(noteInfo_.X + noteInfo_.Width / 2), (LONG)(noteInfo_.Y + noteInfo_.Height / 2)}
                     : POINT{-1, -1};
    if (notes_) InvalidateRect(notes_, nullptr, TRUE);
}

void MinerGUI::pickNoteFolderForShot() {
    nameMode_ = 0;
    ShowWindow(notesName_, SW_HIDE);
    clearNoteNotice();
    openNote(book_.folders().empty() ? -1 : 0, -1);
    confirmDelete_ = 2;
}

void MinerGUI::scrollNotesForShot(float by) {
    confirmDelete_ = 0;
    noteScroll_ += by;
    if (notes_) InvalidateRect(notes_, nullptr, TRUE);
}

LRESULT MinerGUI::handleNotesMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            paintNotes(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_CAPTURECHANGED:
            // Capture can be taken away - Alt+Tab, another window, a menu -
            // and the button-up that would have ended the drag then never
            // arrives. Left standing, dragging_ keeps the drag cursor on for
            // good and the note is carried by a hand that let go long ago.
            if (dragging_) {
                dragging_ = false;
                dragFolder_ = dragNote_ = dropFolder_ = -1;
                InvalidateRect(hwnd, nullptr, TRUE);
            }
            return 0;
        case WM_SETCURSOR:
            // Carrying something looks like carrying something, and a folder
            // that will not take it says so before the button is let go.
            // Only over the client area though - the border has a cursor of
            // its own to offer, and taking that away is taking the resize
            // away as far as anyone can see.
            if (dragging_ && LOWORD(lParam) == HTCLIENT) {
                // IDC_* are ANSI resource names in a build without UNICODE, so this
                // is the A entry point on purpose
                SetCursor(LoadCursorA(nullptr, dropFolder_ >= 0 ? IDC_SIZEALL : IDC_NO));
                return TRUE;
            }
            break;
        case WM_SIZE:
            layoutNotes();
            InvalidateRect(hwnd, nullptr, TRUE);
            return 0;
        case WM_CTLCOLOREDIT: {
            HDC hdcEdit = (HDC)wParam;
            SetTextColor(hdcEdit, CR_EDIT_TEXT);
            SetBkColor(hdcEdit, CR_EDIT_BG);
            return (LRESULT)editBrush_;
        }
        case WM_NOTIFY: {
            // One click on the name in the text - that is the whole point of
            // the rich edit control
            const NMHDR* head = (const NMHDR*)lParam;
            if (head && head->code == EN_LINK) {
                const ENLINK* link = (const ENLINK*)lParam;
                if (link->msg == WM_LBUTTONDOWN) {
                    openLinkRange(link->chrg.cpMin, link->chrg.cpMax);
                    return 1;
                }
            }
            return 0;
        }
        case WM_COMMAND: {
            if (HIWORD(wParam) == EN_CHANGE && LOWORD(wParam) == ID_EDIT_NOTE) {
                if (loadingNote_ || styling_) return 0;   // that was us, not the writer
                if (!noteDirty_) {
                    noteDirty_ = true;
                    InvalidateRect(hwnd, nullptr, TRUE);
                }
                updateSuggestions();
                // Written to disk a moment after the typing stops, so a crash
                // or a closed lid costs a sentence, not an evening
                SetTimer(hwnd, TIMER_NOTE_SAVE, 1500, nullptr);
            }
            return 0;
        }
        case WM_TIMER:
            if (wParam == TIMER_CONFIRM) {
                // nobody answered: the question goes away by itself
                KillTimer(hwnd, TIMER_CONFIRM);
                confirmDelete_ = 0;
                mediaConfirm_ = -1;
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            if (wParam == TIMER_NOTE_SAVE) {
                KillTimer(hwnd, TIMER_NOTE_SAVE);
                saveNote();
                // Restyling moves the selection about, which would pull the
                // suggestion list shut mid-thought; it waits until the list
                // is gone
                if (suggesting()) SetTimer(hwnd, TIMER_NOTE_SAVE, 1500, nullptr);
                else styleNoteLinks();
            }
            return 0;
        case WM_LBUTTONDOWN: {
            const float px = (float)(short)LOWORD(lParam);
            const float py = (float)(short)HIWORD(lParam);
            // A click anywhere but on the armed button takes the question back
            const int armedKind = (confirmDelete_ == 1) ? 5 : (confirmDelete_ == 2) ? 8 : -1;
            if (armedKind >= 0) {
                bool onArmed = false;
                for (const auto& hit : noteHits_) {
                    if (hit.kind == armedKind && hit.rect.Contains(px, py)) onArmed = true;
                }
                if (!onArmed) {
                    confirmDelete_ = 0;
                    KillTimer(hwnd, TIMER_CONFIRM);
                }
            }
            // ...and the same for a picture's cross: anywhere but the cross
            // that asked, and the question is withdrawn
            if (mediaConfirm_ >= 0) {
                bool onArmed = false;
                for (const auto& hit : noteHits_) {
                    if (hit.kind == 24 && hit.value == mediaConfirm_ && hit.rect.Contains(px, py)) {
                        onArmed = true;
                    }
                }
                if (!onArmed) {
                    mediaConfirm_ = -1;
                    KillTimer(hwnd, TIMER_CONFIRM);
                }
            }
            // Whatever was said about the last export or import has been
            // read by now
            clearNoteNotice();
            for (const auto& hit : noteHits_) {
                if (!hit.rect.Contains(px, py)) continue;
                if (hit.kind == 0) {
                    // the folder: picking it, and picking it again folds it
                    if (noteFolder_ == hit.value) {
                        book_.toggleOpen(hit.value);
                    } else {
                        noteFolder_ = hit.value;
                        noteIndex_ = -1;
                        openNote(hit.value, -1);
                    }
                } else if (hit.kind == 6) {
                    book_.toggleOpen(hit.value);
                } else if (hit.kind == 1) {
                    dragFolder_ = hit.value / 1000;
                    dragNote_ = hit.value % 1000;
                    dragFrom_ = {(LONG)px, (LONG)py};
                    dragAt_ = dragFrom_;
                    openNote(dragFolder_, dragNote_);
                } else if (hit.kind == 2) {
                    startNaming(1, tr(L"New folder"));
                } else if (hit.kind == 3) {
                    if (noteFolder_ >= 0) startNaming(2, tr(L"New note"));
                } else if (hit.kind == 4) {
                    if (noteIndex_ >= 0) {
                        startNaming(4, toW(book_.folders()[noteFolder_].notes[noteIndex_].name));
                    }
                } else if (hit.kind == 5) {
                    // asked once; the second click within the timer does it
                    if (noteIndex_ >= 0 && confirmDelete_ != 1) {
                        confirmDelete_ = 1;
                        SetTimer(hwnd, TIMER_CONFIRM, 4000, nullptr);
                    } else if (noteIndex_ >= 0) {
                        confirmDelete_ = 0;
                        KillTimer(hwnd, TIMER_CONFIRM);
                        saveNote();
                        book_.trashNote(noteFolder_, noteIndex_);
                        noteIndex_ = -1;
                        openNote(noteFolder_, -1);
                    }
                } else if (hit.kind == 20) {
                    notesMediaOpen_ = !notesMediaOpen_;
                    mediaNotice_.clear();
                    layoutNotes();       // the text gets the room back
                } else if (hit.kind == 21) {
                    pasteIntoOpenNote();
                } else if (hit.kind == 22) {
                    pickFilesForOpenNote();
                } else if (hit.kind == 23) {
                    // In Bedrock's own window. Handing the file to another
                    // program works and is the wrong answer: you are three
                    // clicks into your own notes.
                    showShot(hit.value);
                } else if (hit.kind == 24) {
                    // Asked once - the same bargain DELETE on a note makes -
                    // and the second click inside the timer does it. Into the
                    // trash, never erased.
                    if (hit.value >= 0 && hit.value < (int)media_.size()) {
                        if (mediaConfirm_ != hit.value) {
                            mediaConfirm_ = hit.value;
                            mediaNotice_.clear();
                            SetTimer(hwnd, TIMER_CONFIRM, 4000, nullptr);
                        } else {
                            mediaConfirm_ = -1;
                            KillTimer(hwnd, TIMER_CONFIRM);
                            const bool gone = book_.trashShot(media_[hit.value].path);
                            mediaSays(gone ? tr(L"Moved to trash")
                                           : tr(L"Could not be moved"), gone);
                        }
                    }
                } else if (hit.kind == 12) {
                    exportNotes(-1, -1);
                } else if (hit.kind == 13) {
                    importNotes();
                } else if (hit.kind == 14) {
                    if (noteIndex_ >= 0) exportNotes(noteFolder_, noteIndex_);
                } else if (hit.kind == 10) {
                    trashOpen_ = !trashOpen_;
                    // opened after the folders, it may start under a full column: go to it
                    if (trashOpen_) noteScroll_ = FLT_MAX;
                } else if (hit.kind == 11) {
                    if (hit.value >= 0 && hit.value < (int)trashList_.size()) {
                        saveNote();
                        book_.restore(trashList_[hit.value]);
                        // the tree was rebuilt under us; land somewhere sensible
                        noteFolder_ = (std::min)(noteFolder_, (int)book_.folders().size() - 1);
                        noteIndex_ = -1;
                        openNote(noteFolder_, -1);
                        noteReveal_ = false;   // the trash stays in view for the next one
                    }
                } else if (hit.kind == 7) {
                    if (noteFolder_ >= 0) {
                        startNaming(3, toW(book_.folders()[noteFolder_].name));
                    }
                } else if (hit.kind == 8) {
                    // the whole folder, notes and all - into notes\.trash, not gone,
                    // and only on the second click
                    if (noteFolder_ >= 0 && confirmDelete_ != 2) {
                        confirmDelete_ = 2;
                        SetTimer(hwnd, TIMER_CONFIRM, 4000, nullptr);
                    } else if (noteFolder_ >= 0) {
                        confirmDelete_ = 0;
                        KillTimer(hwnd, TIMER_CONFIRM);
                        saveNote();
                        book_.trashFolder(noteFolder_);
                        noteFolder_ = -1;
                        noteIndex_ = -1;
                        openNote(-1, -1);
                    }
                }
                InvalidateRect(hwnd, nullptr, TRUE);
                break;
            }
            return 0;
        }
        case WM_CHAR:
            // Just start writing. With no note open a letter makes one and
            // goes into it; with a note open but the keyboard on the window
            // rather than in the text - which is where Esc leaves it, since
            // Esc steps out of the writing without closing the note - the
            // letter belongs in that note.
            if (!nameMode_ && wParam >= 0x20 && wParam != 0x7F) {
                if (noteIndex_ < 0) {
                    if (startTypedNote() && notesEdit_) {
                        SendMessageW(notesEdit_, WM_CHAR, wParam, lParam);
                    }
                } else if (notesEdit_ && !headless_) {
                    SetFocus(notesEdit_);
                    SendMessageW(notesEdit_, WM_CHAR, wParam, lParam);
                }
            }
            return 0;
        case WM_MOUSELEAVE:
            clearHover(hwnd, hoverNotes_);
            return 0;
        case WM_MOUSEMOVE: {
            trackNoteHover(hwnd, lParam);
            if (dragFolder_ < 0 || !(wParam & MK_LBUTTON)) return 0;
            const float px = (float)(short)LOWORD(lParam);
            const float py = (float)(short)HIWORD(lParam);
            if (!dragging_) {
                // a hand is never quite still on a click; a few pixels tell the
                // difference between meaning to open and meaning to move
                if (std::abs(px - dragFrom_.x) < scaleF(5) &&
                    std::abs(py - dragFrom_.y) < scaleF(5)) {
                    return 0;
                }
                dragging_ = true;
                SetCapture(hwnd);
            }
            dragAt_ = {(LONG)px, (LONG)py};
            dropFolder_ = -1;
            for (const auto& hit : noteHits_) {
                if (hit.kind == 0 && hit.rect.Contains(px, py) && hit.value != dragFolder_) {
                    dropFolder_ = hit.value;
                }
            }
            // Every move, not only when the target changes: the name has to
            // keep up with the pointer. The window paints into a bitmap
            // first, so this costs nothing to look at.
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_LBUTTONUP: {
            const bool moved = dragging_ && dropFolder_ >= 0 && dragFolder_ >= 0;
            if (dragging_) ReleaseCapture();
            if (moved) {
                saveNote();
                const int landed = book_.moveNote(dragFolder_, dragNote_, dropFolder_);
                if (landed >= 0) {
                    noteFolder_ = dropFolder_;
                    openNote(dropFolder_, landed);
                }
            }
            dragging_ = false;
            dragFolder_ = dragNote_ = dropFolder_ = -1;
            InvalidateRect(hwnd, nullptr, TRUE);
            return 0;
        }
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                if (nameMode_) {
                    nameMode_ = 0;
                    ShowWindow(notesName_, SW_HIDE);
                    InvalidateRect(hwnd, nullptr, TRUE);
                } else {
                    toggleNotes();
                }
                return 0;
            }
            break;
        case WM_CLOSE:
            saveNote();
            notesVisible_ = false;
            railRepaint();
            ShowWindow(hwnd, SW_HIDE);
            return 0;
    }
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

}  // namespace SCMiner
