#include "ProcessCpu.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <sys/resource.h>
#include <sys/time.h>
#endif

namespace SCMiner {

double processCpuMs() {
#ifdef _WIN32
    FILETIME created, exited, kernel, user;
    if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) return 0;
    // in steps of 100 ns
    auto ms = [](const FILETIME& f) {
        return (static_cast<double>(f.dwHighDateTime) * 4294967296.0 + static_cast<double>(f.dwLowDateTime)) / 10000.0;
    };
    return ms(kernel) + ms(user);
#else
    rusage use{};
    if (getrusage(RUSAGE_SELF, &use) != 0) return 0;
    auto ms = [](const timeval& t) {
        return static_cast<double>(t.tv_sec) * 1000.0 + static_cast<double>(t.tv_usec) / 1000.0;
    };
    return ms(use.ru_utime) + ms(use.ru_stime);
#endif
}

}  // namespace SCMiner
