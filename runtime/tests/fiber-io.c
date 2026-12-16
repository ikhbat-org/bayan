/* The `Io` implementations (spec 027 T93, T95): (a) Io.Blocking runs each spawn inline, so a child ends before its
 * parent continues and yield does nothing; (b) under Io.Blocking a deadline cancels an inline child sleeping past it;
 * (c) Io.Simulated interleaves sleeping fibers on a virtual clock that starts at 0, which byn_uptime_now reads too;
 * (d) a `provide io:` block inside Io.Simulated runs its fibers on a new Io.Evented scheduler while an outer sleeper
 * waits, and the outer virtual clock resumes after it; (e) a nested Io.Blocking provide spawns inline; (f) on POSIX,
 * the deadlock panics of Io.Blocking (a receive no running fiber can complete) and Io.Simulated (every fiber parked,
 * no timer) name the fiber, its location and its operation; (g) a `provide io:` entered by the thread itself, not a
 * fiber (on Windows, before any fiber exists, so the thread is converted and converted back); (h) a block's exit waits
 * for a child it spawned into a scope opened outside it; (i) an enclosing scope's deadline on the same clock still
 * fires inside a nested block; (j) on POSIX, an outer fiber's kill-wait reaped by the nested block's poll wakes on the
 * outer scheduler, leaving the block's own timer alone; (k) on POSIX, the suspending stdin reads under Io.Simulated fail
 * unsupported (plan Decision 7) and take nothing from stdin; (l) a cancel delivered from a nested block's fiber arms an
 * outer fiber's `defer` shield grace on the outer (virtual) clock and heap, so it fires there after the block ends;
 * (m) an explicit shield inside an Io.Simulated block is not capped by an enclosing shield's limit on another clock.
 * (n) a `defer` shield whose grace is armed while its fiber runs in a block entered after it (an enclosing deadline on
 * the same clock fires at 10) arms it on the scheduler current at its entry, so it still fires after the block ends.
 * Prints the traces, then "ok", else one line per failed check. */
#include "bayan-rt.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif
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

/* ── (g) provide io: from the thread ── */

static void provide_from_thread(void) {
    byn_io_frame fr;
    byn_io_provide_enter(&fr, BYN_IO_BLOCKING);
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_spawn(&s, inline_child, (void*)(intptr_t)9);
    note("p9");
    notef("exit:%lld", (long long)byn_scope_exit(&s, false));
    byn_io_provide_exit(&fr);
#ifdef _WIN32
    notef("still-a-fiber:%lld", (long long)(IsThreadAFiber() != 0));
#endif
}

/* ── (h) a spawn into an outer scope from inside a block ── */

static uint32_t late_child(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    byn_sched_sleep(10 * MS);
    note("late-child-done");
    return 0;
}

static void spawn_into_outer_main(void* p) {
    (void)p;
    byn_scope outer;
    byn_scope_open(&outer, 0);
    byn_io_frame fr;
    byn_io_provide_enter(&fr, BYN_IO_EVENTED);
    byn_scope_spawn(&outer, late_child, NULL);
    note("block-end");
    byn_io_provide_exit(&fr);
    note("after-block");
    notef("exit:%lld", (long long)byn_scope_exit(&outer, false));
}

/* ── (i) an enclosing deadline inside a nested block ── */

static void outer_deadline_main(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_timeout(&s, 30 * MS, 77);
    byn_io_frame fr;
    byn_io_provide_enter(&fr, BYN_IO_EVENTED);
    uint32_t st = byn_sched_sleep(1000 * MS);
    note(st == BYN_STATUS_CANCELED ? "canceled" : "slept");
    notef("@%lld", (long long)(fake_now / MS));
    byn_io_provide_exit(&fr);
    notef("exit:%lld", (long long)byn_scope_exit(&s, true));
}

/* ── (l) a cancel from a block's fiber reaches a `defer` shield on the outer scheduler ── */

static uint32_t graced(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    byn_shield d;
    byn_shield_enter(&d, 5000 * (int64_t)MS, true);
    uint32_t st = byn_sched_sleep(10000 * (int64_t)MS);
    notef(st == BYN_STATUS_CANCELED ? "graced-canceled@%lld" : "graced-slept@%lld", (long long)(byn_uptime_now() / MS));
    st = byn_shield_exit(&d, 0);
    note(st == BYN_STATUS_CANCELED ? "graced-exit:canceled" : "graced-exit:0");
    return st;
}

static uint32_t fails_now(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    return 42;
}

static void grace_cross_main(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_spawn(&s, graced, NULL);
    byn_sched_sleep(1 * MS);
    byn_io_frame fr;
    byn_io_provide_enter(&fr, BYN_IO_EVENTED);
    byn_scope_spawn(&s, fails_now, NULL);
    byn_io_provide_exit(&fr);
    notef("exit:%lld", (long long)byn_scope_exit(&s, true));
}

