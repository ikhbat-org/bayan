/* Cancel cells across workers (spec 027 T211, plan P4): (a) one CancelSource attached to scopes on worker 1 (two) and
 * worker 2 (one), canceled from worker 0, unwinds all three at once, with one message per other worker, and the
 * canceler's handle dropped right after the cancel (each message holds its own); (b) the same from a thread that is no
 * worker, for scopes on worker 0 and worker 1; (c) a child canceled by id on another worker wakes at once, and a cancel
 * for an id that ended is skipped; (d) 300 rounds of an attach on worker 1 racing a cancel from worker 2: a scope
 * attached after the cancel sees it at once, and every cell is freed (the sanitizer runs' leak check).
 * POSIX only (no worker threads beyond 0 on Windows yet). Prints one line per scene, then "ok", else failed checks. */
#define _POSIX_C_SOURCE 200809L
#include "bayan-rt.h"
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static int failed;

static void fail(const char* what) {
    printf("FAIL %s\n", what);
    failed = 1;
}

static int64_t load(int64_t* p) {
    return __atomic_load_n(p, __ATOMIC_SEQ_CST);
}

static void bump(int64_t* p) {
    __atomic_add_fetch(p, 1, __ATOMIC_SEQ_CST);
}

static double now_s(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

/* Worker 0's fiber: sleeps 1 ms at a time until *p reaches n, at most 10 s. */
static void wait_count(int64_t* p, int64_t n) {
    for (int i = 0; i < 10000 && load(p) < n; i++) byn_sched_sleep(1000000);
    if (load(p) < n) fail("a wait timed out");
}

static uint32_t sleep_child(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    return byn_sched_sleep(5000000000LL);
}

/* `scope(cancel: cell) { spawn sleep 5 s }` as the emitter lowers it: a handle of its own, attached, dropped after. */
typedef struct holder {
    byn_cancel_cell* cell;
    int64_t* attached;
    int64_t* done;
    int64_t exit_status;
    double took;
} holder;

static void holder_main(void* p) {
    holder* h = p;
    double t0 = now_s();
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_cancel_cell* mine = byn_cancel_source_share(h->cell);
    byn_scope_attach(&s, mine);
    bump(h->attached);
    if (byn_scope_spawn(&s, sleep_child, NULL) != 0) fail("spawn refused");
    h->exit_status = byn_scope_exit(&s, false);
    byn_cancel_source_drop(mine);
    h->took = now_s() - t0;
    bump(h->done);
}

/* ── (a) from worker 0 ── */

static int64_t a_attached, a_done;
static holder a_holders[3];

static void scene_a(void* p) {
    (void)p;
    byn_cancel_cell* cell = byn_cancel_source_new();
    byn_worker* w1 = byn_worker_io(1);
    byn_worker* w2 = byn_worker_io(2);
    for (int i = 0; i < 3; i++) {
        a_holders[i] = (holder){cell, &a_attached, &a_done, -1, 0};
        byn_worker_spawn(i < 2 ? w1 : w2, holder_main, &a_holders[i]);
    }
    wait_count(&a_attached, 3);
    int64_t d1 = byn_worker_delivered(w1), d2 = byn_worker_delivered(w2);
    byn_cancel_cell_cancel(cell);
    int canceled = byn_cancel_cell_is_canceled(cell);
    byn_cancel_source_drop(cell);
    wait_count(&a_done, 3);
    int fast = 1;
    for (int i = 0; i < 3; i++) fast &= a_holders[i].took < 2.0;
    printf("from-worker exits %lld %lld %lld fast:%d is-canceled:%d messages io1:%lld io2:%lld\n",
           (long long)a_holders[0].exit_status, (long long)a_holders[1].exit_status, (long long)a_holders[2].exit_status,
           fast, canceled, (long long)(byn_worker_delivered(w1) - d1), (long long)(byn_worker_delivered(w2) - d2));
}

/* ── (b) from a thread that is no worker ── */

static int64_t b_attached, b_done;
static holder b_holders[2];

static void* canceler_thread(void* p) {
    byn_cancel_cell_cancel(p);
    byn_cancel_source_drop(p);
    return NULL;
}

static void scene_b(void* p) {
    (void)p;
    byn_cancel_cell* cell = byn_cancel_source_new();
    b_holders[0] = (holder){cell, &b_attached, &b_done, -1, 0};
    b_holders[1] = (holder){cell, &b_attached, &b_done, -1, 0};
    byn_sched_spawn(holder_main, &b_holders[0]); /* worker 0 */
    byn_worker_spawn(byn_worker_io(1), holder_main, &b_holders[1]);
    wait_count(&b_attached, 2);
    pthread_t t;
    pthread_create(&t, NULL, canceler_thread, cell);
    wait_count(&b_done, 2);
    pthread_join(t, NULL);
    printf("from-thread exits %lld %lld fast:%d\n", (long long)b_holders[0].exit_status,
           (long long)b_holders[1].exit_status, b_holders[0].took < 2.0 && b_holders[1].took < 2.0);
}

/* ── (c) a child canceled by id ── */

static int64_t c_status = -2, c_started, c_done;
static double c_took;

static void remote_sleeper(void* p) {
    (void)p;
    double t0 = now_s();
    bump(&c_started);
    c_status = byn_sched_sleep(5000000000LL);
    c_took = now_s() - t0;
    bump(&c_done);
}

static void quick(void* p) {
    (void)p;
    bump(&c_done);
}

static void scene_c(void* p) {
    (void)p;
    byn_worker* w1 = byn_worker_io(1);
    byn_scope s;
    byn_scope_open(&s, 0);
    uint64_t id = byn_worker_spawn(w1, remote_sleeper, NULL);
    wait_count(&c_started, 1);
    byn_sched_sleep(5000000); /* parked in its sleep by now; a cancel before the park is seen there too */
    byn_scope_cancel_child(&s, w1, id);
    wait_count(&c_done, 1);
    uint64_t gone = byn_worker_spawn(w1, quick, NULL);
    wait_count(&c_done, 2);
    for (int i = 0; i < 1000 && byn_worker_resident(w1) > 0; i++) byn_sched_sleep(1000000);
    int64_t dropped = byn_worker_dropped(w1);
    byn_scope_cancel_child(&s, w1, gone);
    for (int i = 0; i < 1000 && byn_worker_dropped(w1) == dropped; i++) byn_sched_sleep(1000000);
    uint32_t exit = byn_scope_exit(&s, false);
    printf("child sleeper:%s fast:%d ended-skipped:%lld scope-exit:%u\n",
           c_status == (int64_t)BYN_STATUS_CANCELED ? "canceled" : "not-canceled", c_took < 2.0,
           (long long)(byn_worker_dropped(w1) - dropped), exit);
}

/* ── (d) attach racing a cancel ── */

typedef struct race {
    byn_cancel_cell* cell;
    int spins;
    int64_t seen_before; /* the cell read canceled before the attach */
    int64_t saw_cancel; /* the scope saw a cancel right after the attach */
} race;

static int64_t d_done;
static int d_inconsistent;

static void race_attach(void* p) {
    race* r = p;
    for (int i = 0; i < r->spins; i++) byn_sched_yield();
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_cancel_cell* mine = byn_cancel_source_share(r->cell);
    r->seen_before = byn_cancel_cell_is_canceled(mine);
    byn_scope_attach(&s, mine);
    r->saw_cancel = byn_fiber_check_canceled() == BYN_STATUS_CANCELED;
    for (int i = 0; i < 3; i++) byn_sched_yield();
    byn_scope_exit(&s, false);
    byn_cancel_source_drop(mine);
    bump(&d_done);
}

static void race_cancel(void* p) {
    race* r = p;
    for (int i = 0; i < 3 - r->spins; i++) byn_sched_yield();
    byn_cancel_cell_cancel(r->cell);
    byn_cancel_source_drop(r->cell);
    bump(&d_done);
}

static void scene_d(void* p) {
    (void)p;
    static race rounds[300];
    int before = 0, after = 0;
    for (int i = 0; i < 300; i++) {
        race* r = &rounds[i];
        *r = (race){byn_cancel_source_new(), i % 4, 0, 0};
        byn_cancel_source_share(r->cell); /* one handle for each side */
        byn_worker_spawn(byn_worker_io(1), race_attach, r);
        byn_worker_spawn(byn_worker_io(2), race_cancel, r);
        wait_count(&d_done, 2 * (int64_t)(i + 1));
        if (r->seen_before && !r->saw_cancel) d_inconsistent++;
        if (r->seen_before) before++;
        else after++;
    }
    printf("race rounds:300 consistent:%d\n", d_inconsistent == 0);
    fprintf(stderr, "race canceled-before-attach:%d after:%d\n", before, after);
}

static void driver(void* p) {
    (void)p;
    scene_a(NULL);
    scene_b(NULL);
    scene_c(NULL);
}

int main(void) {
    byn_worker_start(3, 0, 64);
    byn_sched_spawn(driver, NULL);
    byn_sched_run();
    byn_sched_spawn(scene_d, NULL);
    byn_sched_run();
    byn_worker_stop();
    if (byn_worker_threads() != 0) fail("threads left after the stop");
    if (!failed) printf("ok\n");
    return failed;
}
