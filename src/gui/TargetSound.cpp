// The own sound for target ores, in the Settings under the box: the file
// dialog opened without holding the app up, the file chosen handed to the
// app, and what the row shows - the name in use or why a file was refused.
// The check of the file and playing are TargetPing's.
#include "GuiInternal.h"
#include "Lang.h"
#include "TargetPing.h"

#include <atomic>
#include <thread>
#ifdef _WIN32
#include <objbase.h>
#endif

namespace SCMiner {

// A dialog on its way: where the file chosen is put ("" - none chosen), and
// that it is there
struct MinerGUI::TargetSoundPick {
    std::wstring file;
    std::atomic<bool> done{false};
};

void MinerGUI::setTargetSound(const std::string& name) {
    targetSoundName_ = toW(name);
    targetSoundFault_ = 0;
    if (settings_) InvalidateRect(settings_, nullptr, FALSE);
}

void MinerGUI::setTargetSoundRefused(int fault) {
    targetSoundFault_ = fault;
    if (settings_) InvalidateRect(settings_, nullptr, FALSE);
}

// "Choose sound": the dialog the app's other files are picked with. The app
// goes on while it is open - Windows runs it on a thread of its own, the
// Linux window system shows it and tells later. One at a time.
void MinerGUI::pickTargetSound() {
    if (headless_ || targetSoundPick_) return;
    const std::shared_ptr<TargetSoundPick> pick = std::make_shared<TargetSoundPick>();
    targetSoundPick_ = pick;
    targetSoundFault_ = 0;
    // (title and filter as the other file dialogs write them, so the language
    // file has them; the thread gets its own copies)
    const std::wstring title = tr(L"Choose sound");
    const std::wstring filter = dialogFilter({{tr(L"Sounds (*.wav;*.mp3)"), L"*.wav;*.mp3"}, {tr(L"All files"), L"*.*"}});
#ifdef _WIN32
    std::thread([pick, owner = settings_, title, filter] {
        // (the dialog wants COM on the thread it runs on)
        const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        pick->file = askForDataFile(owner, false, L"", filter.c_str(), title.c_str(), nullptr);
        if (SUCCEEDED(com)) CoUninitialize();
        pick->done = true;
    }).detach();
#else
    OpenFileNameLater(settings_, title.c_str(), filter.c_str(), [pick](const std::wstring& file) {
        pick->file = file;
        pick->done = true;
    });
#endif
}

// The row under the box: "Choose sound"; beside it the own file's name, or
// in red why the file just chosen was refused; and at the row's end "Use
// default", only while an own file is in use.
void MinerGUI::drawTargetSoundRow(Gdiplus::Graphics& g, const Gdiplus::RectF& row, const Gdiplus::Font& buttonFont,
                                  const Gdiplus::Font& wordFont) {
    const auto widthOf = [&](const wchar_t* text) {
        Gdiplus::RectF box;
        g.MeasureString(text, -1, &buttonFont, Gdiplus::PointF(0, 0), &box);
        return box.Width;
    };
    const wchar_t* const chooseWords = tr(L"Choose sound");
    const Gdiplus::RectF choose(row.X, row.Y, widthOf(chooseWords) + scaleF(24), row.Height);
    drawButton(g, choose, chooseWords, buttonFont, ButtonKind::Secondary, isHot(hoverSettings_, choose), scaleF(R_CONTROL));
    settingsHits_.push_back({choose, 19, 0});
    float right = row.GetRight();
    if (!targetSoundName_.empty()) {
        const wchar_t* const backWords = tr(L"Use default");
        const float wide = widthOf(backWords) + scaleF(24);
        const Gdiplus::RectF back(right - wide, row.Y, wide, row.Height);
        drawButton(g, back, backWords, buttonFont, ButtonKind::Ghost, isHot(hoverSettings_, back), scaleF(R_CONTROL));
        settingsHits_.push_back({back, 20, 0});
        right = back.X;
    }
    std::wstring words = targetSoundName_;
    if (targetSoundFault_ == (int)TargetPing::SoundFault::NotSound) {
        words = tr(L"Not a WAV or MP3 file");
    } else if (targetSoundFault_ == (int)TargetPing::SoundFault::TooLong) {
        words = fill(tr(L"Too long - {0} seconds at most"), {std::to_wstring((int)TargetPing::SOUND_SECONDS_MOST)});
    }
    if (words.empty()) return;
    Gdiplus::StringFormat oneLine;
    oneLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    Gdiplus::SolidBrush ink(targetSoundFault_ != 0 ? COL_RED : COL_TEXT_DIM);
    const float x = choose.GetRight() + scaleF(10);
    g.DrawString(words.c_str(), -1, &wordFont, Gdiplus::RectF(x, row.Y, right - scaleF(10) - x, row.Height), &oneLine, &ink);
}

bool MinerGUI::takeTargetSoundPick(std::wstring& file) {
    if (!targetSoundPick_ || !targetSoundPick_->done) return false;
    file = targetSoundPick_->file;
    targetSoundPick_.reset();
    return !file.empty();
}

}  // namespace SCMiner
