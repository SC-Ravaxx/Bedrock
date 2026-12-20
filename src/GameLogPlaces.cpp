// Where Star Citizen's Game.log is: see GameLogPlaces.h.
#include "GameLogPlaces.h"
#include "GameFiles.h"
#include "TextField.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>

#ifdef _WIN32
#include <windows.h>
#include <tlhelp32.h>
#endif

namespace SCMiner::GameLogPlaces {

std::filesystem::path fromUtf8(const std::string& text) {
#ifdef _WIN32
    return std::filesystem::path(Chars::toWide(Chars::fromUtf8(text)));
#else
    return std::filesystem::path(text);
#endif
}

std::string toUtf8(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return std::string(text.begin(), text.end());
}

std::filesystem::path besideExe(const std::filesystem::path& exe) {
    return exe.parent_path().parent_path() / "Game.log";
}

// The Game.log beside the first of `exes` that has one; empty where none has
static std::filesystem::path firstExeLog(const std::vector<std::filesystem::path>& exes) {
    std::error_code ec;
    for (const std::filesystem::path& exe : exes) {
        const std::filesystem::path log = besideExe(exe);
        if (std::filesystem::exists(log, ec)) return log;
    }
    return {};
}

// ...the running game's own logs first (off /proc, Linux: gameLogs), the first that is there
static std::filesystem::path firstRunningLog(const std::vector<std::filesystem::path>& logs,
                                             const std::vector<std::filesystem::path>& exes) {
    std::error_code ec;
    for (const std::filesystem::path& log : logs) {
        if (std::filesystem::exists(log, ec)) return log;
    }
    return firstExeLog(exes);
}

#ifdef _WIN32
// The exe a process runs, as far as it lets that be read
static std::filesystem::path imageOf(DWORD pid) {
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return {};
    wchar_t exe[1024] = {};
    DWORD length = 1024;
    std::filesystem::path path;
    if (QueryFullProcessImageNameW(process, 0, exe, &length)) path = exe;
    CloseHandle(process);
    return path;
}
#endif

std::vector<std::filesystem::path> runningExes(const std::wstring& name) {
    std::vector<std::filesystem::path> exes;
#ifdef _WIN32
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return exes;
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof entry;
    for (BOOL more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry)) {
        if (_wcsicmp(entry.szExeFile, name.c_str()) != 0) continue;
        const std::filesystem::path exe = imageOf(entry.th32ProcessID);
        if (!exe.empty()) exes.push_back(exe);
    }
    CloseHandle(snapshot);
#else
    (void)name;
#endif
    return exes;
}

