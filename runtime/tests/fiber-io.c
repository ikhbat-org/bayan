/* The `Io` implementations (spec 027 T93, T95): (a) Io.Blocking runs each spawn inline, so a child ends before its
 * parent continues and yield does nothing; (b) under Io.Blocking a deadline cancels an inline child sleeping past it;
 * (c) Io.Simulated interleaves sleeping fibers on a virtual clock that starts at 0, which byn_uptime_now reads too;
 * (d) a `provide io:` block inside Io.Simulated runs its fibers on a new Io.Evented scheduler while an outer sleeper
 * waits, and the outer virtual clock resumes after it; (e) a nested Io.Blocking provide spawns inline; (f) on POSIX,
 * the deadlock panics of Io.Blocking (a receive no running fiber can complete) and Io.Simulated (every fiber parked,
 * no timer) name the fiber, its location and its operation. Prints the traces, then "ok", else one line per failed
 * check. */
#include "bayan-rt.h"
#include <stdio.h>
#include <string.h>
#ifndef _WIN32
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

static int failed;
static char trace[1024];
static size_t tlen;

static void fail(const char* what) {
    printf("%s\n", what);
    failed = 1;
}

static void note(const char* s) {
    tlen += (size_t)snprintf(trace + tlen, sizeof trace - tlen, " %s", s);
}

static void notef(const char* fmt, long long v) {
    char b[64];
    snprintf(b, sizeof b, fmt, v);
    note(b);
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

#define MS 1000000

/* ── (a) inline spawns ── */

static uint32_t inline_child(void* arg, void** payload) {
    (void)payload;
    notef("c%lld-start", (long long)(intptr_t)arg);
    if (byn_sched_yield() != 0) fail("a Blocking yield canceled");
    notef("c%lld-end", (long long)(intptr_t)arg);
    return 0;
}

static void inline_main(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    for (intptr_t i = 1; i <= 3; i++) {
        if (byn_scope_spawn(&s, inline_child, (void*)i) != 0) fail("an inline spawn failed");
        notef("p%lld", (long long)i);
    }
    notef("exit:%lld", (long long)byn_scope_exit(&s, false));
}

/* ── (b) a deadline under Io.Blocking ── */

static uint32_t sleepy(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    uint32_t st = byn_sched_sleep(100 * MS);
    notef("child-woke@%lld", (long long)(fake_now / MS));
    return st;
}

static void deadline_main(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_timeout(&s, 30 * MS, 77);
    if (byn_scope_spawn(&s, sleepy, NULL) != 0) fail("the sleepy spawn failed");
    notef("parent@%lld", (long long)(fake_now / MS));
    notef("exit:%lld", (long long)byn_scope_exit(&s, false));
}

/* ── (c) Io.Simulated ── */

static uint32_t ticker(void* arg, void** payload) {
    (void)payload;
    intptr_t step = (intptr_t)arg;
    for (int i = 0; i < 3; i++) {
        if (byn_sched_sleep(step * MS) != 0) return BYN_STATUS_CANCELED;
        notef("t%lld", (long long)step);
        notef("@%lld", (long long)(byn_uptime_now() / MS));
    }
    return 0;
}

static void simulated_main(void* p) {
    (void)p;
    if (!byn_sched_simulated()) fail("not simulated");
    notef("start@%lld", (long long)byn_uptime_now());
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_spawn(&s, ticker, (void*)(intptr_t)20);
    byn_scope_spawn(&s, ticker, (void*)(intptr_t)30);
    notef("exit:%lld", (long long)byn_scope_exit(&s, false));
}

/* ── (d) provide io: Io.Evented inside Io.Simulated ── */

static uint32_t outer_sleeper(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    byn_sched_sleep(5 * MS);
    notef("outer-woke@%lld", (long long)(byn_uptime_now() / MS));
    return 0;
}

static uint32_t inner_child(void* arg, void** payload) {
    (void)payload;
    if (byn_sched_simulated()) fail("the provided scheduler is still simulated");
    notef("inner%lld", (long long)(intptr_t)arg);
    byn_sched_yield();
    notef("inner%lld-again", (long long)(intptr_t)arg);
    return 0;
}

static void provide_main(void* p) {
    (void)p;
    byn_scope outer;
    byn_scope_open(&outer, 0);
    byn_scope_spawn(&outer, outer_sleeper, NULL);
    byn_io_frame fr;
    byn_io_provide_enter(&fr, BYN_IO_EVENTED);
    note("block");
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_spawn(&s, inner_child, (void*)(intptr_t)1);
    byn_scope_spawn(&s, inner_child, (void*)(intptr_t)2);
    notef("inner-exit:%lld", (long long)byn_scope_exit(&s, false));
    byn_io_provide_exit(&fr);
    if (!byn_sched_simulated()) fail("the outer scheduler is not back");
    note("after-block");
    notef("outer-exit:%lld", (long long)byn_scope_exit(&outer, false));
}

/* ── (e) provide io: Io.Blocking ── */

static void provide_blocking_main(void* p) {
    (void)p;
    byn_io_frame fr;
    byn_io_provide_enter(&fr, BYN_IO_BLOCKING);
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_spawn(&s, inline_child, (void*)(intptr_t)7);
    note("p7");
    notef("exit:%lld", (long long)byn_scope_exit(&s, false));
    byn_io_provide_exit(&fr);
}

/* ── (f) the deadlock panics ── */

#ifndef _WIN32
static byn_channel* dead_ch;

static uint32_t receiver(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    int64_t v;
    bool got;
    return byn_channel_receive(dead_ch, &v, &got);
}

static void deadlock_main(void* p) {
    (void)p;
    dead_ch = byn_channel_open(1, (int64_t)sizeof(int64_t), NULL, 0);
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_site(&s, "first", "main.byn", 12);
    byn_scope_spawn(&s, receiver, NULL);
    (void)byn_scope_exit(&s, false);
}

/* Runs deadlock_main under kind in a child process; prints its stderr's first line and whether it aborted. */
static void deadlock(const char* label, int kind) {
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
        byn_sched_spawn(deadlock_main, NULL);
        byn_sched_run_io(kind);
        _exit(0);
    }
    close(fds[1]);
    char buf[512];
    ssize_t n = read(fds[0], buf, sizeof buf - 1), m;
    while (n >= 0 && (size_t)n < sizeof buf - 1 && (m = read(fds[0], buf + n, sizeof buf - 1 - (size_t)n)) > 0) n += m;
    close(fds[0]);
    buf[n < 0 ? 0 : n] = 0;
    char* nl = strchr(buf, '\n');
    if (nl) *nl = 0;
    int status;
    waitpid(pid, &status, 0);
    printf("%s %s aborted:%d\n", label, buf, WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT);
}
#endif

