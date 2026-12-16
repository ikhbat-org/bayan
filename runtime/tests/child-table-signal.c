/* Children on several workers (spec 027 T213, plan P7; POSIX). A forked program runs a worker set of three I/O
 * workers and starts one streamed child on each (`exec sleep 30`, holding a pipe this process reads, whose end of
 * stream says every child is gone); the process's child table then holds all three. Then:
 *   abort: a panic on worker 0 kills the children started on workers 1 and 2 too (byn_kill_all_children reads the
 *          slot table), and the program aborts;
 *   term:  SIGTERM sent to the program is forwarded to all three, and it dies of SIGTERM with no notice;
 *   notice: the child on worker 2 ignores SIGTERM: the dying program's notice names it and its program, then the
 *          driver kills it.
 * Then, in this process: three children that exit at once, leaving a grandchild that holds their pipes for 2 s, each
 * waited for by a fiber on its own worker: SIGCHLD, handled on worker 0, writes every worker's wake pipe, and each
 * worker reaps its own child well before the pipes hang up. Prints one line per case,
 * then "ok". An alarm ends a hung wait. */
#if defined(__linux__) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700
#endif
#include "bayan-rt.h"
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static int failed;

static byn_str S(const char* s) {
    return (byn_str){(const uint8_t*)s, (int64_t)strlen(s)};
}

static int64_t load(int64_t* p) {
    return __atomic_load_n(p, __ATOMIC_SEQ_CST);
}

/* ── The forked program ── */

static int ready_fd;
static int keep_write;
static int64_t started;
static int mode; /* 0 abort, 1 term, 2 notice */

static void starter(void* p) {
    const char* script = mode == 2 && (intptr_t)p == 2 ? "trap '' TERM; exec sleep 30" : "exec sleep 30";
    byn_str args[2] = {S("-c"), S(script)};
    byn_child* c = NULL;
    if (byn_child_start(S("/bin/sh"), args, 2, NULL, NULL, NULL, NULL, 0, &c) != 0) _exit(3);
    char at[24];
    int k = snprintf(at, sizeof at, "%d %lld\n", (int)(intptr_t)p, (long long)byn_child_pid(c));
    (void)!write(ready_fd, at, (size_t)k);
    __atomic_add_fetch(&started, 1, __ATOMIC_SEQ_CST);
    byn_sched_sleep(30000000000LL); /* keeps c alive (never dropped) until the program ends */
}

static void driver(void* p) {
    (void)p;
    byn_worker_spawn(byn_worker_io(1), starter, (void*)(intptr_t)1);
    byn_worker_spawn(byn_worker_io(2), starter, (void*)(intptr_t)2);
    byn_sched_spawn(starter, (void*)(intptr_t)0);
    while (load(&started) < 3) byn_sched_sleep(1000000);
    close(keep_write); /* only the children hold it now */
    byn_sched_sleep(50000000); /* each shell has exec'd sleep (and the third set its trap) */
    char at[32];
    int k = snprintf(at, sizeof at, "slots %lld\n", (long long)byn_child_slot_count());
    (void)!write(ready_fd, at, (size_t)k);
    if (mode == 0) byn_panic("boom", NULL, 0);
    byn_sched_sleep(30000000000LL);
}

static void program(int m, int ready, int keep) {
    mode = m;
    ready_fd = ready;
    keep_write = keep;
    byn_worker_start(3, 0, 64);
    byn_sched_spawn(driver, NULL);
    byn_sched_run();
    _exit(0);
}

/* Replaces each decimal run equal to one of the pids by <child>, newlines by |. */
static void mask(const char* text, const int* pids, int n, char* out, size_t cap) {
    size_t o = 0;
    for (const char* p = text; *p && o + 8 < cap;) {
        if (*p >= '0' && *p <= '9') {
            char* end;
            long v = strtol(p, &end, 10);
            bool hit = false;
            for (int i = 0; i < n; i++) hit |= v == pids[i];
            if (hit) o += (size_t)snprintf(out + o, cap - o, "<child>");
            else o += (size_t)snprintf(out + o, cap - o, "%.*s", (int)(end - p), p);
            p = end;
        } else out[o++] = *p == '\n' ? '|' : *p, p++;
    }
    out[o] = 0;
}

