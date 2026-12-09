/* Shields (spec 027 T76, R7), on a fake clock: (a) a `defer` shield entered with a cancel pending holds it: the body's
 * 200 ms sleep completes, and the exit hands the cancel on; (b) a cancel arriving 100 ms into a `defer` shield's
 * 300 ms sleep gets the full grace: the sleep completes at 300, and a 5050 ms sleep completes too, since the grace
 * counts from the cancel (100 + 5000), not from the shield's entry; (c) a `defer` shield whose 5 s grace runs out with
 * its 10 s sleep: the sleep wakes canceled at 5000, the exit passes the cancel on, and the next `defer` shield gets its
 * own grace (its 1 s sleep completes at 6000); (d) a `defer` shield with no cancel arms nothing: a 10 s sleep
 * completes; (e) an explicit 1 s shield with a cancel at 50 over a 200 ms sleep finishes it, then the exit passes the
 * cancel on; (f) an explicit 1 s shield with no cancel over a 2 s sleep is canceled at 1000 and fails with the
 * deadline code; (g) a nested 1 s shield with 100 ms left on the outer ends at the outer's limit: the inner exit
 * passes the cancel on, the outer fails with the deadline code; (h) a zero explicit shield cancels at once; (i) a
 * scope opened inside a shield: a cancel of the enclosing scope waits for the shield, then reaches the inner child;
 * owner Q4, each shield frame keeps its own budget: (j) an explicit 2 s shield over a 10 s sleep with a cancel at 10:
 * the sleep unwinds at its limit, and the `defer` shield that runs in that unwind gets its own grace (its 3 s sleep
 * completes); (k) a `defer` shield entered at 100 inside an explicit 2 s shield that already holds the cancel arms its
 * own grace: its 3 s sleep outlives the explicit limit and completes; (l) an inner explicit 1 s shield entered at 100
 * inside an explicit 5 s shield that holds a cancel from 10: its 3 s sleep unwinds at 1100 and its exit passes the
 * cancel on, though the outer shield holds it still, so the code after the inner shield is not reached.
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

static int64_t fake_now;
static int64_t fake_clock(void) { return fake_now; }
static void fake_wait(int64_t until) {
    if (until > fake_now) fake_now = until;
}

static void note_at(const char* what) {
    char at[64];
    snprintf(at, sizeof at, "%s@%lld", what, (long long)(fake_now / 1000000));
    note(at);
}

static void note_status(const char* what, uint32_t st) {
    char at[64];
    if (st == BYN_STATUS_CANCELED) snprintf(at, sizeof at, "%s:canceled", what);
    else snprintf(at, sizeof at, "%s:%u", what, st);
    note_at(at);
}

#define MS 1000000
#define GRACE (5000 * (int64_t)MS)
#define DEADLINE 7

static void sleep_noted(const char* what, int64_t ms) {
    uint32_t st = byn_sched_sleep(ms * MS);
    note_status(what, st);
}

/* Fails at once, so its scope cancels the owner. */
static uint32_t failer(void* arg, void** payload) {
    (void)payload;
    byn_sched_sleep((int64_t)(intptr_t)arg * MS);
    return 42;
}

/* (a) and (c): the owner is canceled by a failing child, then runs its `defer` shields during the unwind. */
static void pending_main(void* p) {
    int64_t body = (int64_t)(intptr_t)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_spawn(&s, failer, (void*)(intptr_t)10);
    if (byn_sched_sleep(1000 * MS) == BYN_STATUS_CANCELED) note_at("owner-canceled");
    byn_shield d1;
    byn_shield_enter(&d1, GRACE, true);
    sleep_noted("defer1-sleep", body);
    note_status("defer1-exit", byn_shield_exit(&d1, 0));
    if (body > 5000) {
        byn_shield d2;
        byn_shield_enter(&d2, GRACE, true);
        sleep_noted("defer2-sleep", 1000);
        note_status("defer2-exit", byn_shield_exit(&d2, 0));
    }
    note_status("scope-exit", byn_scope_exit(&s, true));
}

/* (b): the `defer` shield starts with no cancel; the child fails 100 ms into its sleep of arg ms. */
static void mid_main(void* p) {
    int64_t body = (int64_t)(intptr_t)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_spawn(&s, failer, (void*)(intptr_t)100);
    byn_shield d;
    byn_shield_enter(&d, GRACE, true);
    sleep_noted("defer-sleep", body);
    note_status("defer-exit", byn_shield_exit(&d, 0));
    note_status("scope-exit", byn_scope_exit(&s, true));
}

/* (d) */
static void quiet_main(void* p) {
    (void)p;
    byn_shield d;
    byn_shield_enter(&d, GRACE, true);
    sleep_noted("defer-sleep", 10000);
    note_status("defer-exit", byn_shield_exit(&d, 0));
}

