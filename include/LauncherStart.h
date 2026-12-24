#pragma once
// Bedrock opened with the RSI Launcher - a box in the Settings, off until it
// is ticked. Ticked, Bedrock puts an entry of its own into the list of what
// Windows starts at sign-in (the Run key); from there Bedrock starts as a
// waiter, without a window, and opens Bedrock each time the launcher starts
// while none is open. Unticked, the entry goes, and the waiter with it.
//
// The waiter is Bedrock.exe with FLAG, nothing of the app loaded; it looks
// every two seconds. It holds the exe, so it is let go of before an update
// writes over it (stopWaiter), and the Bedrock the update starts brings it
// back (keep).
#include <functional>
#include <string>

namespace SCMiner {
namespace LauncherStart {

constexpr const char* FLAG = "--with-launcher";
// The launcher's process
constexpr const wchar_t* LAUNCHER_EXE = L"RSI Launcher.exe";
// Windows' list, for this user, and the entry's name in it
constexpr const wchar_t* RUN_KEY = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr const wchar_t* ENTRY = L"Bedrock";

// The entry's command for an exe; the exe of a command that is one ("" where
// it is not: another program's, or Bedrock's without FLAG)
std::wstring commandFor(const std::wstring& exe);
std::wstring exeOf(const std::wstring& command);
// Whether the waiter opens Bedrock: the launcher up now and not at its last
// look, and no Bedrock open
bool opensNow(bool launcherUp, bool launcherWasUp, bool bedrockUp);

#ifdef _WIN32
// Whether the program `find` looks for runs, asked at each look: the process
// found is held - once `find` names its id a second time after the open - and
// only asked whether it still runs (0.003 ms); `find` walks
// the process list again once that one has ended (up to 5 ms a walk)
class HeldProgram {
public:
    explicit HeldProgram(std::function<unsigned long()> find);
    ~HeldProgram();
    HeldProgram(const HeldProgram&) = delete;
    HeldProgram& operator=(const HeldProgram&) = delete;
    bool up();

private:
    std::function<unsigned long()> find_;
    void* held_ = nullptr;
};
#endif

// Whether this system has such a list (Windows)
bool available();
// The list's key: RUN_KEY, or in a developer's build BEDROCK_RUN_KEY's, so
// the waiter can be tried without an entry in Windows' own list
std::wstring runKey();
// The entry's command under `key` (HKEY_CURRENT_USER), "" where there is none
std::wstring entry(const std::wstring& key = runKey());
// ...written; "" takes it away. False where Windows would not.
bool setEntry(const std::wstring& command, const std::wstring& key = runKey());

// The box: ticked where an entry of Bedrock's is there
bool isOn();
// Ticked: the entry written for this exe, and the waiter started at once.
// Unticked: the entry and the waiter gone. `why` where it could not be.
bool setOn(bool on, std::string& why);
// At Bedrock's start: an entry whose exe is gone (the folder was moved)
// points here instead, and where the entry is this exe's a waiter runs
void keep();
// The waiter told to go, and given a moment to (before an update)
void stopWaiter();
// The waiter itself (Bedrock.exe FLAG); its exit code
int wait();

}  // namespace LauncherStart
}  // namespace SCMiner
