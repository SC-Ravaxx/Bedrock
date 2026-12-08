// Pictures kept with a note: pasting and adding them, the rail of pictures
// beside the note, and the window that shows one picture without leaving Bedrock.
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

// The rail: a heading that folds it away, the two ways in, and what the note
// holds. Newest at the top, the way the note list itself is ordered.
void MinerGUI::drawMediaRail(Gdiplus::Graphics& g, float x, float top, float bottom) {
    Gdiplus::Font headFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font smallButtonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);
    Gdiplus::StringFormat centred;
    centred.SetAlignment(Gdiplus::StringAlignmentCenter);
    centred.SetLineAlignment(Gdiplus::StringAlignmentCenter);

    const Gdiplus::RectF rail(x, top, mediaRailWidth(), bottom - top);
    fillRoundRect(g, rail, scaleF(R_CARD), COL_CARD);
    cardLight(g, rail, scaleF(R_CARD), scaleF(44));
    cardEdge(g, rail, scaleF(R_CARD));

    // The fold, as a chevron pointing the way the rail will go: out to the
    // left while it is folded, back to the right while it is open
    auto fold = [&](float cx, float cy, bool pointsLeft) {
        Gdiplus::Pen pen(COL_TEXT_DIM, scaleF(1.6f));
        pen.SetStartCap(Gdiplus::LineCapRound);
        pen.SetEndCap(Gdiplus::LineCapRound);
        pen.SetLineJoin(Gdiplus::LineJoinRound);
        const float half = scaleF(4), dx = (pointsLeft ? -0.55f : 0.55f) * half;
        const Gdiplus::PointF pts[3] = {Gdiplus::PointF(cx - dx, cy - half), Gdiplus::PointF(cx + dx, cy),
                                        Gdiplus::PointF(cx - dx, cy + half)};
        g.DrawLines(&pen, pts, 3);
    };

    // Folded: a strip with the word running down it, and how many there are
    // on a quiet badge under it - the one thing a folded rail has to say.
    // Not amber: a count of pictures is not a choice, and a loud disc would
    // read as something unread waiting.
    if (!notesMediaOpen_) {
        const Gdiplus::GraphicsState saved = g.Save();
        g.TranslateTransform(rail.X + rail.Width / 2, rail.Y + scaleF(34));
        g.RotateTransform(90.0f);
        g.DrawString(tr(L"MEDIA"), -1, &headFont, Gdiplus::PointF(0, -scaleF(6)),
                     media_.empty() ? &faintBrush : &dimBrush);
        g.Restore(saved);
        fold(rail.X + rail.Width / 2, rail.Y + scaleF(16), true);
        if (!media_.empty()) {
            Gdiplus::RectF word;
            g.MeasureString(tr(L"MEDIA"), -1, &headFont, Gdiplus::PointF(0, 0), &word);
            const std::wstring count = std::to_wstring(media_.size());
            const float d = scaleF(16);
            const Gdiplus::RectF badge(rail.X + (rail.Width - d) / 2, rail.Y + scaleF(34) + word.Width + scaleF(6),
                                       d, d);
            fillRoundRect(g, badge, d / 2, COL_CARD_HI);
            g.DrawString(count.c_str(), -1, &headFont, badge, &centred, &dimBrush);
        }
        noteHits_.push_back({rail, 20, 0});
        return;
    }

    const float left = rail.X + scaleF(12);
    const float right = rail.GetRight() - scaleF(12);
    float y = rail.Y + scaleF(10);
    {
        const std::wstring text =
            media_.empty() ? std::wstring(tr(L"MEDIA")) : tr(L"MEDIA  ·  ") + std::to_wstring(media_.size());
        g.DrawString(text.c_str(), -1, &headFont, Gdiplus::PointF(left, y + scaleF(4)), &faintBrush);
        fold(right - scaleF(4), y + scaleF(10), false);
        noteHits_.push_back({Gdiplus::RectF(rail.X, rail.Y, rail.Width, scaleF(26)), 20, 0});
    }
    y += scaleF(28);

    {
        const float gap = scaleF(6);
        const float wide = (right - left - gap) / 2.0f;
        auto button = [&](const wchar_t* label, int kind, int index) {
            const Gdiplus::RectF box(left + index * (wide + gap), y, wide, scaleF(24));
            drawButton(g, box, label, buttonFont, ButtonKind::Secondary, false, scaleF(R_CONTROL));
            noteHits_.push_back({box, kind, 0});
        };
        button(tr(L"Paste"), 21, 0);
        button(tr(L"Add file"), 22, 1);
    }
    y += scaleF(30);
    if (!mediaNotice_.empty()) {
        g.DrawString(mediaNotice_.c_str(), -1, &subFont,
                     Gdiplus::RectF(left, y, right - left, scaleF(30)), nullptr, &accentBrush);
    } else {
        // two lines where the rail is too narrow for one
        g.DrawString(tr(L"Ctrl+V pastes from the Snipping Tool"), -1, &subFont,
                     Gdiplus::RectF(left, y, right - left, scaleF(30)), nullptr, &faintBrush);
    }
    y += scaleF(34);

    if (media_.empty()) {
        g.DrawString(tr(L"No media yet. Media stays with the note "
                     L"when it is renamed, moved or deleted."),
                     -1, &subFont, Gdiplus::RectF(left, y, right - left, scaleF(60)), nullptr,
                     &faintBrush);
        return;
    }

    for (size_t i = 0; i < media_.size(); i++) {
        const auto& item = media_[i];
        const float wide = right - left;
        const float high = item.thumb ? wide * (float)item.thumb->GetHeight() /
                                            (float)item.thumb->GetWidth()
                                      : scaleF(40);
        if (y + high + scaleF(20) > rail.GetBottom() - scaleF(6)) {
            const std::wstring more = L"+" + std::to_wstring((int)(media_.size() - i)) +
                                      tr(L" more in the note's folder");
            g.DrawString(more.c_str(), -1, &subFont,
                         Gdiplus::RectF(left, y, wide, scaleF(28)), nullptr, &faintBrush);
            break;
        }
        const Gdiplus::RectF frame(left, y, wide, high);
        if (item.thumb) {
            g.DrawImage(item.thumb.get(), frame);
            notesRoundCorners(g, frame, scaleF(R_CONTROL), COL_CARD);
            strokeRoundRect(g, frame, scaleF(R_CONTROL), COL_GLASS_RIM);
        } else {
            fillRoundRect(g, frame, scaleF(R_CONTROL), COL_CARD_HI);
            g.DrawString(tr(L"Cannot be displayed"), -1, &subFont, frame, &centred, &faintBrush);
        }
        noteHits_.push_back({frame, 23, (int)i});
        g.DrawString(item.when.c_str(), -1, &subFont,
                     Gdiplus::PointF(left + scaleF(2), y + high + scaleF(5)), &faintBrush);
        // The cross, and while it is armed the word for what it will do
        const bool armed = (mediaConfirm_ == (int)i);
        const float crossW = armed ? scaleF(66) : scaleF(18);
        const Gdiplus::RectF cross(right - crossW, y + high + scaleF(3), crossW, scaleF(18));
        if (armed) {
            drawButton(g, cross, tr(L"Remove?"), smallButtonFont, ButtonKind::Danger, false, scaleF(R_CONTROL));
        } else {
            // drawn, like the chevrons, so it sits true in its box
            Gdiplus::Pen pen(COL_TEXT_FAINT, scaleF(1.3f));
            pen.SetStartCap(Gdiplus::LineCapRound);
            pen.SetEndCap(Gdiplus::LineCapRound);
            const float cx = cross.X + cross.Width / 2, cy = cross.Y + cross.Height / 2, h = scaleF(3.0f);
            g.DrawLine(&pen, cx - h, cy - h, cx + h, cy + h);
            g.DrawLine(&pen, cx - h, cy + h, cx + h, cy - h);
        }
        noteHits_.push_back({cross, 24, (int)i});
        y += high + scaleF(24);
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
    RECT desired = {0, 0, scale(SHOT_WIDTH), scale(SHOT_HEIGHT)};
    const DWORD style = WS_OVERLAPPEDWINDOW;
    AdjustWindowRectExForDpi(&desired, style, FALSE, 0, dpi_);
    shot_ = CreateWindowExW(0, L"BedrockShot", tr(L"Bedrock · Picture"), style,
                            CW_USEDEFAULT, CW_USEDEFAULT,
                            desired.right - desired.left, desired.bottom - desired.top,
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
