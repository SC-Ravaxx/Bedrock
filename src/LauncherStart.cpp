#include "LauncherStart.h"
#include "Lang.h"
#include "DevSwitch.h"
#include "GameFiles.h"

#include <cwctype>
#include <filesystem>
#include <system_error>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <tlhelp32.h>
#endif

namespace SCMiner {
namespace LauncherStart {

namespace {

const std::wstring WIDE_FLAG(FLAG, FLAG + std::char_traits<char>::length(FLAG));

std::wstring trimmed(const std::wstring& text) {
    size_t a = 0, b = text.size();
    while (a < b && std::iswspace(text[a])) a++;
    while (b > a && std::iswspace(text[b - 1])) b--;
    return text.substr(a, b - a);
}

bool sameText(const std::wstring& a, const std::wstring& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); i++) {
        if (std::towlower(a[i]) != std::towlower(b[i])) return false;
    }
    return true;
}

#ifdef _WIN32
// The waiter's: held while one runs, and the word for it to go
constexpr const wchar_t* WAITER_MUTEX = L"Local\\BedrockLauncherWait";
constexpr const wchar_t* WAITER_QUIT = L"Local\\BedrockLauncherWaitQuit";
// The main window's class (MinerGUI)
constexpr const wchar_t* MAIN_WINDOW = L"SCMinerGUI";

std::wstring ownExe() {
    std::vector<wchar_t> path(MAX_PATH);
    for (;;) {
        const DWORD n = GetModuleFileNameW(nullptr, path.data(), (DWORD)path.size());
        if (n == 0) return std::wstring();
        if (n < path.size()) return std::wstring(path.data(), n);
        path.resize(path.size() * 2);
    }
}

bool waiterRunning() {
    HANDLE m = OpenMutexW(SYNCHRONIZE, FALSE, WAITER_MUTEX);
    if (!m) return false;
    CloseHandle(m);
    return true;
}

// `exe`, with `arguments` after it, in its own folder; detached from this one
bool start(const std::wstring& exe, const std::wstring& arguments) {
    std::wstring line = L"\"" + exe + L"\"" + (arguments.empty() ? L"" : L" " + arguments);
    std::vector<wchar_t> buffer(line.begin(), line.end());
    buffer.push_back(0);
    const std::wstring folder = std::filesystem::path(exe).parent_path().wstring();
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), buffer.data(), nullptr, nullptr, FALSE, 0, nullptr,
                        folder.empty() ? nullptr : folder.c_str(), &si, &pi)) {
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}
#endif

}  // namespace

std::wstring commandFor(const std::wstring& exe) { return L"\"" + exe + L"\" " + WIDE_FLAG; }

std::wstring exeOf(const std::wstring& command) {
    const std::wstring c = trimmed(command);
    if (c.size() < 2 || c[0] != L'"') return std::wstring();
    const size_t close = c.find(L'"', 1);
    if (close == std::wstring::npos || close == 1) return std::wstring();
    if (trimmed(c.substr(close + 1)) != WIDE_FLAG) return std::wstring();
    return c.substr(1, close - 1);
}

std::wstring runKey() {
    if (const char* own = DEV_ENV("BEDROCK_RUN_KEY")) {
        if (*own) return std::wstring(own, own + std::char_traits<char>::length(own));
    }
    return RUN_KEY;
}

bool opensNow(bool launcherUp, bool launcherWasUp, bool bedrockUp) {
    return launcherUp && !launcherWasUp && !bedrockUp;
}

#ifdef _WIN32

HeldProgram::HeldProgram(std::function<unsigned long()> find) : find_(std::move(find)) {}

HeldProgram::~HeldProgram() {
    if (held_) CloseHandle(held_);
}

bool HeldProgram::up() {
    if (held_) {
        if (WaitForSingleObject(held_, 0) == WAIT_TIMEOUT) return true;
        CloseHandle(held_);
        held_ = nullptr;
    }
    const unsigned long id = find_();
    if (!id) return false;
    // (one that does not let itself be held is looked for again next time)
    held_ = OpenProcess(SYNCHRONIZE, FALSE, id);
    // the id once more under its name: while a handle is open Windows gives the id to no other process, so a launcher
    // that ended between the walk and the open is not held in a stranger's place (it is looked for again next time)
    if (held_ && find_() != id) {
        CloseHandle(held_);
        held_ = nullptr;
    }
    return true;
}

bool available() { return true; }