/* (e) and (f): an explicit 1 s shield over a sleep of arg ms; the child fails at 50 when cancel is set. */
static void explicit_main(void* p) {
    int64_t body = (int64_t)(intptr_t)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    if (body < 1000) byn_scope_spawn(&s, failer, (void*)(intptr_t)50);
    byn_shield sh;
    byn_shield_enter(&sh, 1000 * MS, false);
    sleep_noted("shield-sleep", body);
    note_status("shield-exit", byn_shield_exit(&sh, DEADLINE));
    note_status("scope-exit", byn_scope_exit(&s, false));
}

/* (g) */
static void nested_main(void* p) {
    (void)p;
    byn_shield outer;
    byn_shield_enter(&outer, 100 * MS, false);
    byn_sched_sleep(0);
    byn_shield inner;
    byn_shield_enter(&inner, 1000 * MS, false);
    sleep_noted("inner-sleep", 2000);
    note_status("inner-exit", byn_shield_exit(&inner, DEADLINE + 1));
    note_status("outer-exit", byn_shield_exit(&outer, DEADLINE));
}

/* (h) */
static void zero_main(void* p) {
    (void)p;
    byn_shield sh;
    byn_shield_enter(&sh, 0, false);
    sleep_noted("shield-sleep", 10);
    note_status("shield-exit", byn_shield_exit(&sh, DEADLINE));
}

/* (i): the owner's scope is canceled at 10 while it waits, in a shield, on an inner scope whose child sleeps 50. */
static uint32_t inner_child(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    uint32_t st = byn_sched_sleep(50 * MS);
    note_status("inner-child", st);
    if (st == 0) st = byn_sched_sleep(1000 * MS);
    note_status("inner-child-again", st);
    return st;
}

static void inside_main(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_spawn(&s, failer, (void*)(intptr_t)10);
    byn_shield sh;
    byn_shield_enter(&sh, 1000 * MS, false);
    byn_scope in;
    byn_scope_open(&in, 0);
    byn_scope_spawn(&in, inner_child, NULL);
    if (byn_sched_sleep(60 * MS) != 0) fail("a held cancel reached the shielded owner");
    note_status("shield-exit", byn_shield_exit(&sh, DEADLINE));
    note_status("inner-scope-exit", byn_scope_exit(&in, true));
    note_status("scope-exit", byn_scope_exit(&s, true));
}

/* (j) and (k): an explicit 2 s shield, a cancel at 10; the `defer` shield runs in the unwind (j) or at 100 (k). */
static void own_budget_main(void* p) {
    bool early = p != NULL;
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_spawn(&s, failer, (void*)(intptr_t)10);
    byn_shield sh;
    byn_shield_enter(&sh, 2000 * MS, false);
    if (early) sleep_noted("shield-sleep", 100);
    else sleep_noted("shield-sleep", 10000);
    byn_shield d;
    byn_shield_enter(&d, GRACE, true);
    sleep_noted("defer-sleep", 3000);
    note_status("defer-exit", byn_shield_exit(&d, 0));
    note_status("shield-exit", byn_shield_exit(&sh, DEADLINE));
    note_status("scope-exit", byn_scope_exit(&s, true));
}

/* (l) */
static void inner_expires_main(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_spawn(&s, failer, (void*)(intptr_t)10);
    byn_shield outer;
    byn_shield_enter(&outer, 5000 * (int64_t)MS, false);
    sleep_noted("outer-sleep", 100);
    byn_shield inner;
    byn_shield_enter(&inner, 1000 * MS, false);
    sleep_noted("inner-sleep", 3000);
    uint32_t st = byn_shield_exit(&inner, DEADLINE + 1);
    note_status("inner-exit", st);
    if (st == 0) sleep_noted("after-inner", 100);
    note_status("outer-exit", byn_shield_exit(&outer, DEADLINE));
    note_status("scope-exit", byn_scope_exit(&s, true));
}

static void run(const char* label, byn_fiber_fn* fn, void* arg) {
    fake_now = 0;
    byn_sched_spawn(fn, arg);
    byn_sched_run();
    flush(label);
}

int main(void) {
    byn_sched_set_clock(fake_clock, fake_wait);
    run("pending", pending_main, (void*)(intptr_t)200);
    run("mid-cancel", mid_main, (void*)(intptr_t)300);
    run("mid-late", mid_main, (void*)(intptr_t)5050);
    run("grace-expires", pending_main, (void*)(intptr_t)10000);
    run("no-cancel", quiet_main, NULL);
    run("explicit-cancel", explicit_main, (void*)(intptr_t)200);
    run("explicit-timeout", explicit_main, (void*)(intptr_t)2000);
    run("nested", nested_main, NULL);
    run("zero", zero_main, NULL);
    run("scope-inside", inside_main, NULL);
    run("own-grace-unwind", own_budget_main, NULL);
    run("own-grace-held", own_budget_main, (void*)1);
    run("nested-inner-expires", inner_expires_main, NULL);
    byn_shield outside;
    byn_shield_enter(&outside, 0, false);
    if (byn_shield_exit(&outside, DEADLINE) != 0) fail("a shield outside a fiber did something");
    if (!failed) printf("ok\n");
    return failed;
}
