/* Scope deadlines and Fiber (spec 027 T70), on a fake clock unless noted: (a) `timeout: 50ms` around a child sleeping
 * 1 s cancels the child at 50 ms, its unwind (the `defer`) runs, and the exit fails with the deadline code; (b) a zero
 * timeout and a past `until:` cancel at once: the body's first suspend returns the cancel status; (c) given both, the
 * earlier deadline wins, in either order; (d) a child failure before the deadline wins and the deadline then does
 * nothing; (e) a child failing while it unwinds from the deadline does not replace it; (f) a scope left normally or
 * early before its deadline leaves no timer behind; (g) nested scopes: the outer deadline cancels the inner scope's
 * child, the inner exit passes the cancel on and the outer exit fails with the deadline; (h) Fiber.checkCanceled
 * without suspending; (i) on the real clock, `timeout: 20ms` around a 1 s sleep ends no earlier than 20 ms and before
 * 500 ms. Prints the traces, then "ok", else one line per failed check. */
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
    char at[48];
    snprintf(at, sizeof at, "%s@%lld", what, (long long)(fake_now / 1000000));
    note(at);
}

static void note_exit(uint32_t st) {
    char at[48];
    if (st == BYN_STATUS_CANCELED) snprintf(at, sizeof at, "exit:canceled");
    else snprintf(at, sizeof at, "exit:%u", st);
    note_at(at);
}

#define MS 1000000
#define DEADLINE 7 /* the stand-in for the program's DeadlineError.exceeded code */

/* Sleeps arg ms; on cancel notes it (the child's `defer`) and unwinds. */
static uint32_t sleeper(void* arg, void** payload) {
    (void)payload;
    if (byn_sched_sleep((int64_t)(intptr_t)arg * MS) == BYN_STATUS_CANCELED) {
        note_at("child-defer");
        return BYN_STATUS_CANCELED;
    }
    note_at("child-done");
    return 0;
}

/* ── (a) timeout ── */

static void timeout_main(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_timeout(&s, 50 * MS, DEADLINE);
    byn_scope_spawn(&s, sleeper, (void*)(intptr_t)1000);
    note_exit(byn_scope_exit(&s, false));
    if (byn_sched_yield() != 0) fail("the deadline's cancel outlived the exit");
}

/* ── (b) zero and past ── */

static void zero_main(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_timeout(&s, 0, DEADLINE);
    if (byn_sched_sleep(10 * MS) == BYN_STATUS_CANCELED) note_at("body-canceled");
    note_exit(byn_scope_exit(&s, true));
}

static void past_main(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_deadline(&s, fake_now - 5 * MS, DEADLINE);
    if (byn_sched_yield() == BYN_STATUS_CANCELED) note_at("body-canceled");
    note_exit(byn_scope_exit(&s, true));
}

/* ── (c) both ── */

static void both_main(void* p) {
    int first_until = (int)(intptr_t)p;
    int64_t start = fake_now;
    byn_scope s;
    byn_scope_open(&s, 0);
    if (first_until) {
        byn_scope_deadline(&s, start + 30 * MS, DEADLINE);
        byn_scope_timeout(&s, 100 * MS, DEADLINE);
    } else {
        byn_scope_timeout(&s, 100 * MS, DEADLINE);
        byn_scope_deadline(&s, start + 30 * MS, DEADLINE);
    }
    byn_scope_spawn(&s, sleeper, (void*)(intptr_t)1000);
    note_exit(byn_scope_exit(&s, false));
}

/* ── (d) failure first, (e) failure while unwinding ── */

static uint32_t failer(void* arg, void** payload) {
    (void)payload;
    byn_sched_sleep((int64_t)(intptr_t)arg * MS);
    note_at("child-fails");
    return 42;
}

/* Fails with 43 as it unwinds from a cancel. */
static uint32_t unwind_failer(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    if (byn_sched_sleep(1000 * MS) == BYN_STATUS_CANCELED) {
        note_at("child-fails-unwinding");
        return 43;
    }
    return 0;
}

static void failure_first_main(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_timeout(&s, 50 * MS, DEADLINE);
    byn_scope_spawn(&s, failer, (void*)(intptr_t)10);
    byn_scope_spawn(&s, sleeper, (void*)(intptr_t)1000);
    note_exit(byn_scope_exit(&s, false));
    if (byn_sched_sleep(100 * MS) != 0) fail("the disarmed deadline canceled the owner after a failure");
    note_at("after");
}