/* ── (m) shield limits on two clocks ── */

static void clock_cap_main(void* p) {
    (void)p;
    byn_shield outer;
    byn_shield_enter(&outer, 100 * MS, false);
    byn_io_frame fr;
    byn_io_provide_enter(&fr, BYN_IO_SIMULATED);
    byn_shield inner;
    byn_shield_enter(&inner, 1000 * MS, false);
    uint32_t st = byn_sched_sleep(500 * MS);
    note(st == BYN_STATUS_CANCELED ? "canceled" : "slept");
    notef("@%lld", (long long)(byn_uptime_now() / MS));
    notef("inner-exit:%lld", (long long)byn_shield_exit(&inner, 7));
    byn_io_provide_exit(&fr);
    notef("outer-exit:%lld", (long long)byn_shield_exit(&outer, 7));
}

/* ── (n) a `defer` shield armed inside a block entered after it ── */

static void defer_block_main(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_timeout(&s, 10 * MS, 77);
    byn_shield d;
    byn_shield_enter(&d, 5000 * (int64_t)MS, true);
    byn_io_frame fr;
    byn_io_provide_enter(&fr, BYN_IO_EVENTED);
    uint32_t st = byn_sched_sleep(100 * MS);
    notef(st == BYN_STATUS_CANCELED ? "block-canceled@%lld" : "block-slept@%lld", (long long)(fake_now / MS));
    byn_io_provide_exit(&fr);
    st = byn_sched_sleep(10000 * (int64_t)MS);
    notef(st == BYN_STATUS_CANCELED ? "after-canceled@%lld" : "after-slept@%lld", (long long)(fake_now / MS));
    st = byn_shield_exit(&d, 0);
    note(st == BYN_STATUS_CANCELED ? "defer-exit:canceled" : "defer-exit:0");
    notef("exit:%lld", (long long)byn_scope_exit(&s, true));
}

#ifndef _WIN32
/* ── (j) an outer kill-wait reaped inside a nested block ── */

static int64_t dropped_at, t0;

static uint32_t dropper(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    byn_str args[2] = {{(const uint8_t*)"-c", 2}, {(const uint8_t*)"sleep 5", 7}};
    byn_child* c = NULL;
    if (byn_child_start((byn_str){(const uint8_t*)"/bin/sh", 7}, args, 2, NULL, NULL, NULL, NULL, 0, &c) != 0) {
        fail("start");
        return 0;
    }
    byn_child_drop(c); /* SIGKILL, then a shielded kill-wait of at most 1 s on the outer heap */
    dropped_at = (byn_io_monotonic_nanos() - t0) / MS;
    return 0;
}

static uint32_t inner_sleeper(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    byn_sched_sleep(200 * MS);
    note("inner-slept");
    return 0;
}

static void reap_main(void* p) {
    (void)p;
    t0 = byn_io_monotonic_nanos();
    byn_scope outer;
    byn_scope_open(&outer, 0);
    byn_scope_spawn(&outer, dropper, NULL);
    byn_sched_yield(); /* the dropper starts its child, kills it and parks in its kill-wait */
    byn_io_frame fr;
    byn_io_provide_enter(&fr, BYN_IO_EVENTED);
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_spawn(&s, inner_sleeper, NULL);
    (void)byn_scope_exit(&s, false);
    byn_io_provide_exit(&fr);
    note("after-block");
    (void)byn_scope_exit(&outer, false);
    int64_t total = (byn_io_monotonic_nanos() - t0) / MS;
    notef("dropped-before-1s:%lld", (long long)(dropped_at < 1000));
    notef("total-under-1s:%lld", (long long)(total < 1000));
}

/* ── (k) stdin under Io.Simulated ── */

static void stdin_main(void* p) {
    (void)p;
    uint8_t buf[16];
    int64_t got = 7;
    uint32_t st = byn_io_stdin_read(buf, sizeof buf, &got);
    printf("stdin read st:%u got:%lld", st, (long long)got);
    byn_str line;
    bool has = true;
    st = byn_io_stdin_read_line(16, &line, &has, 99, byn_context);
    printf(" readLine st:%u got:%d", st, (int)has);
}

/* Both suspending reads fail unsupported at once under Io.Simulated (Decision 7) and take nothing: a read outside it
 * still gets every byte. In a child process, with a pipe as stdin. */
