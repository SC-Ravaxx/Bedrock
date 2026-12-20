// The pointer's log (CursorLog.h): dev builds on Windows only.
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)

#include "CursorLog.h"

#include <windows.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cwctype>
#include <utility>

namespace SCMiner {
namespace CursorLog {

namespace {

constexpr long long FLUSH_MS = 5000;          // the lines go to the file this often
constexpr long long GAME_CHECK_MS = 2000;     // whether the game runs is asked this often
constexpr size_t KEEP_MOST = 8u << 20;        // lines the file would not take are kept up to this many bytes

// The shapes Windows lends every program; any other picture is a program's own
int shapeOf(HCURSOR cursor) {
    if (!cursor) return 0;
    static const HCURSOR arrow = LoadCursor(nullptr, IDC_ARROW);
    static const HCURSOR ibeam = LoadCursor(nullptr, IDC_IBEAM);
    static const HCURSOR hand = LoadCursor(nullptr, IDC_HAND);
    static const HCURSOR others[] = {
        LoadCursor(nullptr, IDC_WAIT),     LoadCursor(nullptr, IDC_APPSTARTING), LoadCursor(nullptr, IDC_CROSS),
        LoadCursor(nullptr, IDC_SIZEALL),  LoadCursor(nullptr, IDC_SIZENS),      LoadCursor(nullptr, IDC_SIZEWE),
        LoadCursor(nullptr, IDC_SIZENWSE), LoadCursor(nullptr, IDC_SIZENESW),    LoadCursor(nullptr, IDC_NO),
        LoadCursor(nullptr, IDC_UPARROW),  LoadCursor(nullptr, IDC_HELP)};
    if (cursor == arrow) return 1;
    if (cursor == ibeam) return 2;
    if (cursor == hand) return 3;
    for (HCURSOR other : others) {
        if (cursor == other) return 4;
    }
    return 5;
}

// The program a process runs is Star Citizen's
bool runsTheGame(DWORD pid) {
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return false;
    wchar_t path[MAX_PATH] = {};
    DWORD length = MAX_PATH;
    const bool named = QueryFullProcessImageNameW(process, 0, path, &length) != FALSE;
    CloseHandle(process);
    if (!named) return false;
    std::wstring name(path, length);
    const size_t slash = name.find_last_of(L"\\/");
    if (slash != std::wstring::npos) name.erase(0, slash + 1);
    for (wchar_t& c : name) c = (wchar_t)std::towlower(c);
    return name == L"starcitizen.exe";
}

// The rectangle the pointer is held to, "" where it may go anywhere on the desktop
std::string clipOf() {
    RECT clip{};
    if (!GetClipCursor(&clip)) return {};
    const int x = GetSystemMetrics(SM_XVIRTUALSCREEN), y = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const RECT desktop{x, y, x + GetSystemMetrics(SM_CXVIRTUALSCREEN), y + GetSystemMetrics(SM_CYVIRTUALSCREEN)};
    if (EqualRect(&clip, &desktop)) return {};
    char text[64];
    std::snprintf(text, sizeof text, "%ld %ld %ld %ld", clip.left, clip.top, clip.right, clip.bottom);
    return text;
}

const char* wordFor(Why why) {
    switch (why) {
        case Why::Changed: return "changed";
        case Why::Moved: return "moved";
        case Why::Beat: return "beat";
        default: return "";
    }
}

}  // namespace

const char* const HEADER = "time,flags,shape,x,y,front,clip,overlay,over,through,buttons,seat,why";

int overOf(int x, int y, const Area& overlay, const Area& strip) {
    const auto in = [x, y](const Area& a) { return x >= a.left && x < a.right && y >= a.top && y < a.bottom; };
    if (in(strip)) return 2;
    return in(overlay) ? 1 : 0;
}

Why whyALine(const Look& last, const Look& now, long long sinceMs) {
    if (now.flags != last.flags || now.shape != last.shape || now.front != last.front || now.clip != last.clip ||
        now.overlay != last.overlay || now.over != last.over || now.through != last.through ||
        now.buttons != last.buttons || now.seat != last.seat) {
        return Why::Changed;
    }
    const bool moved = std::abs(now.x - last.x) >= MOVE_PX || std::abs(now.y - last.y) >= MOVE_PX;
    const long long every = now.shows() || now.over != 0 ? MOVE_MS : HIDDEN_MS;
    if (moved && sinceMs >= every) return Why::Moved;
    if (sinceMs >= BEAT_MS) return Why::Beat;
    return Why::None;
}

std::string lineOf(const std::string& time, const Look& look, const char* why) {
    char text[256];
    std::snprintf(text, sizeof text, "%s,%d,%d,%d,%d,%d,%s,%d,%d,%d,%d,%d,%s", time.c_str(), look.flags, look.shape,
                  look.x, look.y, look.front, look.clip.c_str(), look.overlay ? 1 : 0, look.over,
                  look.through ? 1 : 0, look.buttons, look.seat, why);
    return text;
}

Logger::~Logger() {
    stop();
}

void Logger::start(void* window, Hooks hooks) {
    if (thread_.joinable()) return;
    window_ = window;
    hooks_ = std::move(hooks);
    frontPid_ = 0;
    stopping_ = false;
    thread_ = std::thread([this] { run(); });
}

void Logger::stop() {
    if (!thread_.joinable()) return;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
    }
    wake_.notify_all();
    thread_.join();
}

void Logger::setOverlay(bool on, void* strip) {
    overlayOn_ = on;
    strip_ = strip;
}

void Logger::setSeat(int seat) {
    seat_ = seat;
}

void Logger::note(const std::string& word) {
    std::lock_guard<std::mutex> lock(mutex_);
    notes_.push_back(word);
}

std::vector<std::string> Logger::takeNotes() {
    std::lock_guard<std::mutex> lock(mutex_);
    return std::exchange(notes_, {});
}

bool Logger::pause(long long ms) {
    std::unique_lock<std::mutex> lock(mutex_);
    return !wake_.wait_for(lock, std::chrono::milliseconds(ms), [this] { return stopping_.load(); });
}

Look Logger::take() {
    Look look;
    CURSORINFO info{};
    info.cbSize = sizeof info;
    if (GetCursorInfo(&info)) {
        look.flags = (int)(info.flags & (CURSOR_SHOWING | CURSOR_SUPPRESSED));
        look.shape = shapeOf(info.hCursor);
        look.x = info.ptScreenPos.x;
        look.y = info.ptScreenPos.y;
    }
    if (const HWND front = GetForegroundWindow()) {
        DWORD pid = 0;
        GetWindowThreadProcessId(front, &pid);
        if (pid != frontPid_) {
            frontPid_ = pid;
            frontKind_ = pid == GetCurrentProcessId() ? 2 : runsTheGame(pid) ? 1 : 0;
        }
        look.front = frontKind_;
    }
    look.clip = clipOf();
    look.overlay = overlayOn_;
    const HWND window = static_cast<HWND>(window_);
    const HWND strip = static_cast<HWND>(strip_.load());
    RECT rect{}, stripRect{};
    if (look.overlay && window && IsWindowVisible(window) && GetWindowRect(window, &rect)) {
        if (!strip || !IsWindowVisible(strip) || !GetWindowRect(strip, &stripRect)) stripRect = {};
        look.over = overOf(look.x, look.y, {rect.left, rect.top, rect.right, rect.bottom},
                           {stripRect.left, stripRect.top, stripRect.right, stripRect.bottom});
        look.through = (GetWindowLongPtrW(look.over == 2 ? strip : window, GWL_EXSTYLE) & WS_EX_TRANSPARENT) != 0;
    }
    if (look.over != 0) {
        const bool left = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
        const bool right = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
        look.buttons = (left ? 1 : 0) | (right ? 2 : 0);
    }
    look.seat = seat_;
    return look;
}

void Logger::flush() {
    if (lines_.empty()) return;
    const bool written = hooks_.write && hooks_.write(lines_);
    if (written || lines_.size() > KEEP_MOST) lines_.clear();
}

void Logger::run() {
    using Clock = std::chrono::steady_clock;
    const auto msSince = [](Clock::time_point then) {
        return (long long)std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - then).count();
    };
    const auto now = [this] { return hooks_.now ? hooks_.now() : std::string(); };
    Clock::time_point gameChecked{}, lastLine{}, flushed = Clock::now();
    bool gameUp = false;
    Look last;
    // the first look before the first pause: a game already up has its line at once
    do {
        if (msSince(gameChecked) >= GAME_CHECK_MS) {
            gameChecked = Clock::now();
            const bool up = hooks_.gameRunning && hooks_.gameRunning();
            if (up != gameUp) {
                gameUp = up;
                frontPid_ = 0;   // a new game may have an old process id
                if (up) last = take();
                lines_ += lineOf(now(), last, up ? "game up" : "game closed") + "\n";
                lastLine = Clock::now();
            }
        }
        const std::vector<std::string> notes = takeNotes();
        if (gameUp) {
            const Look look = take();
            const Why why = whyALine(last, look, msSince(lastLine));
            for (const std::string& word : notes) lines_ += lineOf(now(), look, word.c_str()) + "\n";
            if (notes.empty() && why != Why::None) lines_ += lineOf(now(), look, wordFor(why)) + "\n";
            if (!notes.empty() || why != Why::None) {
                last = look;
                lastLine = Clock::now();
            }
        }
        if (msSince(flushed) >= FLUSH_MS) {
            flush();
            flushed = Clock::now();
        }
    } while (pause(LOOK_MS));
    flush();
}

}  // namespace CursorLog
}  // namespace SCMiner

#endif  // BEDROCK_DEV_TOOLS && _WIN32