static void unwind_main(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_timeout(&s, 20 * MS, DEADLINE);
    byn_scope_spawn(&s, unwind_failer, NULL);
    note_exit(byn_scope_exit(&s, false));
}

/* ── (f) no timer left behind ── */

static void left_main(void* p) {
    int early = (int)(intptr_t)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_timeout(&s, 50 * MS, DEADLINE);
    byn_scope_spawn(&s, sleeper, (void*)(intptr_t)(early ? 1000 : 10));
    if (early) byn_sched_sleep(10 * MS);
    note_exit(byn_scope_exit(&s, early));
    if (byn_sched_sleep(100 * MS) != 0) fail("a deadline outlived its scope");
    note_at("after");
}

/* ── (g) nested ── */

static uint32_t inner_owner(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_timeout(&s, 100 * MS, DEADLINE + 1);
    byn_scope_spawn(&s, sleeper, (void*)(intptr_t)1000);
    uint32_t st = byn_scope_exit(&s, false);
    note_at(st == BYN_STATUS_CANCELED ? "inner-exit-canceled" : "inner-exit-other");
    return st;
}

static void nested_main(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_timeout(&s, 30 * MS, DEADLINE);
    byn_scope_spawn(&s, inner_owner, NULL);
    note_exit(byn_scope_exit(&s, false));
    if (byn_sched_sleep(200 * MS) != 0) fail("the inner deadline outlived its scope");
}

/* ── (h) checkCanceled ── */

static uint32_t checker(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    if (byn_fiber_check_canceled() != 0) fail("checkCanceled with no cancel");
    byn_sched_sleep(5 * MS); /* the sibling fails meanwhile and this fiber wakes canceled */
    int64_t at = fake_now;
    uint32_t a = byn_fiber_check_canceled(), b = byn_fiber_check_canceled();
    note_at(a == BYN_STATUS_CANCELED && b == BYN_STATUS_CANCELED && fake_now == at ? "check-canceled" : "check-missed");
    return BYN_STATUS_CANCELED;
}

static void check_main(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_spawn(&s, checker, NULL);
    byn_scope_spawn(&s, failer, (void*)(intptr_t)1);
    note_exit(byn_scope_exit(&s, false));
}

/* ── (i) real clock ── */

static int64_t real_elapsed;
static uint32_t real_status;

static void real_main(void* p) {
    (void)p;
    int64_t t0 = byn_io_monotonic_nanos();
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_timeout(&s, 20 * MS, DEADLINE);
    byn_scope_spawn(&s, sleeper, (void*)(intptr_t)1000);
    real_status = byn_scope_exit(&s, false);
    real_elapsed = byn_io_monotonic_nanos() - t0;
}

static void run(const char* label, byn_fiber_fn* fn, void* arg) {
    fake_now = 0;
    byn_sched_spawn(fn, arg);
    byn_sched_run();
    flush(label);
}

int main(void) {
    byn_sched_set_clock(fake_clock, fake_wait);
    run("timeout", timeout_main, NULL);
    run("zero", zero_main, NULL);
    fake_now = 1000 * MS;
    byn_sched_spawn(past_main, NULL);
    byn_sched_run();
    flush("past");
    run("both until-first", both_main, (void*)(intptr_t)1);
    run("both timeout-first", both_main, (void*)(intptr_t)0);
    run("failure-first", failure_first_main, NULL);
    run("failure-unwinding", unwind_main, NULL);
    run("left normal", left_main, (void*)(intptr_t)0);
    run("left early", left_main, (void*)(intptr_t)1);
    run("nested", nested_main, NULL);
    run("check", check_main, NULL);
    if (byn_fiber_check_canceled() != 0) fail("checkCanceled outside a fiber");

    byn_sched_set_clock(NULL, NULL);
    byn_sched_spawn(real_main, NULL);
    byn_sched_run();
    printf("real status %u, in bounds %d\n", real_status, real_elapsed >= 20 * MS && real_elapsed < 500 * MS);
    if (!failed) printf("ok\n");
    return failed;
}
