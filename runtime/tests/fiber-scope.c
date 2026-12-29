/* byn_scope_* (spec 027 T29), on a fake clock: (a) `limit: 2` with 5 children never runs more than 2 at once and all
 * finish; (b) a child's failure cancels its sleeping siblings at once, the scope exit returns that failure and its
 * payload, and a sibling failing while it unwinds does not replace it; (c) the exit returns only after the slowest
 * child, and leaving early cancels a sleeping child at once, whose next sleep then returns at once; (d) with nested
 * scopes a fiber keeps the outer cancel target whichever order the cancels arrive in, and only the targeted scope's
 * exit ends the unwind; (e) the cancel status is no built-in error code; (f) a scope of 20 children leaves the stack
 * cache full at its cap; (g, POSIX) a cancel wakes fibers parked on a descriptor and on a child, and a descriptor or
 * child wait begun with the cancel pending returns at once, before a fiber outside the scope ends both waits 100 ms
 * later; (h, POSIX, T295) a `.compute` child (byn_scope_spawn_compute) runs on a compute worker with byn_context on
 * its arena and its task is filled on the parent's worker, the arena kept for the join; an early exit cancels a
 * sleeping compute child through its worker's inbox; a compute child's failure fails the scope with its payload,
 * whose arena the scope keeps, and cancels a compute sibling on the other worker; byn_worker_stop joins the pool.
 * Prints the traces, then "ok", else one line per failed check. An alarm ends a hung wait on POSIX. */
#include "bayan-rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#endif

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

#define MS 1000000

/* ── (a) limit ── */

static int running, max_running, finished;

static uint32_t limited(void* arg, void** payload) {
    (void)payload;
    if (++running > max_running) max_running = running;
    byn_sched_sleep((int64_t)(intptr_t)arg * MS);
    running--;
    finished++;
    return 0;
}

static void limit_main(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 2);
    for (intptr_t i = 1; i <= 5; i++)
        if (byn_scope_spawn(&s, limited, (void*)(i * 10))) fail("a spawn under the cap was canceled");
    if (byn_scope_exit(&s, false)) fail("the limit scope failed");
    printf("limit max running %d, finished %d\n", max_running, finished);
}

/* ── (b) first failure ── */

static int token_b, token_c;

static uint32_t sleeper_a(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    if (byn_sched_sleep(100 * MS) == BYN_STATUS_CANCELED) {
        note_at("A-canceled");
        return BYN_STATUS_CANCELED;
    }
    note_at("A-done");
    return 0;
}

static uint32_t failer_b(void* arg, void** payload) {
    (void)arg;
    byn_sched_sleep(10 * MS);
    note_at("B-fails");
    *payload = &token_b;
    return 42;
}

/* Fails while it unwinds from the cancel. */
static uint32_t sleeper_c(void* arg, void** payload) {
    (void)arg;
    if (byn_sched_sleep(100 * MS) == BYN_STATUS_CANCELED) {
        note_at("C-canceled");
        *payload = &token_c;
        return 43;
    }
    note_at("C-done");
    return 0;
}

static void failure_main(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_spawn(&s, sleeper_a, NULL);
    byn_scope_spawn(&s, failer_b, NULL);
    byn_scope_spawn(&s, sleeper_c, NULL);
    uint32_t st = byn_scope_exit(&s, false);
    char at[64];
    snprintf(at, sizeof at, "exit:%u:%s", st, s.payload == &token_b ? "B" : s.payload == &token_c ? "C" : "?");
    note_at(at);
    if (byn_sched_yield() != 0) fail("the scope's own cancel outlived its exit");
}

/* ── (c) wait for all ── */

static uint32_t slow(void* arg, void** payload) {
    (void)payload;
    byn_sched_sleep((int64_t)(intptr_t)arg * MS);
    note_at("child");
    return 0;
}

static void wait_main(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_spawn(&s, slow, (void*)10);
    byn_scope_spawn(&s, slow, (void*)30);
    byn_scope_spawn(&s, slow, (void*)20);
    byn_scope_exit(&s, false);
    note_at("exit");
}

/* ── (c) leaving early ── */

/* Canceled at its first sleep; a second sleep while it unwinds returns at once. */
static uint32_t unwinder(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    if (byn_sched_sleep(100 * MS) != BYN_STATUS_CANCELED) note_at("not-canceled");
    note_at(byn_sched_sleep(50 * MS) == BYN_STATUS_CANCELED ? "again-canceled" : "again-slept");
    return BYN_STATUS_CANCELED;
}

static void early_main(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_spawn(&s, unwinder, NULL);
    byn_sched_yield(); /* the child parks in its sleep */
    note_at(byn_scope_exit(&s, true) == 0 ? "exit" : "exit-?");
}

/* ── (d) outermost target ── */

static byn_scope outer, inner;
static int order; /* 0: inner then outer, 1: outer then inner, 2: inner only */

static uint32_t grandchild(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    uint32_t st = byn_sched_sleep(1000 * MS);
    note(st != BYN_STATUS_CANCELED ? "C-not-canceled"
         : byn_scope_cancel_is_mine(&outer) ? "C-target-outer"
         : byn_scope_cancel_is_mine(&inner) ? "C-target-inner"
                                            : "C-target-?");
    return st;
}

