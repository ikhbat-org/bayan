/* Worker stop (spec 027 T267, plan P1): byn_worker_stop sends each started I/O and compute worker of the innermost set
 * a stop message and joins it, its stack cache freed (as it ends each reports the stacks it had cached from the fibers it
 * ran, then 0) and its inbox freed (the leak check of the sanitizer runs sees the rest); an unstarted worker
 * starts no thread. A nested set, started and stopped by a fiber of worker 0 while a fiber of the outer set still runs
 * on outer worker 1, is joined before the outer set. The abort path does not join: a panic on worker 0 while worker 1
 * sleeps for 5 s ends the process at once (POSIX: fork). POSIX only (no worker threads beyond 0 on Windows yet).
 * Prints the traces, then "ok", else one line per failed check. */
#define _POSIX_C_SOURCE 200809L
#include "bayan-rt.h"
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int failed;
static char trace[512];
static size_t tlen;
static const char* phase = "";
static pthread_mutex_t trace_lock = PTHREAD_MUTEX_INITIALIZER;

static void fail(const char* what) {
    printf("FAIL %s\n", what);
    failed = 1;
}

static void note(const char* s) {
    pthread_mutex_lock(&trace_lock);
    tlen += (size_t)snprintf(trace + tlen, sizeof trace - tlen, " %s", s);
    pthread_mutex_unlock(&trace_lock);
}

static void flush(const char* label) {
    printf("%s%s\n", label, trace);
    tlen = 0;
    trace[0] = 0;
}

static void on_exit_hook(int64_t index, bool compute, int before, int after) {
    char at[64];
    snprintf(at, sizeof at, "%s-%s%lld:cache-%s->%d", phase, compute ? "c" : "io", (long long)index, before > 0 ? "kept" : "none", after);
    note(at);
}

static int64_t load(int64_t* p) {
    return __atomic_load_n(p, __ATOMIC_SEQ_CST);
}

static int64_t ended;

/* A few sleeps, so the worker has run and cached stacks by the time it stops. */
static void short_fiber(void* p) {
    (void)p;
    for (int i = 0; i < 3; i++) byn_sched_sleep(1000000);
    __atomic_add_fetch(&ended, 1, __ATOMIC_SEQ_CST);
}

static int64_t outer_release;

static void outer_fiber(void* p) {
    (void)p;
    while (!load(&outer_release)) byn_sched_sleep(1000000);
    __atomic_add_fetch(&ended, 1, __ATOMIC_SEQ_CST);
}

static void wait_ended(int64_t n) {
    for (int i = 0; i < 5000 && load(&ended) < n; i++) byn_sched_sleep(1000000);
    if (load(&ended) < n) fail("placed fibers did not end");
}

/* ── Every started worker joined ── */

static void all_driver(void* p) {
    (void)p;
    for (int i = 0; i < 3; i++) byn_worker_spawn(byn_worker_io(1), short_fiber, NULL);
    for (int i = 0; i < 2; i++) byn_worker_spawn(byn_worker_compute(0), short_fiber, NULL);
    byn_worker_spawn(byn_worker_compute(1), short_fiber, NULL);
    wait_ended(6);
    byn_sched_post(byn_worker_io(1), 1); /* a message still in an inbox at the stop: freed with it */
}

static void scene_all(void) {
    ended = 0;
    byn_worker_start(3, 2, 64);
    byn_sched_spawn(all_driver, NULL);
    byn_sched_run();
    int64_t before = byn_worker_threads();
    int io2 = byn_worker_started(byn_worker_io(2));
    phase = "set";
    byn_worker_stop();
    char line[96];
    snprintf(line, sizeof line, "all threads:%lld->%lld io2-started:%d", (long long)before, (long long)byn_worker_threads(), io2);
    flush(line);
}

/* ── A nested set joined before the outer ── */

static void nested_driver(void* p) {
    (void)p;
    byn_worker_spawn(byn_worker_io(1), outer_fiber, NULL); /* outer worker 1, still running below */
    byn_worker_start(2, 1, 64);
    byn_worker_spawn(byn_worker_io(1), short_fiber, NULL);
    byn_worker_spawn(byn_worker_compute(0), short_fiber, NULL);
    wait_ended(2);
    phase = "inner";
    byn_worker_stop();
    note(byn_worker_started(byn_worker_io(1)) ? "outer-io1-running" : "outer-io1-gone");
    __atomic_store_n(&outer_release, 1, __ATOMIC_SEQ_CST);
    wait_ended(3);
    phase = "outer";
}

static void scene_nested(void) {
    ended = 0;
    byn_worker_start(2, 0, 64);
    byn_sched_spawn(nested_driver, NULL);
    byn_sched_run();
    byn_worker_stop();
    char line[64];
    snprintf(line, sizeof line, "nested threads:%lld", (long long)byn_worker_threads());
    flush(line);
}

/* ── The abort path does not join ── */

static void sleeper(void* p) {
    (void)p;
    byn_sched_sleep(5000000000LL);
}

static void panicker(void* p) {
    (void)p;
    byn_worker_spawn(byn_worker_io(1), sleeper, NULL);
    while (!byn_worker_resident(byn_worker_io(1))) byn_sched_sleep(1000000);
    byn_sched_sleep(20000000);
    byn_panic("boom", NULL, 0);
}

static void scene_abort(void) {
    fflush(stdout);
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    pid_t pid = fork();
    if (pid == 0) {
        freopen("/dev/null", "w", stderr);
        byn_worker_start(2, 0, 64);
        byn_sched_spawn(panicker, NULL);
        byn_sched_run();
        byn_worker_stop();
        _exit(0);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    double secs = (double)(t1.tv_sec - t0.tv_sec) + (double)(t1.tv_nsec - t0.tv_nsec) / 1e9;
    printf("abort signaled:%d under-2s:%d\n", WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT, secs < 2.0);
}

int main(void) {
    byn_worker_exit_hook = on_exit_hook;
    scene_all();
    scene_nested();
    scene_abort();
    if (!failed) printf("ok\n");
    return failed;
}
