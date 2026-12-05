// Playing the ping for a target ore (TargetPing.h), never waited for by the
// caller. Windows: PlaySound from memory, on a thread of its own. Linux: the
// system's own player - paplay, pw-play or aplay, whichever is there and
// plays - given the ping as a file in memory; nothing is linked for it.
#include "TargetPing.h"

#include <atomic>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#else
#include <cerrno>
#include <cstdlib>
#include <fcntl.h>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;
#endif

namespace SCMiner::TargetPing {

// One ping at a time: while this is set, another asked for is dropped
static std::atomic<bool> g_sounding{false};

#ifdef _WIN32

bool play() {
    if (g_sounding.exchange(true)) return true;
    std::thread([] {
        const std::vector<unsigned char>& bytes = wav();
        PlaySoundW(reinterpret_cast<LPCWSTR>(bytes.data()), nullptr,
                   SND_MEMORY | SND_SYNC | SND_NODEFAULT | SND_NOSTOP);
        g_sounding = false;
    }).detach();
    return true;
}

#else

std::vector<std::string> findPlayers(const std::string& path) {
    std::vector<std::string> found;
    for (const char* name : PLAYERS) {
        size_t at = 0;
        while (at <= path.size()) {
            const size_t colon = path.find(':', at);
            const size_t end = colon == std::string::npos ? path.size() : colon;
            const std::string file = path.substr(at, end - at) + "/" + name;
            struct stat info {};
            if (end > at && stat(file.c_str(), &info) == 0 && S_ISREG(info.st_mode) && access(file.c_str(), X_OK) == 0) {
                found.push_back(file);
                break;
            }
            if (colon == std::string::npos) break;
            at = colon + 1;
        }
    }
    return found;
}

// The ping as a file in memory, made once and kept open: a player started by
// this program finds it under /proc/self/fd
static int pingFile() {
    static const int kept = [] {
        const int file = memfd_create("bedrock-ping", 0);
        if (file < 0) return -1;
        const std::vector<unsigned char>& bytes = wav();
        size_t done = 0;
        while (done < bytes.size()) {
            const ssize_t wrote = write(file, bytes.data() + done, bytes.size() - done);
            if (wrote <= 0) {
                close(file);
                return -1;
            }
            done += (size_t)wrote;
        }
        return file;
    }();
    return kept;
}

int runPlayer(const std::string& program, const std::vector<std::string>& environment) {
    const int file = pingFile();
    if (file < 0) return -1;
    const std::string name = "/proc/self/fd/" + std::to_string(file);
    std::vector<char*> args{const_cast<char*>(program.c_str()), const_cast<char*>(name.c_str()), nullptr};
    std::vector<char*> surroundings;
    for (const std::string& entry : environment) surroundings.push_back(const_cast<char*>(entry.c_str()));
    surroundings.push_back(nullptr);
    // nothing of this program's terminal: what a player says goes nowhere
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addopen(&actions, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&actions, 1, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&actions, 2, "/dev/null", O_WRONLY, 0);
    pid_t child = 0;
    const int failed = posix_spawn(&child, program.c_str(), &actions, nullptr, args.data(), surroundings.data());
    posix_spawn_file_actions_destroy(&actions);
    if (failed != 0) return -1;
    int status = 0;
    while (waitpid(child, &status, 0) < 0) {
        if (errno != EINTR) return -1;
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

bool play() {
    const char* path = std::getenv("PATH");
    static const std::vector<std::string> players = findPlayers(path && *path ? path : "/usr/local/bin:/usr/bin:/bin");
    if (players.empty()) return false;
    if (g_sounding.exchange(true)) return true;
    std::vector<std::string> own;
    for (char** entry = environ; entry && *entry; entry++) own.push_back(*entry);
    std::thread([environment = playerEnvironment(own)] {
        // the first that plays it: one that cannot reach its sound server ends at once
        for (const std::string& program : players) {
            if (runPlayer(program, environment) == 0) break;
        }
        g_sounding = false;
    }).detach();
    return true;
}

#endif

}  // namespace SCMiner::TargetPing
