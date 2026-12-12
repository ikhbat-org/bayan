/* Locks across workers (spec 027 T245, T273, plan P12, P14): (a) fibers on workers 0-3 each add 2000 times under one
 * Mutex, with a read, a yield-free spin and a write inside: the total is exact and no two are ever inside at once;
 * (b) a second lock() by the thread that holds a Mutex, and by the fiber that holds an AsyncMutex, panics naming the
 * declaration and the first lock's line (each in a forked child); (c) an AsyncMutex held on worker 0 is waited for by
 * fibers on workers 1, 2 and 3, queued in that order: each takes it in FIFO order and resumes on its own worker;
 * (d) a waiter parked on worker 1 canceled by id leaves the queue with the cancel status, and the mutex is free after
 * the holder's unlock; (e) 200 rounds of a hand-off racing a cancel by id: the waiter either returns 0 holding the
 * mutex or the cancel status not holding it, and the mutex ends free with an empty queue. POSIX only (fork; no worker
 * threads beyond 0 on Windows yet); (f) T292: 200 rounds of four handles to one Arc, on workers 0-3, each reading the
 * payload and then dropping its handle at once: the payload's drop runs exactly once a round, after every read, and the
 * block is freed then (ASan sees a double free or a read after it); (g) T276: fibers on workers 0-3 each add 2000 times
 * to a 64-, 16- and 8-bit cell and add 1 to a 32-bit cell by a compare-exchange loop: every total is exact (the 8-bit
 * one wrapped), and exchange returns the old value. Prints one line per scene, then "ok", else failed checks. */
#include "bayan-rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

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

static void wait_count(int64_t* p, int64_t n) {
    for (int i = 0; i < 20000 && load(p) < n; i++) byn_sched_sleep(1000000);
    if (load(p) < n) fail("a wait timed out");
}

/* ── (a) Mutex exclusion ── */

#define ROUNDS 2000

static int64_t a_inside, a_overlap, a_done;

static void adder(void* p) {
    byn_mutex* m = p;
    for (int i = 0; i < ROUNDS; i++) {
        byn_mutex_lock(m, "lock-threads.c", 50);
        if (__atomic_add_fetch(&a_inside, 1, __ATOMIC_SEQ_CST) != 1) bump(&a_overlap);
        int64_t* v = byn_mutex_value(m);
        int64_t old = *v;
        for (volatile int k = 0; k < 20; k++) {
        }
        *v = old + 1;
        __atomic_sub_fetch(&a_inside, 1, __ATOMIC_SEQ_CST);
        byn_mutex_unlock(m);
    }
    bump(&a_done);
}

static void scene_a(void) {
    byn_mutex* m = byn_mutex_new(sizeof(int64_t), "lock-threads.c", 60);
    for (int w = 1; w <= 3; w++) byn_worker_spawn(byn_worker_io(w), adder, m);
    adder(m);
    wait_count(&a_done, 4);
    int64_t total = *(int64_t*)byn_mutex_value(m);
    printf("mutex total:%lld exact:%d overlap:%lld\n", (long long)total, total == 4 * ROUNDS, (long long)a_overlap);
    byn_mutex_free(m);
}

/* ── (b) the relock panic ── */

static void relock_mutex(void* p) {
    (void)p;
    byn_mutex* m = byn_mutex_new(sizeof(int64_t), "main.byn", 3);
    byn_mutex_lock(m, "main.byn", 4);
    byn_mutex_lock(m, "main.byn", 5);
}

static void relock_async(void* p) {
    (void)p;
    byn_async_mutex* m = byn_async_mutex_new(sizeof(int64_t), "main.byn", 7);
    byn_async_mutex_lock(m, "main.byn", 8);
    byn_async_mutex_lock(m, "main.byn", 9);
}

/* Runs fn in a forked child with its own scheduler; its stderr and whether it died of a panic. */
static void relock(const char* name, byn_fiber_fn* fn, const char* want) {
    int fds[2];
    if (pipe(fds) != 0) {
        fail("pipe");
        return;
    }
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        dup2(fds[1], 2);
        close(fds[0]);
        byn_sched_spawn(fn, NULL);
        byn_sched_run();
        _exit(0); /* not reached: the second lock panics */
    }
    close(fds[1]);
    char buf[2048];
    size_t n = 0;
    ssize_t r;
    while (n < sizeof buf - 1 && (r = read(fds[0], buf + n, sizeof buf - 1 - n)) > 0) n += (size_t)r;
    buf[n] = '\0';
    close(fds[0]);
    int status = 0;
    waitpid(pid, &status, 0);
    bool died = !(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    printf("relock %s panics:%d names-both:%d\n", name, died, strstr(buf, want) != NULL);
    if (!strstr(buf, want)) fprintf(stderr, "relock %s stderr: %s\n", name, buf);
}

/* ── (c) AsyncMutex FIFO hand-off across workers ── */

static int64_t c_order[3], c_next, c_queued, c_done, c_home_ok;