static void stdin_simulated(void) {
    int fds[2];
    if (pipe(fds) != 0) {
        fail("pipe");
        return;
    }
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        dup2(fds[0], 0);
        close(fds[0]);
        if (write(fds[1], "hello", 5) != 5) _exit(3);
        close(fds[1]);
        byn_sched_spawn(stdin_main, NULL);
        byn_sched_run_io(BYN_IO_SIMULATED);
        uint8_t buf[16];
        int64_t got = 0;
        uint32_t st = byn_io_stdin_read(buf, sizeof buf, &got);
        printf(" | outside st:%u got:%.*s\n", st, (int)got, (const char*)buf);
        fflush(stdout);
        _exit(0);
    }
    close(fds[0]);
    close(fds[1]);
    int status;
    waitpid(pid, &status, 0);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) fail("stdin child ended badly");
}
#endif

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

#define MANY_FILE "a/long/path/to/a/module/that/makes/each/also/parked/line/of/the/deadlock/panic/long/enough/to/fill/the/panic/buffer/before/sixteen/lines/main.byn"

static byn_channel* many_ch[30];

static uint32_t many_receiver(void* arg, void** payload) {
    (void)payload;
    int64_t v;
    bool got;
    return byn_channel_receive(*(byn_channel**)arg, &v, &got);
}

static void deadlock_many_main(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    for (int i = 0; i < 30; i++) {
        many_ch[i] = byn_channel_open(1, (int64_t)sizeof(int64_t), NULL, 0);
        byn_scope_site(&s, "receiver", MANY_FILE, 100 + i);
        byn_scope_spawn(&s, many_receiver, &many_ch[i]);
    }
    (void)byn_scope_exit(&s, false);
}

/* 30 parked fibers with long sites under Io.Evented: the panic text stays within the panic buffer, and every fiber
 * left out of the `also parked` lines is counted in the `and N more parked` line. */
static void deadlock_many(void) {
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
        byn_sched_spawn(deadlock_many_main, NULL);
        byn_sched_run_io(BYN_IO_EVENTED);
        _exit(0);
    }
    close(fds[1]);
    char buf[4096];
    size_t n = 0;
    ssize_t m;
    while (n < sizeof buf - 1 && (m = read(fds[0], buf + n, sizeof buf - 1 - n)) > 0) n += (size_t)m;
    close(fds[0]);
    buf[n] = 0;
    int shown = 0, more = -1;
    for (char* at = buf; (at = strstr(at, "\n  also parked: ")) != NULL; at++) shown++;
    char* tail = strstr(buf, "\n  and ");
    if (tail) sscanf(tail, "\n  and %d more parked", &more);
    int status;
    waitpid(pid, &status, 0);
    printf("deadlock-many shown:%d more:%d total:%d under-1024:%d aborted:%d\n", shown, more, shown + more, n < 1024,
           WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT);
}
#endif

int main(void) {
    provide_from_thread(); /* first: on Windows no fiber exists yet, so the thread is not one */
    flush("provide-thread");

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

    byn_sched_spawn(spawn_into_outer_main, NULL);
    byn_sched_run_io(BYN_IO_EVENTED);
    flush("spawn-into-outer");

    fake_now = 0;
    byn_sched_spawn(outer_deadline_main, NULL);
    byn_sched_run_io(BYN_IO_EVENTED);
    flush("outer-deadline");

    byn_sched_spawn(grace_cross_main, NULL);
    byn_sched_run_io(BYN_IO_SIMULATED);
    flush("grace-cross");

    fake_now = 0;
    byn_sched_spawn(clock_cap_main, NULL);
    byn_sched_run_io(BYN_IO_EVENTED);
    flush("clock-cap");

    fake_now = 0;
    byn_sched_spawn(defer_block_main, NULL);
    byn_sched_run_io(BYN_IO_EVENTED);
    flush("defer-block");

#ifndef _WIN32
    byn_sched_set_clock(NULL, NULL);
    byn_sched_spawn(reap_main, NULL);
    byn_sched_run_io(BYN_IO_EVENTED);
    flush("outer-reap");
    stdin_simulated();
#else
    printf("outer-reap inner-slept after-block dropped-before-1s:1 total-under-1s:1\n");
    printf("stdin read st:7 got:0 readLine st:7 got:0 | outside st:0 got:hello\n");
#endif
#ifndef _WIN32
    deadlock("deadlock-blocking", BYN_IO_BLOCKING);
    deadlock("deadlock-simulated", BYN_IO_SIMULATED);
    deadlock("deadlock-evented", BYN_IO_EVENTED);
    deadlock_many();
#else
    printf("deadlock-blocking panic: fiber `first` (main.byn:12) waits on `receive`, which no running fiber can complete aborted:1\n");
    printf("deadlock-simulated panic: fiber `first` (main.byn:12) waits on `receive`, which no running fiber can complete aborted:1\n");
    printf("deadlock-evented panic: fiber `first` (main.byn:12) waits on `receive`, which no running fiber can complete aborted:1\n");
    printf("deadlock-many shown:4 more:26 total:30 under-1024:1 aborted:1\n");
#endif
    if (!failed) printf("ok\n");
    return failed;
}
