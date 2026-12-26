/* byn_sched_* (spec 027 T26): two yield loops interleave strictly; sleepers on a fake clock wake in wake-time order,
 * equal wake times in the order their sleeps began, with no real sleeping; a 10 ms sleep on the real clock returns no
 * earlier; byn_context and byn_panic_handlers set in one fiber are not seen in another and are intact when it
 * resumes, and the thread's own values are back after the run; 20 live fibers finishing leave 16 cached stacks.
 * Prints the traces, then "ok", else one line per failed check. */
#include "bayan-rt.h"
#include <stdio.h>
#include <string.h>

static int failed;
static char trace[512];
static size_t tlen;

static void fail(const char* what) {
    printf("%s\n", what);
    failed = 1;
}

static void note(const char* s) {
    tlen += (size_t)snprintf(trace + tlen, sizeof trace - tlen, " %s", s);
}

static void flush(const char* label) {
    printf("%s%s\n", label, trace);
    tlen = 0;
    trace[0] = 0;
}

/* ── Yield loops ── */

static void yielder(void* p) {
    const char* name = p;
    for (int i = 0; i < 4; i++) {
        char at[16];
        snprintf(at, sizeof at, "%s%d", name, i);
        note(at);
        byn_sched_yield();
    }
}

/* ── Sleepers on a fake clock ── */

static int64_t fake_now;
static int64_t fake_clock(void) { return fake_now; }
static void fake_wait(int64_t until) {
    if (until > fake_now) fake_now = until;
}

typedef struct sleeper {
    const char* name;
    int64_t ms;
} sleeper;

static void sleep_then_note(void* p) {
    sleeper* s = p;
    byn_sched_sleep(s->ms * 1000000);
    char at[32];
    snprintf(at, sizeof at, "%s@%lld", s->name, (long long)(fake_now / 1000000));
    note(at);
}

/* ── Real clock ── */

static int64_t real_elapsed;

static void real_sleeper(void* p) {
    (void)p;
    int64_t start = byn_io_monotonic_nanos();
    byn_sched_sleep(10000000);
    real_elapsed = byn_io_monotonic_nanos() - start;
}

/* ── Per-fiber items ── */

static byn_alloc fiber_a_alloc;
static byn_panic_handler fiber_b_handler;
static byn_alloc* outer_context;

static void fiber_a(void* p) {
    (void)p;
    byn_context = &fiber_a_alloc;
    byn_sched_yield();
    if (byn_context != &fiber_a_alloc) fail("fiber A lost its byn_context");
    if (byn_panic_handlers) fail("fiber A sees fiber B's handler");
}

static void fiber_b(void* p) {
    (void)p;
    if (byn_context != outer_context) fail("fiber B sees fiber A's byn_context");
    byn_panic_handlers = &fiber_b_handler;
    byn_sched_yield();
    if (byn_panic_handlers != &fiber_b_handler) fail("fiber B lost its handler");
    byn_panic_handlers = NULL;
}

/* ── Stack cache ── */

static void yield_once(void* p) {
    (void)p;
    byn_sched_yield();
}

/* Real time the fake clock run may take. A real sleep to s30 takes 30 ms. Under TSan, creating the fibers alone takes
 * 6 to 9 ms. */
#if defined(__SANITIZE_THREAD__)
#define FAKE_RUN_NS 25000000
#elif defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define FAKE_RUN_NS 25000000
#endif
#endif
#ifndef FAKE_RUN_NS
#define FAKE_RUN_NS 5000000
#endif

int main(void) {
    byn_sched_spawn(yielder, "a");
    byn_sched_spawn(yielder, "b");
    byn_sched_run();
    flush("yield");

    static sleeper s[] = {{"s30", 30}, {"s10", 10}, {"s20", 20}, {"e1", 15}, {"e2", 15}, {"e3", 15}, {"e4", 15},
                          {"e5", 15}, {"e6", 15}};
    fake_now = 0;
    byn_sched_set_clock(fake_clock, fake_wait);
    int64_t real_start = byn_io_monotonic_nanos();
    for (size_t i = 0; i < sizeof s / sizeof s[0]; i++) byn_sched_spawn(sleep_then_note, &s[i]);
    byn_sched_run();
    if (byn_io_monotonic_nanos() - real_start >= FAKE_RUN_NS) fail("the fake clock run slept for real");
    flush("sleep");
    byn_sched_set_clock(NULL, NULL);

    byn_sched_spawn(real_sleeper, NULL);
    byn_sched_run();
    if (real_elapsed < 10000000) fail("a 10 ms sleep returned early");

    outer_context = byn_context;
    byn_sched_spawn(fiber_a, NULL);
    byn_sched_spawn(fiber_b, NULL);
    byn_sched_run();
    if (byn_context != outer_context) fail("the thread's byn_context changed");
    if (byn_panic_handlers) fail("the thread sees a fiber's handler");

    for (int i = 0; i < 20; i++) byn_sched_spawn(yield_once, NULL);
    byn_sched_run();
    printf("cache after 20 finished %d\n", byn_fiber_cache_count());

    if (!failed) printf("ok\n");
    return failed;
}