typedef struct waiter_args {
    byn_async_mutex* m;
    int64_t who;
} waiter_args;

static void fifo_waiter(void* p) {
    waiter_args* a = p;
    byn_worker* home = byn_worker_current();
    bump(&c_queued);
    if (byn_async_mutex_lock(a->m, "lock-threads.c", 140) != 0) fail("a FIFO waiter was canceled");
    if (byn_worker_current() == home && home == byn_worker_io(a->who)) bump(&c_home_ok);
    c_order[c_next++] = a->who; /* under the mutex */
    byn_async_mutex_unlock(a->m);
    bump(&c_done);
}

static void scene_c(void) {
    byn_async_mutex* m = byn_async_mutex_new(sizeof(int64_t), "lock-threads.c", 150);
    if (byn_async_mutex_lock(m, "lock-threads.c", 151) != 0) fail("the first lock parked");
    static waiter_args args[3];
    for (int k = 0; k < 3; k++) {
        args[k] = (waiter_args){m, k + 1};
        byn_worker_spawn(byn_worker_io(k + 1), fifo_waiter, &args[k]);
        for (int i = 0; i < 20000 && byn_async_mutex_waiting(m) < k + 1; i++) byn_sched_sleep(100000);
    }
    int64_t queued = byn_async_mutex_waiting(m);
    byn_async_mutex_unlock(m);
    wait_count(&c_done, 3);
    printf("async fifo queued:%lld order:%lld%lld%lld on-home:%lld free:%d\n", (long long)queued, (long long)c_order[0],
           (long long)c_order[1], (long long)c_order[2], (long long)c_home_ok, !byn_async_mutex_held(m));
    byn_async_mutex_free(m);
}

/* ── (d) a parked waiter canceled ── */

static int64_t d_started, d_done;
static uint32_t d_status;

static void cancel_waiter(void* p) {
    byn_async_mutex* m = p;
    bump(&d_started);
    d_status = byn_async_mutex_lock(m, "lock-threads.c", 180);
    if (d_status == 0) byn_async_mutex_unlock(m);
    bump(&d_done);
}

static void scene_d(void) {
    byn_async_mutex* m = byn_async_mutex_new(sizeof(int64_t), "lock-threads.c", 186);
    byn_async_mutex_lock(m, "lock-threads.c", 187);
    byn_scope s;
    byn_scope_open(&s, 0);
    uint64_t id = byn_worker_spawn(byn_worker_io(1), cancel_waiter, m);
    wait_count(&d_started, 1);
    for (int i = 0; i < 20000 && byn_async_mutex_waiting(m) < 1; i++) byn_sched_sleep(100000);
    byn_scope_cancel_child(&s, byn_worker_io(1), id);
    wait_count(&d_done, 1);
    int64_t left = byn_async_mutex_waiting(m);
    byn_async_mutex_unlock(m);
    printf("async cancel lock:%s queue-after:%lld free:%d\n", d_status == BYN_STATUS_CANCELED ? "canceled" : "not-canceled",
           (long long)left, !byn_async_mutex_held(m));
    byn_scope_exit(&s, false);
    byn_async_mutex_free(m);
}

/* ── (e) a hand-off racing a cancel ── */

static int64_t e_parking, e_done;
static uint32_t e_status;
static bool e_held_after;

static void race_waiter(void* p) {
    byn_async_mutex* m = p;
    bump(&e_parking);
    e_status = byn_async_mutex_lock(m, "lock-threads.c", 215);
    e_held_after = e_status == 0 && byn_async_mutex_held(m);
    if (e_status == 0) byn_async_mutex_unlock(m);
    bump(&e_done);
}

static void scene_e(void) {
    int consistent = 1, got = 0, canceled = 0;
    for (int r = 0; r < 200; r++) {
        byn_async_mutex* m = byn_async_mutex_new(sizeof(int64_t), "lock-threads.c", 224);
        byn_async_mutex_lock(m, "lock-threads.c", 225);
        byn_scope s;
        byn_scope_open(&s, 0);
        uint64_t id = byn_worker_spawn(byn_worker_io(1), race_waiter, m);
        wait_count(&e_parking, r + 1);
        for (int i = 0; i < 20000 && byn_async_mutex_waiting(m) < 1; i++) byn_sched_sleep(100000);
        for (int i = 0; i < r % 5; i++) byn_sched_yield();
        if (r % 2) { /* odd rounds: the cancel first, with 0-2 ms to arrive before the hand-off */
            byn_scope_cancel_child(&s, byn_worker_io(1), id);
            if (r % 3) byn_sched_sleep((r % 3) * 1000000);
        }
        byn_async_mutex_unlock(m); /* hands it to the waiter if it is still queued */
        if (r % 2 == 0) byn_scope_cancel_child(&s, byn_worker_io(1), id);
        wait_count(&e_done, r + 1);
        if (e_status == 0) {
            got++;
            consistent &= e_held_after;
        } else {
            canceled++;
            consistent &= e_status == BYN_STATUS_CANCELED;
        }
        consistent &= !byn_async_mutex_held(m) && byn_async_mutex_waiting(m) == 0;
        byn_scope_exit(&s, false);
        byn_async_mutex_free(m);
    }
    printf("async race rounds:200 consistent:%d\n", consistent);
    fprintf(stderr, "async race got:%d canceled:%d\n", got, canceled);
}

