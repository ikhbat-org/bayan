/* Worker inboxes (spec 027 T208, T293, plan P1): fibers placed on worker 1 by byn_worker_spawn get ids and worker 1 as
 * their home; two wake messages for one parked fiber wake it once (the second is dropped); a message for a fiber that
 * has ended is dropped; a message for an id never used is dropped; the started thread is joined by byn_worker_stop.
 * Worker 0 is this thread, running byn_sched_run. POSIX only (worker threads beyond 0 are not on Windows yet).
 * Prints one line per scene, then "ok", else one line per failed check. */
#include "bayan-rt.h"
#include <stdio.h>
#include <string.h>

static int failed;

static void fail(const char* what) {
    printf("FAIL %s\n", what);
    failed = 1;
}

static int64_t load(int64_t* p) {
    return __atomic_load_n(p, __ATOMIC_SEQ_CST);
}

static void store(int64_t* p, int64_t v) {
    __atomic_store_n(p, v, __ATOMIC_SEQ_CST);
}

static int64_t a_id, a_woken, a_status = -1, a_home_ok, b_id, b_done, self_canceled, self_done;

/* Parks until a byn_sched_post names it, then counts the wake. */
static void fiber_a(void* p) {
    (void)p;
    store(&a_home_ok, byn_worker_current() == byn_worker_io(1));
    store(&a_id, (int64_t)byn_fiber_current_id());
    uint32_t st = byn_sched_await_post();
    store(&a_status, st);
    __atomic_add_fetch(&a_woken, 1, __ATOMIC_SEQ_CST);
}

static void fiber_b(void* p) {
    (void)p;
    store(&b_id, (int64_t)byn_fiber_current_id());
    store(&b_done, 1);
}

static void fiber_self_cancel(void* p) {
    (void)p;
    uint32_t st = byn_sched_await_post();
    store(&self_canceled, st == BYN_STATUS_CANCELED);
    store(&self_done, 1);
}

/* Worker 0's fiber: sleeps 1 ms at a time until cond holds, at most 5 s. */
static int wait_for(int (*cond)(void)) {
    for (int i = 0; i < 5000; i++) {
        if (cond()) return 1;
        byn_sched_sleep(1000000);
    }
    return 0;
}

static byn_worker* w1;
static int64_t base_delivered, base_dropped;

static int a_ready(void) { return load(&a_id) != 0; }
static int a_ran(void) { return load(&a_woken) > 0 && byn_worker_resident(w1) == 0; }
static int b_gone(void) { return load(&b_done) && byn_worker_resident(w1) == 0; }
static int one_more_drop(void) { return byn_worker_dropped(w1) > base_dropped; }
static int self_finished(void) { return load(&self_done) != 0; }

static void driver(void* p) {
    (void)p;
    w1 = byn_worker_io(1);
    if (byn_worker_started(w1)) fail("worker 1 started before a fiber was placed on it");

    /* Two wakes for one parked fiber: delivered once, the second dropped. */
    uint64_t placed = byn_worker_spawn(w1, fiber_a, NULL);
    if (!byn_worker_started(w1)) fail("worker 1 not started by its first placement");
    if (!wait_for(a_ready)) fail("fiber A never ran");
    if ((uint64_t)load(&a_id) != placed) fail("fiber A's id differs from the placement's");
    byn_sched_post(w1, placed);
    byn_sched_post(w1, placed);
    if (!wait_for(a_ran)) fail("fiber A never woke");
    base_dropped = 0; /* wait for the second message's drain */
    if (!wait_for(one_more_drop)) fail("second wake not dropped");
    printf("wake home:%lld woken:%lld status:%lld delivered:%lld dropped:%lld\n", (long long)load(&a_home_ok),
           (long long)load(&a_woken), (long long)load(&a_status), (long long)byn_worker_delivered(w1),
           (long long)byn_worker_dropped(w1));

    /* A wake for a fiber that ended, and for an id no fiber had. */
    uint64_t b = byn_worker_spawn(w1, fiber_b, NULL);
    if (!wait_for(b_gone)) fail("fiber B never ended");
    if (b == placed || b == 0) fail("ids not unique");
    base_delivered = byn_worker_delivered(w1);
    int64_t first = base_dropped = byn_worker_dropped(w1);
    byn_sched_post(w1, b);
    int ended = wait_for(one_more_drop);
    base_dropped = byn_worker_dropped(w1);
    byn_sched_post(w1, UINT64_C(0xFFFFFFFFFFFF));
    int unknown = wait_for(one_more_drop);
    printf("ended dropped:%d unknown dropped:%d drops:%lld delivered:%lld woken:%lld\n", ended, unknown,
           (long long)(byn_worker_dropped(w1) - first), (long long)(byn_worker_delivered(w1) - base_delivered),
           (long long)load(&a_woken));

    /* A cancel on this worker's own queued spawn drains the inbox before lookup (T211). */
    byn_worker* w0 = byn_worker_io(0);
    byn_scope self_scope = {.depth = 1};
    uint64_t self_id = byn_worker_spawn(w0, fiber_self_cancel, NULL);
    byn_scope_cancel_child(&self_scope, w0, self_id);
    byn_sched_yield();
    if (!load(&self_done)) {
        byn_sched_post(w0, self_id);
        fail("self-worker canceled fiber did not finish immediately");
    }
    if (!wait_for(self_finished)) fail("self-worker fiber never ran");
    if (!load(&self_canceled)) fail("self-worker queued spawn missed its cancel");
    printf("self-cancel canceled:%lld done:%lld\n", (long long)load(&self_canceled), (long long)load(&self_done));
}

int main(void) {
    byn_worker_start(2, 0, 0);
    if (byn_worker_current() != byn_worker_io(0)) fail("this thread is not worker 0");
    byn_sched_spawn(driver, NULL);
    byn_sched_run();
    if (byn_worker_threads() != 1) fail("worker 1 not alive before the stop");
    byn_worker_stop();
    printf("stop threads:%lld\n", (long long)byn_worker_threads());
    if (!failed) printf("ok\n");
    return failed;
}