std::wstring entry(const std::wstring& key) {
    DWORD bytes = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, key.c_str(), ENTRY, RRF_RT_REG_SZ, nullptr, nullptr, &bytes) != ERROR_SUCCESS ||
        bytes < sizeof(wchar_t)) {
        return std::wstring();
    }
    std::vector<wchar_t> text(bytes / sizeof(wchar_t) + 1, 0);
    bytes = (DWORD)(text.size() * sizeof(wchar_t));
    if (RegGetValueW(HKEY_CURRENT_USER, key.c_str(), ENTRY, RRF_RT_REG_SZ, nullptr, text.data(), &bytes) !=
        ERROR_SUCCESS) {
        return std::wstring();
    }
    return std::wstring(text.data());
}

bool setEntry(const std::wstring& command, const std::wstring& key) {
    if (command.empty()) {
        const LSTATUS gone = RegDeleteKeyValueW(HKEY_CURRENT_USER, key.c_str(), ENTRY);
        return gone == ERROR_SUCCESS || gone == ERROR_FILE_NOT_FOUND || gone == ERROR_PATH_NOT_FOUND;
    }
    HKEY k = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, key.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &k, nullptr) !=
        ERROR_SUCCESS) {
        return false;
    }
    const LSTATUS set = RegSetValueExW(k, ENTRY, 0, REG_SZ, reinterpret_cast<const BYTE*>(command.c_str()),
                                       (DWORD)((command.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(k);
    return set == ERROR_SUCCESS;
}

bool isOn() { return !exeOf(entry()).empty(); }

bool setOn(bool on, std::string& why) {
    if (!on) {
        // (an entry of another program's by the name is left alone)
        if (isOn() && !setEntry(std::wstring())) {
            why = TR_NOOP("Windows did not let Bedrock change its startup list");
            return false;
        }
        stopWaiter();
        return true;
    }
    const std::wstring exe = ownExe();
    if (exe.empty()) {
        why = TR_NOOP("Bedrock could not find its own exe");
        return false;
    }
    // a waiter there is (another folder's, or this one's) makes room
    stopWaiter();
    if (!setEntry(commandFor(exe))) {
        why = TR_NOOP("Windows did not let Bedrock change its startup list");
        return false;
    }
    // ...and from now on, not from the next sign-in only
    start(exe, WIDE_FLAG);
    return true;
}

void keep() {
    const std::wstring target = exeOf(entry());
    if (target.empty()) return;
    const std::wstring exe = ownExe();
    if (exe.empty()) return;
    if (!sameText(target, exe)) {
        std::error_code ec;
        if (std::filesystem::exists(std::filesystem::path(target), ec)) return;   // another Bedrock's
        if (!setEntry(commandFor(exe))) return;
    }
    if (!waiterRunning()) start(exe, WIDE_FLAG);
}

void stopWaiter() {
    HANDLE quit = OpenEventW(EVENT_MODIFY_STATE, FALSE, WAITER_QUIT);
    if (!quit) return;
    SetEvent(quit);
    CloseHandle(quit);
    for (int i = 0; i < 50 && waiterRunning(); i++) Sleep(100);
}

int wait() {
    HANDLE quit = CreateEventW(nullptr, TRUE, FALSE, WAITER_QUIT);
    HANDLE mine = CreateMutexW(nullptr, TRUE, WAITER_MUTEX);
    if (!mine || GetLastError() == ERROR_ALREADY_EXISTS) {
        // one waits already
        if (mine) CloseHandle(mine);
        if (quit) CloseHandle(quit);
        return 0;
    }
    // a word to go that came before this one took over was for the one before
    if (quit) ResetEvent(quit);
    const std::wstring exe = ownExe();
    bool was = false;
    HeldProgram launcher([] { return GameFiles::processId({LAUNCHER_EXE}); });
    for (;;) {
        // unticked, or ticked in another folder's Bedrock: this one is done
        if (!sameText(exeOf(entry()), exe)) break;
        const bool up = launcher.up();
        if (opensNow(up, was, FindWindowW(MAIN_WINDOW, nullptr) != nullptr)) start(exe, std::wstring());
        was = up;
        if (quit ? WaitForSingleObject(quit, 2000) == WAIT_OBJECT_0 : (Sleep(2000), false)) break;
    }
    ReleaseMutex(mine);
    CloseHandle(mine);
    if (quit) CloseHandle(quit);
    return 0;
}

#else

bool available() { return false; }
std::wstring entry(const std::wstring&) { return std::wstring(); }
bool setEntry(const std::wstring&, const std::wstring&) { return false; }
bool isOn() { return false; }
bool setOn(bool, std::string& why) {
    why = TR_NOOP("Only on Windows");
    return false;
}
void keep() {}
void stopWaiter() {}
int wait() { return 0; }

#endif

}  // namespace LauncherStart
}  // namespace SCMiner