/* ── (f) the Arc drop race (T292) ── */

#define ARC_ROUNDS 200

static int64_t f_go, f_ready, f_done, f_drops, f_reads_ok, f_dropped_early;

/* The payload's drop: counts the drop and checks every handle had read the payload first. */
static void arc_payload_drop(void* v) {
    bump(&f_drops);
    if (*(int64_t*)v != 4) bump(&f_dropped_early);
}

static void arc_dropper(void* p) {
    byn_arc* a = p;
    int64_t round = load(&f_go);
    bump(&f_ready);
    while (load(&f_go) == round) {
    }
    int64_t* v = byn_arc_value(a);
    if (v[1] == 77) bump(&f_reads_ok);
    __atomic_add_fetch(&v[0], 1, __ATOMIC_SEQ_CST);
    byn_arc_drop(a, arc_payload_drop);
    bump(&f_done);
}

static void scene_f(void) {
    bool counted = true;
    for (int64_t r = 0; r < ARC_ROUNDS; r++) {
        byn_arc* a = byn_arc_new(2 * sizeof(int64_t), "lock-threads.c", 260);
        ((int64_t*)byn_arc_value(a))[1] = 77;
        byn_arc* handles[4] = {a, byn_arc_share(a), byn_arc_share(a), byn_arc_share(a)};
        if (byn_arc_count(a) != 4) counted = false;
        __atomic_store_n(&f_ready, 0, __ATOMIC_SEQ_CST);
        __atomic_store_n(&f_done, 0, __ATOMIC_SEQ_CST);
        for (int w = 1; w <= 3; w++) byn_worker_spawn(byn_worker_io(w), arc_dropper, handles[w]);
        while (load(&f_ready) < 3) byn_sched_yield();
        __atomic_add_fetch(&f_go, 1, __ATOMIC_SEQ_CST);
        int64_t* v = byn_arc_value(handles[0]);
        if (v[1] == 77) bump(&f_reads_ok);
        __atomic_add_fetch(&v[0], 1, __ATOMIC_SEQ_CST);
        byn_arc_drop(handles[0], arc_payload_drop);
        wait_count(&f_done, 3);
    }
    printf("arc drop race rounds:%d counted:%d drops:%lld reads:%lld early:%lld\n", ARC_ROUNDS, counted,
           (long long)load(&f_drops), (long long)load(&f_reads_ok), (long long)load(&f_dropped_early));
}

/* ── (g) atomics across workers (T276) ── */

static uint64_t g_add64;
static uint32_t g_cas32;
static uint16_t g_add16;
static uint8_t g_add8;
static int64_t g_done;

static void atomic_adder(void* p) {
    (void)p;
    for (int i = 0; i < ROUNDS; i++) {
        byn_atomic64_add(&g_add64, 1);
        byn_atomic16_add(&g_add16, 1);
        byn_atomic8_add(&g_add8, 1);
        for (;;) {
            uint32_t old = byn_atomic32_load(&g_cas32);
            if (byn_atomic32_compare_exchange(&g_cas32, old, old + 1)) break;
        }
    }
    bump(&g_done);
}

static void scene_g(void) {
    for (int w = 1; w <= 3; w++) byn_worker_spawn(byn_worker_io(w), atomic_adder, NULL);
    atomic_adder(NULL);
    wait_count(&g_done, 4);
    uint64_t old = byn_atomic64_exchange(&g_add64, 5);
    bool kept = !byn_atomic64_compare_exchange(&g_add64, 6, 7) && byn_atomic64_load(&g_add64) == 5;
    printf("atomic add64:%llu cas32:%u add16:%u add8:%u exchange-old:%llu cas-miss-kept:%d\n", (unsigned long long)old,
           (unsigned)byn_atomic32_load(&g_cas32), (unsigned)byn_atomic16_load(&g_add16), (unsigned)byn_atomic8_load(&g_add8),
           (unsigned long long)old, kept);
}

static void driver(void* p) {
    (void)p;
    scene_a();
    scene_c();
    scene_d();
    scene_e();
    scene_f();
    scene_g();
}

int main(void) {
    relock("mutex", relock_mutex, "`Mutex` declared at main.byn:3 is locked again by its holder, which locked it at main.byn:4");
    relock("async", relock_async,
           "`AsyncMutex` declared at main.byn:7 is locked again by its holder, which locked it at main.byn:8");
    byn_worker_start(4, 0, 64);
    byn_sched_spawn(driver, NULL);
    byn_sched_run();
    byn_worker_stop();
    if (byn_worker_threads() != 0) fail("threads left after the stop");
    if (!failed) printf("ok\n");
    return failed;
}
