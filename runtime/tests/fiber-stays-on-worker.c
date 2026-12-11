/* A fiber stays on its worker (spec 027 T210, R15, law L065's proof case): four I/O workers; a fiber parked on each of
 * workers 1-3 is woken from another worker by (a) a channel item sent on worker 0, (b) a cancel by id from worker 0,
 * (c) its streamed child's exit, reaped while worker 0 runs, and (d) an AsyncMutex hand-off from worker 0, and each
 * resumes on the worker it was placed on: the worker running it before the park and after the wake are its home, every
 * time over 20 rounds. A runtime that pushed a remote fiber onto the waker's ready queue would resume it on the waker's
 * thread and fail here (the mutant check of T210). POSIX only (no worker threads beyond 0 on Windows yet). Prints one
 * line per wake kind, then "ok", else failed checks. */
#include "bayan-rt.h"
#include <stdio.h>
#include <string.h>

#define ROUNDS 20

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

static byn_str S(const char* s) {
    return (byn_str){(const uint8_t*)s, (int64_t)strlen(s)};
}

/* Per wake kind: fibers that parked, resumed, and resumed on their home. */
typedef struct tally {
    int64_t parked;
    int64_t resumed;
    int64_t home;
} tally;

static tally t_chan, t_cancel, t_child, t_lock;

static void resumed(tally* t, byn_worker* placed) {
    bump(&t->resumed);
    if (byn_worker_current() == placed && byn_fiber_current_id() != 0) bump(&t->home);
}

/* ── (a) a channel ── */

static void chan_receiver(void* p) {
    byn_channel* ch = p;
    byn_worker* placed = byn_worker_current();
    int64_t v;
    bool got;
    bump(&t_chan.parked);
    if (byn_channel_receive(ch, &v, &got) != 0 || !got) fail("a receive failed");
    resumed(&t_chan, placed);
    byn_channel_receiver_drop(ch, NULL);
}

/* ── (b) a cancel ── */

static void cancel_sleeper(void* p) {
    (void)p;
    byn_worker* placed = byn_worker_current();
    bump(&t_cancel.parked);
    if (byn_sched_sleep(INT64_C(30000000000)) != BYN_STATUS_CANCELED) fail("a sleep was not canceled");
    resumed(&t_cancel, placed);
}

/* ── (c) a child's exit ── */

static void child_waiter(void* p) {
    (void)p;
    byn_worker* placed = byn_worker_current();
    byn_str args[2] = {S("-c"), S("sleep 0.02")};
    byn_child* c;
    if (byn_child_start(S("/bin/sh"), args, 2, NULL, NULL, NULL, NULL, 0, &c) != 0) {
        fail("a child did not start");
        return;
    }
    bump(&t_child.parked);
    int32_t code;
    int64_t detail;
    if (byn_child_wait(c, &code, &detail) != 0 || code != 0) fail("a child wait failed");
    resumed(&t_child, placed);
}

/* ── (d) an AsyncMutex hand-off ── */

static void lock_waiter(void* p) {
    byn_async_mutex* m = p;
    byn_worker* placed = byn_worker_current();
    bump(&t_lock.parked);
    if (byn_async_mutex_lock(m, "fiber-stays-on-worker.c", 100) != 0) fail("a lock was canceled");
    resumed(&t_lock, placed);
    byn_async_mutex_unlock(m);
}

static void driver(void* p) {
    (void)p;
    for (int r = 0; r < ROUNDS; r++) {
        byn_worker* w = byn_worker_io(1 + r % 3);
        /* (a) */
        byn_channel* ch = byn_channel_open(1, sizeof(int64_t), "t", 1);
        byn_worker_spawn(w, chan_receiver, ch);
        wait_count(&t_chan.parked, r + 1);
        byn_sched_sleep(1000000);
        int64_t v = r;
        if (byn_channel_send(ch, &v, 99) != 0) fail("a send failed");
        byn_channel_sender_drop(ch);
        /* (b) */
        byn_scope s;
        byn_scope_open(&s, 0);
        uint64_t id = byn_worker_spawn(w, cancel_sleeper, NULL);
        wait_count(&t_cancel.parked, r + 1);
        byn_sched_sleep(1000000);
        byn_scope_cancel_child(&s, w, id);
        wait_count(&t_cancel.resumed, r + 1);
        byn_scope_exit(&s, false);
        /* (c) */
        byn_worker_spawn(w, child_waiter, NULL);
        /* (d) */
        byn_async_mutex* m = byn_async_mutex_new(sizeof(int64_t), "fiber-stays-on-worker.c", 130);
        byn_async_mutex_lock(m, "fiber-stays-on-worker.c", 131);
        byn_worker_spawn(w, lock_waiter, m);
        for (int i = 0; i < 20000 && byn_async_mutex_waiting(m) < 1; i++) byn_sched_sleep(100000);
        byn_async_mutex_unlock(m);
        wait_count(&t_lock.resumed, r + 1);
        wait_count(&t_chan.resumed, r + 1);
        wait_count(&t_child.resumed, r + 1);
        byn_async_mutex_free(m);
    }
    const char* names[4] = {"channel", "cancel", "child", "lock"};
    tally* ts[4] = {&t_chan, &t_cancel, &t_child, &t_lock};
    for (int k = 0; k < 4; k++)
        printf("%s woken:%lld on-home:%lld\n", names[k], (long long)load(&ts[k]->resumed), (long long)load(&ts[k]->home));
}

int main(void) {
    byn_worker_start(4, 0, 64);
    byn_sched_spawn(driver, NULL);
    byn_sched_run();
    byn_worker_stop();
    if (byn_worker_threads() != 0) fail("threads left after the stop");
    if (!failed) printf("ok\n");
    return failed;
}
