// Pictures kept with a note: pasting and adding them, the rail of pictures
// beside the note, and the window that shows one picture without leaving Bedrock.
#include "Cockpit.h"
#include "GuiInternal.h"
#include "Lang.h"

namespace SCMiner {

// ---- pictures kept with a note -------------------------------------------
//
// A note is a text file and stays one. A picture belongs BESIDE it, in a
// folder named after the note (NoteBook::mediaDir), and the rail down the
// right of the open note is where it is seen.
//
// Bedrock does not take the picture: with the notebook open the game has
// already been left, so Windows' own keys have done that. There are two
// ways in: the clipboard, where PrintScreen and the Snipping Tool leave a
// picture rather than a file, and a file that is already on the disk.

// The JPEG encoder, asked for once: GDI+ wants a CLSID rather than a name.
static bool jpegEncoder(CLSID* out) {
    static CLSID clsid{};
    static const bool found = [] {
        UINT count = 0, bytes = 0;
        if (Gdiplus::GetImageEncodersSize(&count, &bytes) != Gdiplus::Ok || !bytes) return false;
        std::vector<char> buffer(bytes);
        auto* codecs = reinterpret_cast<Gdiplus::ImageCodecInfo*>(buffer.data());
        if (Gdiplus::GetImageEncoders(count, bytes, codecs) != Gdiplus::Ok) return false;
        for (UINT i = 0; i < count; i++) {
            if (wcscmp(codecs[i].MimeType, L"image/jpeg") == 0) {
                clsid = codecs[i].Clsid;
                return true;
            }
        }
        return false;
    }();
    if (found) *out = clsid;
    return found;
}

// 92: a screenshot of a HUD keeps its digits readable, and a 4K frame comes
// to under a megabyte instead of the ten a lossless one costs. The notes
// folder is backed up whole, so what is kept here is kept for good.
static bool writeJpeg(Gdiplus::Bitmap& picture, const std::filesystem::path& file) {
    CLSID clsid;
    if (!jpegEncoder(&clsid)) return false;
    ULONG quality = 92;
    Gdiplus::EncoderParameters params;
    params.Count = 1;
    params.Parameter[0].Guid = Gdiplus::EncoderQuality;
    params.Parameter[0].Type = Gdiplus::EncoderParameterValueTypeLong;
    params.Parameter[0].NumberOfValues = 1;
    params.Parameter[0].Value = &quality;
    return picture.Save(file.wstring().c_str(), &clsid, &params) == Gdiplus::Ok;
}

static std::string mediaStamp(const char* form) {
    const std::time_t now = std::time(nullptr);
    std::tm parts{};
    localtime_s(&parts, &now);
    char buffer[64] = {};
    std::strftime(buffer, sizeof(buffer), form, &parts);
    return buffer;
}

float MinerGUI::mediaRailWidth() const {
    if (noteFolder_ < 0 || noteIndex_ < 0) return 0.0f;
    return scaleF(notesMediaOpen_ ? NOTES_MEDIA_WIDTH : NOTES_MEDIA_SHUT);
}

// What the open note holds, with a thumbnail each. Built when the note
// changes and after anything is added or thrown away - never per paint: a
// 4K JPEG costs milliseconds to decode, and the window repaints often.
void MinerGUI::refreshMedia(bool force) {
    if (!force && mediaFolder_ == noteFolder_ && mediaNote_ == noteIndex_) return;
    mediaFolder_ = noteFolder_;
    mediaNote_ = noteIndex_;
    mediaConfirm_ = -1;      // a question asked about another note's picture
    media_.clear();
    if (noteFolder_ < 0 || noteIndex_ < 0) return;
    const int wide = (std::max)(1, (int)(scaleF(NOTES_MEDIA_WIDTH) - scaleF(24)));
    for (const auto& shot : book_.media(noteFolder_, noteIndex_)) {
        MediaItem item;
        item.path = shot.path;
        item.when = toW(shot.when);
        Gdiplus::Bitmap source(shot.path.wstring().c_str());
        if (source.GetLastStatus() == Gdiplus::Ok && source.GetWidth() > 0) {
            const int high =
                (std::max)(1, (int)(source.GetHeight() * (double)wide / source.GetWidth()));
            auto thumb = std::make_shared<Gdiplus::Bitmap>(wide, high, PixelFormat32bppPARGB);
            Gdiplus::Graphics into(thumb.get());
            resample(into, &source, (int)source.GetWidth(), (int)source.GetHeight(),
                     Gdiplus::RectF(0, 0, (Gdiplus::REAL)wide, (Gdiplus::REAL)high),
                     Gdiplus::InterpolationModeHighQualityBicubic);
            item.thumb = std::move(thumb);
        }
        media_.push_back(std::move(item));
    }
}

// Where the next picture goes. Nothing is added with no note open - the rail
// only exists when one is - so this only ever has to find the folder.
std::filesystem::path MinerGUI::nextMediaPath(const char* extension) {
    if (noteFolder_ < 0 || noteIndex_ < 0) return {};
    const std::filesystem::path dir = book_.mediaDir(noteFolder_, noteIndex_, true);
    if (dir.empty()) return {};
    const std::string stamp = mediaStamp("%Y%m%d_%H%M%S");
    std::filesystem::path file = dir / (stamp + extension);
    for (int n = 2; std::filesystem::exists(file) && n < 1000; n++) {
        file = dir / (stamp + "_" + std::to_string(n) + extension);
    }
    return file;
}

void MinerGUI::mediaSays(const std::wstring& text, bool reread) {
    mediaNotice_ = text;
    if (reread) refreshMedia(true);
    if (notes_) InvalidateRect(notes_, nullptr, TRUE);
}

// Whatever Windows left on the clipboard. The Snipping Tool and PrintScreen
// leave a picture there and no file anywhere, which is exactly the case a
// file dialog cannot help with. A file copied in Explorer arrives on the
// same clipboard as a list of paths, so that is taken too.
bool MinerGUI::pasteIntoOpenNote() {
    if (noteFolder_ < 0 || noteIndex_ < 0) return false;
    if (!OpenClipboard(notes_)) {
        mediaSays(tr(L"Clipboard unavailable"), false);
        return false;
    }
    std::vector<std::filesystem::path> files;
    std::shared_ptr<Gdiplus::Bitmap> picture;
    if (HANDLE drop = GetClipboardData(CF_HDROP)) {
        const UINT count = DragQueryFileW((HDROP)drop, 0xFFFFFFFF, nullptr, 0);
        for (UINT i = 0; i < count; i++) {
            wchar_t buffer[MAX_PATH * 2] = {};
            if (DragQueryFileW((HDROP)drop, i, buffer, (UINT)(sizeof(buffer) / sizeof(buffer[0])))) {
                files.emplace_back(buffer);
            }
        }
    } else if (HANDLE dib = GetClipboardData(CF_DIB)) {
        if (const void* bits = GlobalLock(dib)) {
            const auto* header = reinterpret_cast<const BITMAPINFOHEADER*>(bits);
            // The pixels follow the header and whatever colour table it
            // declares; a 32-bit shot has none, an 8-bit one has 256 entries.
            const auto* pixels = reinterpret_cast<const BYTE*>(bits) + header->biSize +
                                 header->biClrUsed * sizeof(RGBQUAD);
            auto made = std::make_shared<Gdiplus::Bitmap>(
                reinterpret_cast<const BITMAPINFO*>(header), (void*)pixels);
            if (made->GetLastStatus() == Gdiplus::Ok && made->GetWidth() > 0) picture = made;
            GlobalUnlock(dib);
        }
    }
    CloseClipboard();

    if (picture) {
        saveNote();
        const std::filesystem::path file = nextMediaPath(".jpg");
        if (file.empty()) {
            mediaSays(tr(L"No target note"), false);
            return false;
        }
        const bool ok = writeJpeg(*picture, file);
        mediaSays(ok ? tr(L"Pasted from clipboard") : tr(L"Picture could not be saved"), ok);
        return ok;
    }
    if (!files.empty()) return addFilesToOpenNote(files);
    mediaSays(tr(L"No picture on clipboard"), false);
    return false;
}

// A file already on the disk. Copied in, never moved: what somebody picked
// is still theirs and still where they left it.
bool MinerGUI::addFilesToOpenNote(const std::vector<std::filesystem::path>& files) {
    if (noteFolder_ < 0 || noteIndex_ < 0) return false;
    saveNote();
    int added = 0, refused = 0;
    for (const auto& from : files) {
        std::string ext = from.extension().string();
        for (char& c : ext) c = (char)std::tolower((unsigned char)c);
        if (ext != ".jpg" && ext != ".jpeg" && ext != ".png") {
            refused++;
            continue;
        }
        const std::filesystem::path to = nextMediaPath(ext.c_str());
        if (to.empty()) break;
        std::error_code ec;
        std::filesystem::copy_file(from, to, ec);
        if (!ec) added++;
    }
    if (!added) {
        mediaSays(refused ? tr(L"Pictures only") : tr(L"File could not be copied"),
                  false);
        return false;
    }
    mediaSays(added == 1 ? std::wstring(tr(L"Picture added"))
                         : std::to_wstring(added) + tr(L" pictures added"),
              true);
    return true;
}

bool MinerGUI::pickFilesForOpenNote() {
    if (headless_ || noteFolder_ < 0 || noteIndex_ < 0) return false;
    const std::wstring path =
        askForDataFile(notes_, false, L"",
                       dialogFilter({{tr(L"Pictures (*.png;*.jpg;*.jpeg)"), L"*.png;*.jpg;*.jpeg"}, {tr(L"All files"), L"*.*"}}).c_str(),
                       tr(L"Add a picture to this note"), nullptr);
    if (path.empty()) return false;   // thought better of it
    return addFilesToOpenNote({std::filesystem::path(path)});
}

// A picture with rounded corners, in a GDI+ that cannot clip to a curve:
// the picture is drawn square, then the four corners outside the curve are
// painted over in the colour it lies on. The rounded outline goes first so
// the path starts with it - a figure added after the rectangle would be
// joined on to it by a stray edge in some renderers.
static void notesRoundCorners(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius,
                              const Gdiplus::Color& under) {
    Gdiplus::GraphicsPath corners;   // alternate fill: the square less the rounded
    addRoundRect(corners, r, radius);
    corners.AddRectangle(Gdiplus::RectF(r.X - 1, r.Y - 1, r.Width + 2, r.Height + 2));
    Gdiplus::SolidBrush brush(under);
    g.FillPath(&brush, &corners);
}

namespace {

// The media panel, px at 100 % from its top edge or its sides (mockup_notes_cockpit.py)
constexpr float MEDIA_SIDE = 12.0f;        // the buttons and the pictures from the panel's edges
constexpr float MEDIA_BUTTONS = 57.0f;     // the two buttons' middle
constexpr float MEDIA_BUTTON_W = 88.0f;    // each of them, while its word fits
constexpr float MEDIA_HINT = 87.0f;        // the hint's first baseline ...
constexpr float MEDIA_LINE = 15.0f;        // ...and the step to its next
constexpr float MEDIA_HINT_ROOM = 156.0f;  // its width: the sheet keeps "Snipping Tool" together
constexpr float MEDIA_RULE = 116.0f;       // the line under a two-line hint

// The x that takes a picture out of its note: 8 px, today's glyph (mockup cand_remove)
void drawNoteRemoveCross(Gdiplus::Graphics& g, float s, float cx, float cy, const Gdiplus::Color& colour) {
    Gdiplus::Pen pen(colour, 1.5f * s);
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    const float half = 4.0f * s;
    g.DrawLine(&pen, cx - half, cy - half, cx + half, cy + half);
    g.DrawLine(&pen, cx - half, cy + half, cx + half, cy - half);
}

}  // namespace

// The rail: a panel whose head folds it away, the two ways in, and what the note holds. Newest at the top, the way
// the note list itself is ordered.
void MinerGUI::drawMediaRail(Gdiplus::Graphics& g, float x, float top, float bottom) {
    namespace K = cockpit;
    const float px = scaleF(1.0f), w = mediaRailWidth(), pad = K::PANEL_PAD * px;
    K::panel(g, px, x, top, w, bottom - top);

    // Folded: a strip with the word running down it, and how many there are on a quiet badge under it - the one
    // thing a folded rail has to say. Not amber: a count of pictures is not a choice.
    if (!notesMediaOpen_) {
        const std::wstring word = K::caps(tr(L"MEDIA"));
        const float wordTop = top + scaleF(34), long_ = K::textWidth(g, px, word, K::Style::Head);
        K::chevron(g, px, x + w / 2, top + scaleF(17), K::Direction::Left);
        const Gdiplus::GraphicsState saved = g.Save();
        g.TranslateTransform(x + w / 2 - scaleF(4), wordTop);
        g.RotateTransform(90.0f);
        K::text(g, px, 0.0f, 0.0f, word, K::Style::Head, COL_TEXT_DIM);
        g.Restore(saved);
        if (!media_.empty()) {
            const float d = scaleF(16);
            const Gdiplus::RectF badge(x + (w - d) / 2, wordTop + long_ + scaleF(6), d, d);
            fillRoundRect(g, badge, d / 2, COL_CARD_HI);
            K::text(g, px, x + w / 2, badge.Y + scaleF(12), std::to_wstring(media_.size()), K::Style::Count,
                    COL_TEXT_DIM, K::Align::Centre);
        }
        noteHit(Gdiplus::RectF(x, top, w, bottom - top), 20, 0);
        return;
    }

    K::HeadParts parts;
    if (!media_.empty()) parts.right = std::to_wstring(media_.size());
    parts.rightColour = COL_TEXT_DIM;
    parts.fold = K::Fold::Closed;   // the chevron points where the rail will go
    noteHit(K::panelHead(g, px, x, top, w, K::Icon::Image, tr(L"MEDIA"), parts).band, 20, 0);

    // 88 px each; a word that asks for more takes it from the other one's air
    const float inner = w - 2 * MEDIA_SIDE * px, mid = top + MEDIA_BUTTONS * px;
    const float paste = K::buttonWidth(g, px, tr(L"Paste")), add = K::buttonWidth(g, px, tr(L"Add file"));
    const bool fits = paste <= MEDIA_BUTTON_W * px && add <= MEDIA_BUTTON_W * px;
    const float spare = (inner - scaleF(6) - paste - add) / 2;
    K::Button look;
    look.hover = hoverNotes_;
    look.w = fits ? MEDIA_BUTTON_W * px : paste + spare;
    noteHit(K::button(g, px, x + MEDIA_SIDE * px + look.w, mid, tr(L"Paste"), look), 21, 0);
    look.w = fits ? MEDIA_BUTTON_W * px : add + spare;
    noteHit(K::button(g, px, x + w - MEDIA_SIDE * px, mid, tr(L"Add file"), look), 22, 0);

    // What the last paste or pick came to, else how to paste: broken where the rail is too narrow for one line
    const Gdiplus::Font small_ = K::font(K::Style::Small, px);
    const std::vector<std::wstring> hint = fittedRows(fitLines(
        g, mediaNotice_.empty() ? std::wstring(tr(L"Ctrl+V pastes from the Snipping Tool")) : mediaNotice_, small_,
        MEDIA_HINT_ROOM * px));
    float base = top + MEDIA_HINT * px;
    for (const std::wstring& line : hint) {
        K::text(g, px, x + pad, base, line, K::Style::Small, mediaNotice_.empty() ? COL_TEXT_DIM : COL_ACCENT);
        base += MEDIA_LINE * px;
    }
    const float rule = (std::max)(top + MEDIA_RULE * px, base - scaleF(1));

    if (media_.empty()) {
        K::rowRule(g, px, x, rule, w);
        const float after = K::text(g, px, x + pad, rule + scaleF(24), tr(L"No media yet."), K::Style::Small,
                                    COL_TEXT_DIM);
        const float cx = after + scaleF(13), cy = rule + scaleF(20), half = scaleF(8);
        const bool hot = Gdiplus::RectF(cx - half, cy - half, 2 * half, 2 * half)
                             .Contains((float)hoverNotes_.x, (float)hoverNotes_.y);
        const Gdiplus::RectF mark = K::infoMark(g, px, cx, cy, hot ? COL_ACCENT : COL_TEXT_FAINT);
        noteInfo_ = mark;
        noteHit(mark, 25, 0);
        if (hot) drawNoteMediaInfo(g, mark, x + scaleF(8), w - scaleF(16));
        return;
    }

    const float left = x + MEDIA_SIDE * px;
    float y = rule - scaleF(3);
    for (size_t i = 0; i < media_.size(); i++) {
        const auto& item = media_[i];
        const float high = item.thumb ? inner * (float)item.thumb->GetHeight() / (float)item.thumb->GetWidth()
                                      : scaleF(40);
        if (y + high + scaleF(26) > bottom - scaleF(6)) {
            const std::wstring more = L"+" + std::to_wstring((int)(media_.size() - i)) +
                                      tr(L" more in the note's folder");
            float line = y + scaleF(12);
            for (const std::wstring& row : fittedRows(fitLines(g, more, small_, w - 2 * pad))) {
                K::text(g, px, x + pad, line, row, K::Style::Small, COL_TEXT_FAINT);
                line += MEDIA_LINE * px;
            }
            break;
        }
        const Gdiplus::RectF frame(left, y, inner, high);
        if (item.thumb) {
            g.DrawImage(item.thumb.get(), frame);
            notesRoundCorners(g, frame, scaleF(R_CARD), K::panelFace());
            strokeRoundRect(g, frame, scaleF(R_CARD), COL_GLASS_RIM);
        } else {
            fillRoundRect(g, frame, scaleF(R_CARD), COL_CARD_HI);
            K::text(g, px, x + w / 2, y + high / 2 + scaleF(4), tr(L"Cannot be displayed"), K::Style::Small,
                    COL_TEXT_FAINT, K::Align::Centre);
        }
        noteHit(frame, 23, (int)i);
        const float dated = y + high + scaleF(18);
        K::iconValue(g, px, x + pad, dated, K::Icon::Clock, item.when);
        // The cross, and while it is armed the word for what it will do
        if (mediaConfirm_ == (int)i) {
            noteHit(drawNoteDanger(g, x + w - MEDIA_SIDE * px, dated - scaleF(4), tr(L"Remove?")), 24, (int)i);
        } else {
            const float cx = x + w - pad - scaleF(4), cy = dated - scaleF(4), half = scaleF(9);
            const Gdiplus::RectF cross(cx - half, cy - half, 2 * half, 2 * half);
            const bool hot = cross.Contains((float)hoverNotes_.x, (float)hoverNotes_.y);
            drawNoteRemoveCross(g, px, cx, cy, hot ? COL_TEXT : COL_TEXT_DIM);
            noteHit(cross, 24, (int)i);
        }
        y = dated + scaleF(14);
    }
}

// What stands behind the info mark of an empty rail: a card under it, inside the rail
void MinerGUI::drawNoteMediaInfo(Gdiplus::Graphics& g, const Gdiplus::RectF& mark, float left, float width) {
    namespace K = cockpit;
    const float px = scaleF(1.0f);
    const std::vector<std::wstring> rows = fittedRows(
        fitLines(g, tr(L"Media stays with the note when it is renamed, moved or deleted."),
                 K::font(K::Style::Small, px), width - scaleF(16)));
    const Gdiplus::RectF card(left, mark.GetBottom() + scaleF(6), width,
                              (float)rows.size() * MEDIA_LINE * px + scaleF(12));
    dropShadow(g, card, scaleF(R_CONTROL), scaleF(10));
    fillRoundRect(g, card, scaleF(R_CONTROL), COL_CARD_HI);
    strokeRoundRect(g, card, scaleF(R_CONTROL), K::boxInk());
    float base = card.Y + scaleF(17);
    for (const std::wstring& row : rows) {
        K::text(g, px, card.X + scaleF(8), base, row, K::Style::Small, COL_TEXT);
        base += MEDIA_LINE * px;
    }
}

// ---- looking at a picture, without leaving Bedrock -----------------------
//
// A thumbnail opens in a window of its own, not in whatever Windows opens
// pictures with, so looking at one does not throw a different program in
// front of the notes. The picture is fitted to it, the arrows walk the
// note's other pictures, Esc closes it. It is resizable because making it
// bigger is the only zoom a screenshot of a HUD needs.

bool MinerGUI::createShot() {
    if (shot_) return true;
    // no taller than the screen it opens on (ToolWindows.cpp)
    const DWORD style = WS_OVERLAPPEDWINDOW;
    const SIZE size = toolWindowSize(style, SHOT_WIDTH, SHOT_HEIGHT, 0, workAreaOf(notes_ ? notes_ : hwnd_));
    shot_ = CreateWindowExW(0, L"BedrockShot", tr(L"Bedrock · Picture"), style,
                            CW_USEDEFAULT, CW_USEDEFAULT, size.cx, size.cy,
                            notes_ ? notes_ : hwnd_, nullptr, hInstance_, nullptr);
    if (!shot_) {
        std::cerr << "[GUI] picture window failed: " << GetLastError() << std::endl;
        return false;
    }
    BOOL darkMode = TRUE;
    DwmSetWindowAttribute(shot_, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &darkMode, sizeof(darkMode));
    return true;
}

// The one picture being looked at, at its own size. Only one is ever held:
// the thumbnails on the rail are what the list is drawn from, and a 4K frame
// is thirty megabytes decoded.
void MinerGUI::loadShot() {
    shotImage_.reset();
    if (shotIndex_ < 0 || shotIndex_ >= (int)media_.size()) return;
    auto picture = std::make_shared<Gdiplus::Bitmap>(media_[shotIndex_].path.wstring().c_str());
    if (picture->GetLastStatus() == Gdiplus::Ok && picture->GetWidth() > 0) {
        shotImage_ = std::move(picture);
    }
}

void MinerGUI::showShot(int index) {
    if (index < 0 || index >= (int)media_.size()) return;
    if (!shot_ && !createShot()) return;
    shotIndex_ = index;
    loadShot();
    shotVisible_ = true;
    {
        std::wstring title = tr(L"Bedrock · ");
        if (noteFolder_ >= 0 && noteIndex_ >= 0 &&
            noteFolder_ < (int)book_.folders().size() &&
            noteIndex_ < (int)book_.folders()[noteFolder_].notes.size()) {
            title += toW(book_.folders()[noteFolder_].notes[noteIndex_].name);
        } else {
            title += tr(L"Picture");
        }
        SetWindowTextW(shot_, title.c_str());
    }
    if (headless_) {
        SetWindowPos(shot_, HWND_BOTTOM, -32000, -30000, 0, 0,
                     SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    }
    ShowWindow(shot_, headless_ ? SW_SHOWNOACTIVATE : SW_SHOW);
    if (!headless_) SetForegroundWindow(shot_);
    InvalidateRect(shot_, nullptr, TRUE);
}

void MinerGUI::stepShot(int by) {
    if (media_.empty()) return;
    const int next = (shotIndex_ + by + (int)media_.size()) % (int)media_.size();
    if (next == shotIndex_) return;
    shotIndex_ = next;
    loadShot();
    if (shot_) InvalidateRect(shot_, nullptr, TRUE);
}

void MinerGUI::paintShot(HDC hdc) {
    RECT rc;
    GetClientRect(shot_, &rc);
    const int cw = rc.right, ch = rc.bottom;
    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBitmap = CreateCompatibleBitmap(hdc, cw, ch);
    HBITMAP oldBitmap = (HBITMAP)SelectObject(memDC, memBitmap);
    {
        Gdiplus::Graphics g(memDC);
        prepareGraphics(g);
        Gdiplus::SolidBrush bg(COL_BG);
        g.FillRectangle(&bg, 0, 0, cw, ch);

        Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font keyFont(&markFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
        Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
        Gdiplus::StringFormat centred;
        centred.SetAlignment(Gdiplus::StringAlignmentCenter);
        centred.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        centred.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        Gdiplus::StringFormat middle;
        middle.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        middle.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

        const float foot = scaleF(30);
        if (shotImage_) {
            // Fitted, never enlarged past its own size: a picture blown up
            // past 1:1 says less than it did, not more.
            const float iw = (float)shotImage_->GetWidth();
            const float ih = (float)shotImage_->GetHeight();
            const float room = (float)ch - foot - scaleF(12);
            const float fit = (std::min)((std::min)(((float)cw - scaleF(12)) / iw, room / ih), 1.0f);
            const float w = iw * fit, h = ih * fit;
            const Gdiplus::RectF at((cw - w) / 2.0f, (room - h) / 2.0f + scaleF(6), w, h);
            // Lying on the window rather than printed on it: a shadow, the
            // corners rounded like everything else in Bedrock, and a rim of
            // light, so a dark screenshot still has an edge on a dark window
            dropShadow(g, at, scaleF(R_CONTROL), scaleF(10));
            g.SetInterpolationMode(fit < 1.0f ? Gdiplus::InterpolationModeHighQualityBicubic
                                              : Gdiplus::InterpolationModeNearestNeighbor);
            g.DrawImage(shotImage_.get(), at);
            g.SetInterpolationMode(Gdiplus::InterpolationModeDefault);
            notesRoundCorners(g, at, scaleF(R_CONTROL), COL_BG);
            strokeRoundRect(g, at, scaleF(R_CONTROL), COL_GLASS_RIM);
        } else {
            g.DrawString(tr(L"Picture could not be read"), -1, &subFont,
                         Gdiplus::RectF(0, 0, (float)cw, (float)ch - foot), &centred, &faintBrush);
        }

        // ---- the foot ----
        // When it was taken and how big on the left. On the right, where in
        // the note's pictures this one is, and the keys that walk and close
        // - each on a cap of its own, which reads quicker than spelling it.
        // The caps are outlines only: nothing down here takes a click, so
        // nothing may wear a button's face.
        const float M = scaleF(12);
        const float mid = (float)ch - foot / 2.0f;
        const float lineH = scaleF(18);
        float lx = M;
        auto leftWords = [&](const std::wstring& text, Gdiplus::SolidBrush* brush) {
            if (text.empty()) return;
            Gdiplus::RectF w;
            g.MeasureString(text.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &w);
            g.DrawString(text.c_str(), -1, &subFont, Gdiplus::RectF(lx, mid - lineH / 2, w.Width + 2, lineH),
                         &middle, brush);
            lx += w.Width + scaleF(8);
        };
        if (shotIndex_ >= 0 && shotIndex_ < (int)media_.size()) {
            leftWords(media_[shotIndex_].when, &dimBrush);
            if (shotImage_) {
                leftWords(std::to_wstring((int)shotImage_->GetWidth()) + L" × " +
                              std::to_wstring((int)shotImage_->GetHeight()),
                          &faintBrush);
            }
        }
        float rx = (float)cw - M;
        auto words = [&](const std::wstring& text, Gdiplus::SolidBrush* brush) {
            Gdiplus::RectF w;
            g.MeasureString(text.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &w);
            g.DrawString(text.c_str(), -1, &subFont,
                         Gdiplus::RectF(rx - w.Width, mid - lineH / 2, w.Width + 2, lineH), &middle, brush);
            rx -= w.Width + scaleF(4);
        };
        auto key = [&](const wchar_t* cap) {
            Gdiplus::RectF w;
            g.MeasureString(cap, -1, &keyFont, Gdiplus::PointF(0, 0), &w);
            const float wide = (std::max)(lineH, w.Width + scaleF(8));
            const Gdiplus::RectF box(rx - wide, mid - lineH / 2, wide, lineH);
            strokeRoundRect(g, box, scaleF(4), COL_BORDER);
            g.DrawString(cap, -1, &keyFont, box, &centred, &dimBrush);
            rx = box.X - scaleF(4);
        };
        words(tr(L"Close"), &faintBrush);
        key(tr(L"Esc"));
        if (media_.size() > 1) {
            rx -= scaleF(12);
            words(tr(L"Browse"), &faintBrush);
            key(L"→");
            key(L"←");
            rx -= scaleF(12);
            words(std::to_wstring(shotIndex_ + 1) + tr(L" of ") + std::to_wstring((int)media_.size()),
                  &dimBrush);
        }
    }
    BitBlt(hdc, 0, 0, cw, ch, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBitmap);
    DeleteObject(memBitmap);
    DeleteDC(memDC);
}

LRESULT CALLBACK MinerGUI::ShotProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (g_guiInstance) return g_guiInstance->handleShotMessage(hwnd, uMsg, wParam, lParam);
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

LRESULT MinerGUI::handleShotMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            paintShot(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_SIZE:
            InvalidateRect(hwnd, nullptr, TRUE);
            return 0;
        case WM_MOUSEWHEEL:
            stepShot(GET_WHEEL_DELTA_WPARAM(wParam) > 0 ? -1 : 1);
            return 0;
        case WM_KEYDOWN:
            switch (wParam) {
                case VK_ESCAPE:
                    shotVisible_ = false;
                    shotImage_.reset();      // thirty megabytes, put down
                    ShowWindow(hwnd, SW_HIDE);
                    return 0;
                case VK_LEFT:
                case VK_UP:
                    stepShot(-1);
                    return 0;
                case VK_RIGHT:
                case VK_DOWN:
                    stepShot(1);
                    return 0;
                case VK_HOME:
                    shotIndex_ = 0;
                    loadShot();
                    InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                case VK_END:
                    shotIndex_ = (int)media_.size() - 1;
                    loadShot();
                    InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                default:
                    break;
            }
            break;
        case WM_CLOSE:
            shotVisible_ = false;
            shotImage_.reset();
            ShowWindow(hwnd, SW_HIDE);
            return 0;
    }
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

void MinerGUI::paintShotTo(HDC hdc) {
    if (shot_) paintShot(hdc);
}

void MinerGUI::openShotForShot() { showShot(0); }

void MinerGUI::addMediaForShot(const std::wstring& file) {
    addFilesToOpenNote({std::filesystem::path(file)});
}

void MinerGUI::foldMediaForShot(bool open) {
    notesMediaOpen_ = open;
    mediaNotice_.clear();
    layoutNotes();
    if (notes_) InvalidateRect(notes_, nullptr, TRUE);
}

}  // namespace SCMiner