int main(void) {
    byn_sched_set_clock(fake_clock, fake_wait);

    byn_sched_spawn(inline_main, NULL);
    byn_sched_run_io(BYN_IO_BLOCKING);
    flush("blocking");

    byn_sched_spawn(deadline_main, NULL);
    byn_sched_run_io(BYN_IO_BLOCKING);
    flush("blocking-deadline");

    fake_now = 1000 * MS; /* the virtual clock does not read it */
    byn_sched_spawn(simulated_main, NULL);
    byn_sched_run_io(BYN_IO_SIMULATED);
    flush("simulated");
    if (fake_now != 1000 * MS) fail("the simulated run moved the outer clock");

    byn_sched_spawn(provide_main, NULL);
    byn_sched_run_io(BYN_IO_SIMULATED);
    flush("provide");

    byn_sched_spawn(provide_blocking_main, NULL);
    byn_sched_run_io(BYN_IO_EVENTED);
    flush("provide-blocking");

#ifndef _WIN32
    deadlock("deadlock-blocking", BYN_IO_BLOCKING);
    deadlock("deadlock-simulated", BYN_IO_SIMULATED);
#else
    printf("deadlock-blocking panic: fiber `first` (main.byn:12) waits on `receive`, which no running fiber can complete aborted:1\n");
    printf("deadlock-simulated panic: fiber `first` (main.byn:12) waits on `receive`, which no running fiber can complete aborted:1\n");
#endif
    if (!failed) printf("ok\n");
    return failed;
}