static uint32_t middle(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    byn_scope_open(&inner, 0);
    byn_scope_spawn(&inner, grandchild, NULL);
    uint32_t st = byn_scope_exit(&inner, false);
    note(st == BYN_STATUS_CANCELED ? "P-exit-inner-canceled" : "P-exit-inner-0");
    return st;
}

static void nested_main(void* p) {
    (void)p;
    byn_scope_open(&outer, 0);
    byn_scope_spawn(&outer, middle, NULL);
    byn_sched_yield(); /* P opens the inner scope, spawns C and parks in its exit */
    byn_sched_yield(); /* C parks in its sleep */
    if (order == 0) {
        byn_scope_cancel(&inner);
        byn_scope_cancel(&outer);
    } else if (order == 1) {
        byn_scope_cancel(&outer);
        byn_scope_cancel(&inner);
    } else {
        byn_scope_cancel(&inner);
    }
    note(byn_scope_exit(&outer, false) == 0 ? "exit-outer-0" : "exit-outer-?");
}

/* ── (g) descriptor and child waits ── */

#ifndef _WIN32
static int pfd[2];
static int child_pid;

static uint32_t fd_waiter(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    int ready;
    uint32_t st = byn_sched_wait_fd(pfd[0], BYN_WAIT_READ, &ready);
    note(st == BYN_STATUS_CANCELED ? "fd-canceled" : "fd-ready");
    st = byn_sched_wait_fd(pfd[0], BYN_WAIT_READ, &ready);
    note(st == BYN_STATUS_CANCELED ? "fd-again-canceled" : "fd-again-ready");
    return st;
}

static uint32_t child_waiter(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    int status;
    uint32_t st = byn_sched_wait_child(child_pid, &status);
    note(st == BYN_STATUS_CANCELED ? "child-canceled" : "child-exited");
    st = byn_sched_wait_child(child_pid, &status);
    note(st == BYN_STATUS_CANCELED ? "child-again-canceled" : "child-again-exited");
    return st;
}

static uint32_t yield_then_fail(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    byn_sched_yield();
    note("fails");
    return 7;
}

static void park_main(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_spawn(&s, fd_waiter, NULL);
    byn_scope_spawn(&s, child_waiter, NULL);
    byn_scope_spawn(&s, yield_then_fail, NULL);
    char at[32];
    snprintf(at, sizeof at, "exit:%u", byn_scope_exit(&s, false));
    note(at);
}

/* Outside the scope, so never canceled: after 100 ms it closes the pipe's write end, which makes the pipe readable
 * and ends the child. A wait begun with a cancel pending that parked anyway would end only then, after this note. */
static void watchdog(void* p) {
    (void)p;
    byn_sched_sleep(100 * MS);
    note("watchdog");
    close(pfd[1]);
}
#endif

/* ── (h) `.compute` children ── */

#ifndef _WIN32
/* A task of a compute child that returns a string built in its arena: the task first, then the result. */
typedef struct {
    byn_task task;
    byn_str r;
} compute_task;

static byn_worker* parent_worker;

/* Reports where it ran: on a compute worker, not the parent's, with byn_context on its arena. */
static uint32_t compute_builds(void* arg, void** payload) {
    compute_task* k = arg;
    (void)payload;
    byn_worker* w = byn_worker_current();
    if (!w || !byn_worker_is_compute(w) || w == parent_worker) fail("a compute child ran off the compute pool");
    if (byn_context == &byn_general) fail("a compute child ran in the general heap");
    k->r = byn_str_copy(BYN_STR("built on a compute worker", 25), byn_context);
    return 0;
}

static uint32_t compute_sleeps(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    return byn_sched_sleep((int64_t)10000 * MS) == BYN_STATUS_CANCELED ? BYN_STATUS_CANCELED : 0;
}

/* A failure whose payload points into the child's arena. */
static uint32_t compute_fails(void* arg, void** payload) {
    (void)arg;
    byn_sched_sleep(20 * MS);
    byn_str* e = malloc(sizeof *e);
    if (!e) fail("out of memory");
    *e = byn_str_copy(BYN_STR("failed on a compute worker", 26), byn_context);
    *payload = e;
    return 42;
}

static int64_t wall_ms(void) {
    return byn_io_monotonic_nanos() / MS;
}

