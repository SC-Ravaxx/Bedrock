// A wall clock that starts at FAKE_EPOCH and runs at a hundredth of the pace,
// so two shot runs show the same times whenever they run (LD_PRELOAD)
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdlib.h>
#include <sys/time.h>
#include <time.h>

static int (*real_clock_gettime)(clockid_t, struct timespec*);
static long long fake_epoch;
static struct timespec started;

static void init(void) {
    if (real_clock_gettime) return;
    real_clock_gettime = (int (*)(clockid_t, struct timespec*))dlsym(RTLD_NEXT, "clock_gettime");
    const char* e = getenv("FAKE_EPOCH");
    fake_epoch = e ? atoll(e) : 1793260810LL;
    real_clock_gettime(CLOCK_MONOTONIC, &started);
}

int clock_gettime(clockid_t id, struct timespec* ts) {
    init();
    if (id == CLOCK_REALTIME || id == CLOCK_REALTIME_COARSE) {
        struct timespec m;
        real_clock_gettime(CLOCK_MONOTONIC, &m);
        long long ns = (long long)(m.tv_sec - started.tv_sec) * 1000000000LL + (m.tv_nsec - started.tv_nsec);
        ns /= 100;
        ts->tv_sec = (time_t)(fake_epoch + ns / 1000000000LL);
        ts->tv_nsec = (long)(ns % 1000000000LL);
        return 0;
    }
    return real_clock_gettime(id, ts);
}

time_t time(time_t* t) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    if (t) *t = ts.tv_sec;
    return ts.tv_sec;
}

int gettimeofday(struct timeval* restrict tv, void* restrict tz) {
    (void)tz;
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    if (tv) {
        tv->tv_sec = ts.tv_sec;
        tv->tv_usec = ts.tv_nsec / 1000;
    }
    return 0;
}
