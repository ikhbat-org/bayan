// Law=L055: Monotonicity of `Uptime`
/* byn_uptime_now against the platform clock it reads: one reading lies between two direct reads of that clock, 10 000
 * consecutive readings never decrease, and on macOS the split timebase scale (the expression in bayan-rt.c, repeated
 * here) equals a 128-bit reference for a 125/3 timebase. Prints "ok", else one line per failed check. */
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L /* clock_gettime under -std=c11 */
#endif
#include "bayan-rt.h"
#include <stdio.h>
#if defined(_WIN32)
#include <windows.h>
#elif defined(__APPLE__)
#include <mach/mach_time.h>
#else
#include <time.h>
#endif

static int failed;

#if defined(__linux__)
static int64_t platform_now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_BOOTTIME, &ts);
    return (int64_t)ts.tv_sec * 1000000000 + ts.tv_nsec;
}
#elif defined(__APPLE__)
/* The scale of bayan-rt.c's byn_uptime_now. */
static uint64_t scale(uint64_t t, uint32_t numer, uint32_t denom) {
    return t / denom * numer + t % denom * numer / denom;
}

static int64_t platform_now(void) {
    mach_timebase_info_data_t tb;
    mach_timebase_info(&tb);
    return (int64_t)((unsigned __int128)mach_continuous_time() * tb.numer / tb.denom);
}
#elif defined(_WIN32)
static int64_t platform_now(void) {
    typedef VOID WINAPI interrupt_time_fn(PULONGLONG t);
    HMODULE realtime = LoadLibraryExW(L"api-ms-win-core-realtime-l1-1-1.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    interrupt_time_fn* query = realtime ? (interrupt_time_fn*)(void (*)(void))GetProcAddress(realtime, "QueryInterruptTimePrecise") : NULL;
    if (!query) {
        printf("no QueryInterruptTimePrecise\n");
        failed = 1;
        return 0;
    }
    ULONGLONG t;
    query(&t);
    return (int64_t)t * 100;
}
#endif

int main(void) {
    int64_t before = platform_now();
    int64_t reading = byn_uptime_now();
    int64_t after = platform_now();
    if (!(before <= reading && reading <= after)) {
        printf("bracket: before %lld reading %lld after %lld\n", (long long)before, (long long)reading, (long long)after);
        failed = 1;
    }

    int64_t last = byn_uptime_now();
    for (int i = 0; i < 10000; i++) {
        int64_t now = byn_uptime_now();
        if (now < last) {
            printf("monotonic: reading %d went from %lld to %lld\n", i, (long long)last, (long long)now);
            failed = 1;
            break;
        }
        last = now;
    }

#if defined(__APPLE__)
    const uint64_t top = (uint64_t)INT64_MAX / 125;
    const uint64_t ticks[] = {0, 1, 2, 3, 4, 5, 24, 1000000, 123456789012345, top - 3, top - 2, top - 1, top};
    for (size_t i = 0; i < sizeof ticks / sizeof ticks[0]; i++) {
        uint64_t got = scale(ticks[i], 125, 3);
        uint64_t want = (uint64_t)((unsigned __int128)ticks[i] * 125 / 3);
        if (got != want) {
            printf("scale: %llu ticks gave %llu, want %llu\n", (unsigned long long)ticks[i], (unsigned long long)got,
                   (unsigned long long)want);
            failed = 1;
        }
    }
#endif

    if (!failed) printf("ok\n");
    return 0;
}