std::vector<std::filesystem::path> gameExes() {
    std::vector<std::filesystem::path> exes = runningExes(L"StarCitizen.exe");
#ifdef _WIN32
    std::vector<DWORD> owners;
    EnumWindows(
        [](HWND hwnd, LPARAM param) -> BOOL {
            char cls[64] = {};
            if (GetClassNameA(hwnd, cls, sizeof(cls)) && std::strcmp(cls, "CryENGINE") == 0) {
                DWORD pid = 0;
                GetWindowThreadProcessId(hwnd, &pid);
                if (pid) reinterpret_cast<std::vector<DWORD>*>(param)->push_back(pid);
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&owners));
    for (DWORD pid : owners) {
        const std::filesystem::path exe = imageOf(pid);
        if (!exe.empty() && std::find(exes.begin(), exes.end(), exe) == exes.end()) exes.push_back(exe);
    }
#endif
    return exes;
}

std::string inWinePrefix(const std::string& prefix, const std::string& windowsPath) {
    if (!windowsPath.empty() && windowsPath[0] == '/') return windowsPath;
    if (windowsPath.size() < 3 || windowsPath[1] != ':' || (windowsPath[2] != '\\' && windowsPath[2] != '/')) return {};
    const char letter = static_cast<char>(std::tolower(static_cast<unsigned char>(windowsPath[0])));
    if (letter < 'a' || letter > 'z' || prefix.empty()) return {};
    std::string unixPath = prefix;
    while (unixPath.size() > 1 && unixPath.back() == '/') unixPath.pop_back();
    unixPath += std::string("/dosdevices/") + letter + ':';
    for (size_t i = 2; i < windowsPath.size(); i++) unixPath += windowsPath[i] == '\\' ? '/' : windowsPath[i];
    return unixPath;
}

// The name Wine gives the game's process: its exe's, cut to the kernel's 15 letters
static constexpr const char* GAME_PROCESS = "StarCitizen.exe";

// The words of a /proc file that ends each with a NUL (cmdline, environ); none where it cannot be read
static std::vector<std::string> nulSeparated(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::vector<std::string> words;
    for (std::string word; std::getline(in, word, '\0');) words.push_back(word);
    return words;
}

// `name`'s value in an environment of NAME=value words; empty where it is not set
static std::string valueOf(const std::vector<std::string>& environment, const std::string& name) {
    for (const std::string& word : environment) {
        if (word.size() > name.size() && word[name.size()] == '=' && word.compare(0, name.size(), name) == 0) {
            return word.substr(name.size() + 1);
        }
    }
    return {};
}

// The file a unix path names as Wine opens it: each name in the case its folder has it in where the exact one is
// missing (GameFiles::child), the links (dosdevices) resolved; empty where there is none
static std::filesystem::path asWineOpens(const std::string& unixPath) {
    if (unixPath.empty()) return {};
    const std::filesystem::path given = fromUtf8(unixPath);
    std::filesystem::path file = given.root_path();
    for (const std::filesystem::path& name : given.relative_path()) file = GameFiles::child(file, toUtf8(name));
    std::error_code ec;
    const std::filesystem::path real = std::filesystem::canonical(file, ec);
    return ec ? std::filesystem::path() : real;
}

// The Game.log one process of the game writes: the one it has open, else the one beside its exe in its own prefix
static std::filesystem::path logOfProcess(const std::filesystem::path& process) {
    std::error_code ec;
    std::filesystem::directory_iterator it(process / "fd", ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        std::error_code e;
        const std::filesystem::path target = std::filesystem::read_symlink(it->path(), e);
        if (!e && target.is_absolute() && target.filename() == "Game.log") return target;
    }
    const std::vector<std::string> words = nulSeparated(process / "cmdline");
    if (words.empty()) return {};
    const std::vector<std::string> environment = nulSeparated(process / "environ");
    std::string prefix = valueOf(environment, "WINEPREFIX");
    const std::string home = valueOf(environment, "HOME");
    if (prefix.empty() && !home.empty()) prefix = home + "/.wine";
    const std::filesystem::path exe = asWineOpens(inWinePrefix(prefix, words.front()));
    return exe.empty() ? std::filesystem::path() : besideExe(exe);
}

std::vector<std::filesystem::path> procGameLogs(const std::filesystem::path& proc) {
    std::vector<std::filesystem::path> logs;
    std::error_code ec;
    std::filesystem::directory_iterator it(proc, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        const std::string pid = toUtf8(it->path().filename());
        if (pid.empty() || pid.find_first_not_of("0123456789") != std::string::npos) continue;
        std::ifstream in(it->path() / "comm");
        std::string comm;
        std::getline(in, comm);
        if (comm != GAME_PROCESS) continue;
        const std::filesystem::path log = logOfProcess(it->path());
        if (!log.empty() && std::find(logs.begin(), logs.end(), log) == logs.end()) logs.push_back(log);
    }
    return logs;
}

std::vector<std::filesystem::path> gameLogs() {
#ifdef _WIN32
    return {};
#else
    return procGameLogs("/proc");
#endif
}

// The folder of the last launch one launcher log names. The log is JSON, one
// object a line, so the backslashes come doubled; the folder runs to the
// line's last ")" - a folder may hold one of its own, "D:\Games (SSD)\...".
static std::filesystem::path lastLaunch(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::string line, folder;
    while (std::getline(in, line)) {
        const size_t k = line.find("Launching Star Citizen ");
        if (k == std::string::npos) continue;
        const size_t a = line.find(" from (", k);
        const size_t b = line.rfind(')');
        if (a == std::string::npos || b == std::string::npos || b < a + 7) continue;
        const std::string raw = line.substr(a + 7, b - a - 7);
        std::string path;
        for (size_t i = 0; i < raw.size(); i++) {
            if (raw[i] == '\\' && i + 1 < raw.size() && raw[i + 1] == '\\') i++;
            path += raw[i];
        }
        folder = path;   // the last launch wins
    }
    return folder.empty() ? std::filesystem::path() : fromUtf8(folder);
}

std::filesystem::path launchedFrom(const std::filesystem::path& logs) {
    for (const char* name : {"log.log", "log.old.log"}) {
        const std::filesystem::path folder = lastLaunch(logs / name);
        if (!folder.empty()) return folder;
    }
    return {};
}

std::filesystem::path locate(const Clues& clues) {
    std::error_code ec;
    const auto there = [&](const std::filesystem::path& log) { return !log.empty() && std::filesystem::exists(log, ec); };
    if (!clues.pinned.empty()) {
        const std::filesystem::path pinned = fromUtf8(clues.pinned);
        if (there(pinned)) return pinned;
    }
    const std::filesystem::path running = firstRunningLog(clues.logs, clues.exes);
    if (!running.empty()) return running;
    if (!clues.launcherLogs.empty()) {
        const std::filesystem::path folder = launchedFrom(clues.launcherLogs);
        if (!folder.empty() && there(folder / "Game.log")) return folder / "Game.log";
    }
    if (there(clues.scanned)) return clues.scanned;
    if (!clues.foundBefore.empty()) {
        const std::filesystem::path before = fromUtf8(clues.foundBefore);
        if (there(before)) return before;
    }
    return {};
}

std::filesystem::path writtenSince(const std::filesystem::path& log, std::chrono::seconds slack) {
    std::error_code ec;
    if (log.empty()) return {};
    const auto written = std::filesystem::last_write_time(log, ec);
    if (ec) return {};
    const std::filesystem::path channel = log.parent_path();
    std::filesystem::path newest;
    auto newestTime = written + slack;
    std::filesystem::directory_iterator it(channel.parent_path(), ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        std::error_code e;
        if (!it->is_directory(e)) continue;
        if (std::filesystem::equivalent(it->path(), channel, e)) continue;
        const std::filesystem::path other = it->path() / "Game.log";
        const auto when = std::filesystem::last_write_time(other, e);
        if (e || when <= newestTime) continue;
        newest = other;
        newestTime = when;
    }
    return newest;
}

std::filesystem::path runningGameLog(const std::filesystem::path& followed,
                                     const std::vector<std::filesystem::path>& exes, std::chrono::seconds slack,
                                     const std::vector<std::filesystem::path>& logs) {
    if (followed.empty()) return {};
    const std::filesystem::path log = firstRunningLog(logs, exes);
    if (log.empty()) return writtenSince(followed, slack);
    std::error_code ec;
    return std::filesystem::equivalent(log.parent_path(), followed.parent_path(), ec) ? std::filesystem::path() : log;
}

std::filesystem::path runningChannel(const std::filesystem::path& followed,
                                     const std::vector<std::filesystem::path>& exes, std::chrono::seconds slack,
                                     const std::vector<std::filesystem::path>& logs) {
    const std::filesystem::path log = firstRunningLog(logs, exes);
    if (!log.empty()) return log.parent_path();
    if (followed.empty()) return {};
    const std::filesystem::path since = writtenSince(followed, slack);
    return (since.empty() ? followed : since).parent_path();
}

}  // namespace SCMiner::GameLogPlaces