static void compute_main(void* p) {
    (void)p;
    parent_worker = byn_worker_current();
    char line[160];

    /* ends */
    byn_scope s;
    byn_task* tasks = NULL;
    byn_scope_open(&s, 0);
    compute_task* k = calloc(1, sizeof *k);
    if (byn_scope_spawn_compute_task(&s, &k->task, compute_builds, k, false, &tasks, byn_arena_new())) fail("spawn");
    uint32_t st = byn_task_join(&k->task);
    snprintf(line, sizeof line, "ends status:%u arena-kept:%d result:%.*s", st, k->task.arena != NULL, (int)k->r.len,
             (const char*)k->r.ptr);
    note(line);
    byn_task_release(&k->task);
    snprintf(line, sizeof line, "exit:%u", byn_scope_exit(&s, false));
    note(line);
    byn_task_free_all(&tasks);
    flush("compute");

    /* canceled: an early exit reaches the child on its worker */
    int64_t t0 = wall_ms();
    byn_scope_open(&s, 0);
    if (byn_scope_spawn_compute(&s, compute_sleeps, NULL, byn_arena_new())) fail("spawn");
    byn_sched_sleep(20 * MS); /* the child parks in its sleep */
    st = byn_scope_exit(&s, true);
    snprintf(line, sizeof line, "canceled exit:%u fast:%d arena:%d", st, wall_ms() - t0 < 2000, s.arena != NULL);
    note(line);
    flush("compute");

    /* fails: the failure cancels a sibling on the other compute worker */
    t0 = wall_ms();
    byn_scope_open(&s, 0);
    if (byn_scope_spawn_compute(&s, compute_sleeps, NULL, byn_arena_new())) fail("spawn");
    if (byn_scope_spawn_compute(&s, compute_fails, NULL, byn_arena_new())) fail("spawn");
    st = byn_scope_exit(&s, false);
    byn_str* e = s.payload;
    snprintf(line, sizeof line, "fails exit:%u fast:%d arena:%d payload:%.*s", st, wall_ms() - t0 < 2000,
             s.arena != NULL, e ? (int)e->len : 0, e ? (const char*)e->ptr : "");
    note(line);
    free(e);
    byn_scope_release_arena(&s);
    flush("compute");
}
#endif

/* ── (f) stack cache ── */

static uint32_t yield_once(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    byn_sched_yield();
    return 0;
}

static void cache_main(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    for (int i = 0; i < 20; i++) byn_scope_spawn(&s, yield_once, NULL);
    byn_scope_exit(&s, false);
}

int main(void) {
    /* unbuffered: under TSan a forked child's _exit flushes the buffer it inherited, which repeats lines */
    setvbuf(stdout, NULL, _IONBF, 0);
    byn_sched_set_clock(fake_clock, fake_wait);

    byn_sched_spawn(limit_main, NULL);
    byn_sched_run();

    fake_now = 0;
    byn_sched_spawn(failure_main, NULL);
    byn_sched_run();
    flush("first-failure");

    fake_now = 0;
    byn_sched_spawn(wait_main, NULL);
    byn_sched_run();
    flush("wait-for-all");

    fake_now = 0;
    byn_sched_spawn(early_main, NULL);
    byn_sched_run();
    flush("early");

    for (order = 0; order < 3; order++) {
        fake_now = 0;
        byn_sched_spawn(nested_main, NULL);
        byn_sched_run();
        flush(order == 0 ? "inner-then-outer" : order == 1 ? "outer-then-inner" : "inner-only");
    }
    byn_sched_set_clock(NULL, NULL);

    static const uint32_t builtin[] = {BYN_IO_NOT_FOUND, BYN_IO_PERMISSION_DENIED, BYN_IO_INVALID_UTF8,
                                       BYN_IO_NOT_A_DIRECTORY, BYN_IO_OTHER, BYN_IO_INVALID_INPUT, BYN_IO_UNSUPPORTED,
                                       BYN_IO_CROSS_DEVICE, BYN_IO_IS_DIRECTORY, BYN_IO_SIGNALED, BYN_IO_TIMEOUT,
                                       BYN_IO_CLOSED, BYN_IO_LINE_TOO_LONG, BYN_IO_ALREADY_EXISTS, BYN_UTF8_INVALID_SEQUENCE};
    int clash = 0;
    for (size_t i = 0; i < sizeof builtin / sizeof builtin[0]; i++) clash |= builtin[i] == BYN_STATUS_CANCELED;
    printf("cancel status clashes %d, nonzero %d\n", clash, BYN_STATUS_CANCELED != 0);

#ifndef _WIN32
    alarm(20);
    if (pipe(pfd) != 0) fail("pipe failed");
    child_pid = fork();
    if (child_pid == 0) { /* runs until the parent closes the write end */
        char b;
        close(pfd[1]);
        while (read(pfd[0], &b, 1) > 0) {}
        _exit(0);
    }
    byn_sched_child_register(child_pid);
    byn_sched_spawn(park_main, NULL);
    byn_sched_spawn(watchdog, NULL);
    byn_sched_run();
    int status;
    waitpid(child_pid, &status, 0);
    close(pfd[0]);
    flush("parked");
#endif

    byn_sched_spawn(cache_main, NULL);
    byn_sched_run();
    printf("cache after 21 fibers %d\n", byn_fiber_cache_count());

#ifndef _WIN32
    byn_worker_start(1, 2, 64);
    byn_sched_spawn(compute_main, NULL);
    byn_sched_run();
    int64_t started = byn_worker_threads();
    byn_worker_stop();
    printf("compute pool threads:%lld->%lld\n", (long long)started, (long long)byn_worker_threads());
#endif
    if (!failed) printf("ok\n");
    return failed;
}
