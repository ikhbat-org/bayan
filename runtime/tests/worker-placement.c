/* Placement (spec 027 T209, plan P2): byn_worker_place picks the worker of the innermost set with the fewest resident
 * fibers (running, ready or parked, plus those placed and not yet created), ties to the lowest index. Worker 0 holds
 * the driver fiber, so the first I/O placement goes to worker 1; fibers that park keep counting; fibers that end stop
 * counting; the compute pool is placed on separately. A worker starts only when a fiber is placed on it.
 * POSIX only (no worker threads beyond 0 on Windows yet). Prints the traces, then "ok", else one line per failed check. */
#include "bayan-rt.h"
#include <stdio.h>
#include <string.h>

static int failed;
static char trace[512];
static size_t tlen;

static void fail(const char* what) {
    printf("FAIL %s\n", what);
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

static int64_t parking;

/* Counts itself, then parks: a wake posted after the count is drained only once it parked (same thread). */
static void parker(void* p) {
    (void)p;
    __atomic_add_fetch(&parking, 1, __ATOMIC_SEQ_CST);
    byn_sched_await_post();
}

typedef struct placed {
    byn_worker* w;
    uint64_t id;
} placed;

static placed fibers[32];
static int nfibers;

/* Places one parking fiber and notes the worker's index. */
static byn_worker* place(bool compute) {
    byn_worker* w = byn_worker_place(compute);
    char at[8];
    snprintf(at, sizeof at, "%lld", (long long)byn_worker_index(w));
    note(at);
    fibers[nfibers++] = (placed){w, byn_worker_spawn(w, parker, NULL)};
    return w;
}

static int64_t total_resident(void) {
    int64_t n = 0;
    for (int i = 1; i < 4; i++) n += byn_worker_resident(byn_worker_io(i));
    for (int i = 0; i < 3; i++) n += byn_worker_resident(byn_worker_compute(i));
    return n;
}

/* Wakes every placed fiber on w (or all, for NULL) and waits until they ended. */
static void release(byn_worker* w, int64_t left) {
    for (int i = 0; i < 5000 && __atomic_load_n(&parking, __ATOMIC_SEQ_CST) < nfibers; i++) byn_sched_sleep(1000000);
    for (int i = 0; i < nfibers; i++)
        if (!w || fibers[i].w == w) byn_sched_post(fibers[i].w, fibers[i].id);
    for (int i = 0; i < 5000 && total_resident() > left; i++) byn_sched_sleep(1000000);
    if (total_resident() != left) fail("released fibers did not end");
}

static void driver(void* p) {
    (void)p;
    note(byn_worker_started(byn_worker_io(1)) ? "started-early" : "none-started");
    for (int i = 0; i < 8; i++) place(false);
    flush("io");
    /* Ending fibers stop counting: worker 2's two end, so it is the least loaded. */
    release(byn_worker_io(2), 4);
    for (int i = 0; i < 3; i++) place(false);
    flush("io after worker 2 emptied");
    for (int i = 0; i < 6; i++) place(true);
    flush("compute");
    char counts[96];
    snprintf(counts, sizeof counts, "resident io %lld %lld %lld %lld compute %lld %lld %lld",
             (long long)byn_worker_resident(byn_worker_io(0)), (long long)byn_worker_resident(byn_worker_io(1)),
             (long long)byn_worker_resident(byn_worker_io(2)), (long long)byn_worker_resident(byn_worker_io(3)),
             (long long)byn_worker_resident(byn_worker_compute(0)), (long long)byn_worker_resident(byn_worker_compute(1)),
             (long long)byn_worker_resident(byn_worker_compute(2)));
    printf("%s\n", counts);
    release(NULL, 0);
}

int main(void) {
    byn_worker_start(4, 3, 64);
    byn_sched_spawn(driver, NULL);
    byn_sched_run();
    byn_worker_stop();
    if (byn_worker_threads() != 0) fail("threads left after the stop");
    if (!failed) printf("ok\n");
    return failed;
}