static void one(const char* name, int m) {
    int keep[2], ready[2], err[2];
    if (pipe(keep) != 0 || pipe(ready) != 0 || pipe(err) != 0) exit(2);
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        close(keep[0]);
        close(ready[0]);
        close(err[0]);
        dup2(err[1], 2);
        close(err[1]);
        program(m, ready[1], keep[1]);
    }
    close(keep[1]);
    close(ready[1]);
    close(err[1]);
    /* "<worker> <pid>" three times, then "slots <n>" */
    char text[256];
    size_t got = 0;
    ssize_t r;
    int pids[3] = {0, 0, 0};
    long slots = -1;
    while (got < sizeof text - 1 && (r = read(ready[0], text + got, sizeof text - 1 - got)) > 0) {
        got += (size_t)r;
        text[got] = 0;
        if (strstr(text, "slots ")) {
            if (strchr(strstr(text, "slots "), '\n')) break;
        }
    }
    text[got] = 0;
    for (char* line = strtok(text, "\n"); line; line = strtok(NULL, "\n")) {
        int w;
        long v;
        if (sscanf(line, "slots %ld", &slots) == 1) continue;
        if (sscanf(line, "%d %ld", &w, &v) == 2 && w >= 0 && w < 3) pids[w] = (int)v;
    }
    if (m != 0) kill(pid, SIGTERM);
    int status;
    waitpid(pid, &status, 0);
    char errs[1024];
    got = 0;
    while ((r = read(err[0], errs + got, sizeof errs - 1 - got)) > 0) got += (size_t)r;
    errs[got] = 0;
    close(err[0]);
    close(ready[0]);
    char notice[1024] = "";
    if (m != 0) mask(errs, pids, 3, notice, sizeof notice);
    if (m == 2 && pids[2] > 0 && kill(pids[2], 0) == 0) kill(pids[2], SIGKILL); /* the child the notice named */
    struct pollfd pf = {keep[0], POLLIN, 0};
    char b;
    bool gone = poll(&pf, 1, 3000) == 1 && read(keep[0], &b, 1) == 0;
    close(keep[0]);
    int want = m == 0 ? SIGABRT : SIGTERM;
    bool died = WIFSIGNALED(status) && WTERMSIG(status) == want;
    printf("%s slots:%ld died:%s children-gone:%s notice:%s\n", name, slots, died ? "yes" : "no", gone ? "yes" : "no",
           *notice ? notice : "none");
    if (!died || !gone || slots != 3) failed = 1;
}

/* ── Each worker reaps its own child ── */

static int64_t reaped[3];
static int64_t slow[3];

/* The child exits at once but leaves a grandchild holding its pipes for 2 s, so only SIGCHLD (not a hang-up) can tell
 * its worker it exited. */
static void exiter(void* p) {
    int k = (int)(intptr_t)p;
    char script[48];
    snprintf(script, sizeof script, "sleep 2 & exit %d", k + 3);
    int64_t t0 = byn_io_monotonic_nanos();
    byn_str args[2] = {S("-c"), S(script)};
    byn_child* c = NULL;
    if (byn_child_start(S("/bin/sh"), args, 2, NULL, NULL, NULL, NULL, 0, &c) != 0) return;
    int32_t code = -1;
    int64_t detail = 0;
    uint32_t st = byn_child_wait(c, &code, &detail);
    __atomic_store_n(&slow[k], byn_io_monotonic_nanos() - t0 > 1000000000LL, __ATOMIC_SEQ_CST);
    __atomic_store_n(&reaped[k], st == 0 ? code : -100, __ATOMIC_SEQ_CST);
}

static void reap_driver(void* p) {
    (void)p;
    for (int k = 0; k < 3; k++) reaped[k] = -1;
    byn_worker_spawn(byn_worker_io(1), exiter, (void*)(intptr_t)1);
    byn_worker_spawn(byn_worker_io(2), exiter, (void*)(intptr_t)2);
    exiter((void*)(intptr_t)0);
    for (int i = 0; i < 5000 && (load(&reaped[1]) < 0 || load(&reaped[2]) < 0); i++) byn_sched_sleep(1000000);
}

static void reap_case(void) {
    byn_worker_start(3, 0, 64);
    byn_sched_spawn(reap_driver, NULL);
    byn_sched_run();
    byn_worker_stop();
    printf("reap codes %lld %lld %lld under-1s:%d slots-left:%lld\n", (long long)reaped[0], (long long)reaped[1],
           (long long)reaped[2], !slow[0] && !slow[1] && !slow[2], (long long)byn_child_slot_count());
    if (reaped[0] != 3 || reaped[1] != 4 || reaped[2] != 5 || slow[0] || slow[1] || slow[2]) failed = 1;
}

int main(void) {
    alarm(60);
    one("abort", 0);
    one("term", 1);
    one("notice", 2);
    reap_case();
    if (!failed) printf("ok\n");
    return failed;
}
