/* BAYAN_SCHED_SEED (spec 027, the interleaving fuzz): six fibers append their id around three yields each. Unset or
 * empty, the order is FIFO; one seed run twice gives one order; of seeds 1..5 at least two orders differ. Under
 * Io.Simulated with a seed, sleepers still wake in wake-time order. Prints the FIFO trace and the simulated wake
 * order, then "ok", else one line per failed check. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L /* setenv, unsetenv under -std=c11 on glibc */
#endif
#include "bayan-rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failed;
static char trace[256];
static size_t tlen;

static void fail(const char* what) {
    printf("%s\n", what);
    failed = 1;
}

static void seed_set(const char* v) {
#ifdef _WIN32
    _putenv_s("BAYAN_SCHED_SEED", v ? v : "");
#else
    if (v) setenv("BAYAN_SCHED_SEED", v, 1);
    else unsetenv("BAYAN_SCHED_SEED");
#endif
}

static void worker(void* p) {
    char id = (char)(intptr_t)p;
    for (int i = 0; i < 3; i++) {
        if (tlen + 1 < sizeof trace) trace[tlen++] = id;
        byn_sched_yield();
    }
}

/* The trace of one run of six workers under `seed` (NULL for unset) into `out`. */
static void run(const char* seed, char* out, size_t cap) {
    seed_set(seed);
    tlen = 0;
    for (int i = 0; i < 6; i++) byn_sched_spawn(worker, (void*)(intptr_t)('0' + i));
    byn_sched_run();
    trace[tlen] = 0;
    snprintf(out, cap, "%s", trace);
}

typedef struct sleeper {
    const char* name;
    int64_t ms;
} sleeper;

static void sleep_then_note(void* p) {
    sleeper* s = p;
    byn_sched_sleep(s->ms * 1000000);
    tlen += (size_t)snprintf(trace + tlen, sizeof trace - tlen, " %s", s->name);
}

int main(void) {
    const char* fifo = "012345012345012345";
    char unset[64], empty[64], a[64], b[64], seeds[5][64];
    run(NULL, unset, sizeof unset);
    run("", empty, sizeof empty);
    printf("fifo %s\n", unset);
    if (strcmp(unset, fifo) != 0) fail("unset seed is not FIFO");
    if (strcmp(empty, fifo) != 0) fail("empty seed is not FIFO");

    run("42", a, sizeof a);
    run("42", b, sizeof b);
    if (strcmp(a, b) != 0) fail("seed 42 twice gave two orders");

    int distinct = 0;
    for (int i = 0; i < 5; i++) {
        char v[8];
        snprintf(v, sizeof v, "%d", i + 1);
        run(v, seeds[i], sizeof seeds[i]);
        bool seen = false;
        for (int j = 0; j < i; j++)
            if (strcmp(seeds[i], seeds[j]) == 0) seen = true;
        if (!seen) distinct++;
    }
    if (distinct < 2) fail("seeds 1..5 gave one order");

    static sleeper s[] = {{"s30", 30}, {"s10", 10}, {"s20", 20}, {"e1", 15}, {"e2", 15}};
    seed_set("3");
    tlen = 0;
    trace[0] = 0;
    for (size_t i = 0; i < sizeof s / sizeof s[0]; i++) byn_sched_spawn(sleep_then_note, &s[i]);
    byn_sched_run_io(BYN_IO_SIMULATED);
    /* e1 and e2 wake at the same virtual moment: either order is right. */
    if (strcmp(trace, " s10 e1 e2 s20 s30") != 0 && strcmp(trace, " s10 e2 e1 s20 s30") != 0) fail(trace);
    else printf("simulated in wake-time order\n");
    seed_set(NULL);

    if (!failed) printf("ok\n");
    return failed;
}
