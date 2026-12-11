/* L062: Live children never exceed the limit (spec 027 R4). Seeded random spawn and finish sequences on a fake clock
 * under `limit: n` for n = 1, 2, 3, 5 and 8. The owner spawns bare children and tasks it may join, sleeping or yielding
 * between spawns. Children sleep, yield, and sometimes fail, which cancels the scope; some open a nested scope with its
 * own limit, whose children do not count toward the outer one. A child counts as alive from the moment
 * byn_scope_spawn returns 0 until its body returns, an independent count kept beside the runtime's `live`. Both are
 * checked against n at every spawn entry, when each spawn returns, and when each child starts. Prints one count line
 * per n on stderr, then "ok", else the failing seed, n and count. */
#include "bayan-rt.h"
#include <stdio.h>
#include <stdlib.h>

#define MS 1000000
#define SEEDS 300
#define FAIL_CODE 9101u

static const int64_t limits[] = {1, 2, 3, 5, 8};
#define NLIMITS (sizeof limits / sizeof limits[0])

static int failed;
static long violations; /* printed: the first 5, then the total */
static uint64_t rng;
static unsigned seed;
static int64_t fake_now;
static long checks[NLIMITS], spawns[NLIMITS], peaks_hit[NLIMITS];

static int64_t fake_clock(void) { return fake_now; }
static void fake_wait(int64_t until) {
    if (until > fake_now) fake_now = until;
}

static uint32_t rnd(uint32_t n) {
    rng ^= rng << 13;
    rng ^= rng >> 7;
    rng ^= rng << 17;
    return (uint32_t)(rng % n);
}

typedef struct tracker {
    byn_scope s;
    int64_t n;
    int li; /* index into limits, or -1 for a nested scope */
    int depth;
    int64_t alive; /* spawned and not yet returned from its body */
    int64_t peak;
} tracker;

static void check(tracker* t, const char* where) {
    if (t->li >= 0) checks[t->li]++;
    if (t->alive > t->peak) t->peak = t->alive;
    if (t->alive > t->n || t->s.live > t->n) {
        if (++violations <= 5)
            printf("L062 violated: seed %u, limit %lld, depth %d, %s: alive %lld, live %lld\n", seed,
                   (long long)t->n, t->depth, where, (long long)t->alive, (long long)t->s.live);
        failed = 1;
    }
}

static void run_scope(tracker* t);

static uint32_t child_body(void* p, void** payload) {
    tracker* t = p;
    *payload = NULL;
    check(t, "child start");
    uint32_t st = 0;
    int steps = 1 + (int)rnd(3);
    for (int i = 0; i < steps && st == 0; i++) {
        if (t->depth < 2 && rnd(8) == 0) {
            tracker inner = {.n = 1 + (int64_t)rnd(3), .li = -1, .depth = t->depth + 1};
            run_scope(&inner);
        } else if (rnd(4) == 0) {
            st = byn_sched_yield();
        } else {
            st = byn_sched_sleep((int64_t)rnd(20) * MS);
        }
    }
    if (st == 0 && rnd(60) == 0) st = FAIL_CODE;
    t->alive--;
    return st;
}

static void run_scope(tracker* t) {
    byn_scope_open(&t->s, t->n);
    byn_task* tasks = NULL;
    int count = (int)(t->n * 3) + (int)rnd(12);
    bool early = false;
    for (int i = 0; i < count && !early; i++) {
        check(t, "spawn entry");
        uint32_t st;
        if (rnd(3) == 0) {
            byn_task* task = malloc(sizeof *task);
            if (!task) abort();
            st = byn_scope_spawn_task(&t->s, task, child_body, t, rnd(2) == 0, &tasks);
            if (st != 0) free(task);
            else if (rnd(2) == 0 && byn_task_join(task) == BYN_STATUS_CANCELED) early = true;
            else byn_task_release(task);
        } else {
            st = byn_scope_spawn(&t->s, child_body, t);
        }
        if (st == 0) {
            t->alive++;
            if (t->li >= 0) spawns[t->li]++;
        } else {
            early = true;
        }
        check(t, "spawn return");
        if (!early && rnd(3) == 0) {
            uint32_t w = rnd(2) ? byn_sched_yield() : byn_sched_sleep((int64_t)rnd(10) * MS);
            early = w == BYN_STATUS_CANCELED;
        }
    }
    byn_scope_exit(&t->s, early);
    byn_task_free_all(&tasks);
    if (t->li >= 0 && t->peak == t->n) peaks_hit[t->li]++;
}

static void top(void* p) {
    tracker* t = p;
    run_scope(t);
}

int main(void) {
    byn_sched_set_clock(fake_clock, fake_wait);
    for (size_t li = 0; li < NLIMITS; li++) {
        for (seed = 1; seed <= SEEDS; seed++) {
            rng = 0xD1B54A32D192ED03ull ^ ((uint64_t)seed * 0x9E3779B97F4A7C15ull) ^ (uint64_t)limits[li];
            fake_now = 0;
            tracker t = {.n = limits[li], .li = (int)li};
            byn_sched_spawn(top, &t);
            byn_sched_run();
        }
        fprintf(stderr, "L062 limit %lld: %ld spawns, %ld checks, peak reached in %ld of %d runs\n",
                (long long)limits[li], spawns[li], checks[li], peaks_hit[li], SEEDS);
        if (spawns[li] == 0 || peaks_hit[li] == 0) {
            printf("L062 limit %lld never filled its cap\n", (long long)limits[li]);
            failed = 1;
        }
    }
    byn_sched_set_clock(NULL, NULL);
    if (violations) printf("L062 violated %ld times\n", violations);
    if (!failed) printf("ok\n");
    return failed;
}
