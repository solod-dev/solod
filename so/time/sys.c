// The system clock: hosted definitions of the so_time_* hooks for POSIX and
// Windows, and weak defaults for a freestanding target.

#include "so/time/time.h"

#if __STDC_HOSTED__ && defined(_WIN32)

#include <windows.h>

void so_time_wall(int64_t* sec, int32_t* nsec) {
    // FILETIME counts 100-nanosecond intervals since January 1, 1601.
    FILETIME ft;
    GetSystemTimePreciseAsFileTime(&ft);
    uint64_t ticks = ((uint64_t)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
    const uint64_t unix_epoch = UINT64_C(116444736000000000);  // 1970 in ticks
    int64_t t = (int64_t)(ticks - unix_epoch);
    *sec = t / 10000000;
    *nsec = (int32_t)(t % 10000000 * 100);
    if (*nsec < 0) {
        *nsec += 1000000000;
        (*sec)--;
    }
}

int64_t so_time_mono(void) {
    LARGE_INTEGER count, freq;
    QueryPerformanceCounter(&count);
    QueryPerformanceFrequency(&freq);
    // Split the conversion to avoid overflowing count * 1e9.
    int64_t c = count.QuadPart, f = freq.QuadPart;
    return c / f * 1000000000 + c % f * 1000000000 / f + 1;  // never 0
}

void so_time_sleep(int64_t ns) {
    // Sleep takes whole milliseconds; round up to sleep at least ns.
    int64_t ms = (ns + 999999) / 1000000;
    while (ms > 0) {
        DWORD chunk = ms > 0x7FFFFFFF ? 0x7FFFFFFF : (DWORD)ms;
        Sleep(chunk);
        ms -= chunk;
    }
}

#elif __STDC_HOSTED__

#include <errno.h>
#include <time.h>

void so_time_wall(int64_t* sec, int32_t* nsec) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    *sec = ts.tv_sec;
    *nsec = (int32_t)ts.tv_nsec;
}

int64_t so_time_mono(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000 + ts.tv_nsec + 1;  // never 0
}

void so_time_sleep(int64_t ns) {
    struct timespec req = {
        .tv_sec = (time_t)(ns / 1000000000),
        .tv_nsec = (long)(ns % 1000000000),
    };
    struct timespec rem;
    // Restart after a signal, so that the full duration elapses.
    while (nanosleep(&req, &rem) != 0 && errno == EINTR) {
        req = rem;
    }
}

#else  // !__STDC_HOSTED__

// A freestanding target overrides these definitions to provide a clock.

__attribute__((weak)) void so_time_wall(int64_t* sec, int32_t* nsec) {
    (void)sec;
    (void)nsec;
    so_panic("time: no wall clock (define so_time_wall)");
}

__attribute__((weak)) int64_t so_time_mono(void) {
    return 0;
}

__attribute__((weak)) void so_time_sleep(int64_t ns) {
    (void)ns;
    so_panic("time: no sleep (define so_time_sleep)");
}

#endif
