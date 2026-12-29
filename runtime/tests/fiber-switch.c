/* byn_fiber_* (spec 027 T25): two fibers ping-pong with an interleaved trace while each holds ten integers and eight
 * doubles across every switch (run.sh builds this at -O2, so they live in callee-saved registers); a fiber returns to
 * its creator mid-body, including one created by another fiber; on x86-64 each fiber keeps its own MXCSR and x87
 * rounding mode; on POSIX a write to either end of the guard page faults in a child process, the first byte above it
 * does not, and unbounded recursion on a fiber stack faults; 40 fibers created and destroyed leave 16 cached stacks.
 * Under BYN_FIBER_THREAD a fiber is a thread: no cache (every count 0), no guard address, the overflow still faults.
 * Prints the trace, the cache counts and the guard line, then "ok", else one line per failed check. */
#if !defined(_WIN32) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700 /* fork, sigaltstack under -std=c11 */
#endif
#include "bayan-rt.h"
#include <fenv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <signal.h>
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

/* ── Ping-pong with values held across switches ── */

#define ROUNDS 5

typedef struct side {
    const char* name;
    byn_fiber* other;
    int bad;
} side;

static void play(void* p) {
    side* s = p;
    volatile int64_t seed = s->name[0] * 1000;
#define V(k) (seed * ((k) + 3) + i)
    int i = 0;
    int64_t a0 = V(0), a1 = V(1), a2 = V(2), a3 = V(3), a4 = V(4), a5 = V(5), a6 = V(6), a7 = V(7), a8 = V(8), a9 = V(9);
    double d0 = V(10) * 0.25, d1 = V(11) * 0.25, d2 = V(12) * 0.25, d3 = V(13) * 0.25, d4 = V(14) * 0.25,
           d5 = V(15) * 0.25, d6 = V(16) * 0.25, d7 = V(17) * 0.25;
    for (; i < ROUNDS;) {
        char at[16];
        snprintf(at, sizeof at, "%s%d", s->name, i);
        note(at);
        byn_fiber_switch(s->other);
        if (a0 != V(0) || a1 != V(1) || a2 != V(2) || a3 != V(3) || a4 != V(4) || a5 != V(5) || a6 != V(6) ||
            a7 != V(7) || a8 != V(8) || a9 != V(9))
            s->bad++;
        if (d0 != V(10) * 0.25 || d1 != V(11) * 0.25 || d2 != V(12) * 0.25 || d3 != V(13) * 0.25 ||
            d4 != V(14) * 0.25 || d5 != V(15) * 0.25 || d6 != V(16) * 0.25 || d7 != V(17) * 0.25)
            s->bad++;
        i++;
        a0++, a1++, a2++, a3++, a4++, a5++, a6++, a7++, a8++, a9++;
        d0 += 0.25, d1 += 0.25, d2 += 0.25, d3 += 0.25, d4 += 0.25, d5 += 0.25, d6 += 0.25, d7 += 0.25;
    }
#undef V
}

/* ── Return to the creator ── */

static void inner(void* p) {
    (void)p;
    note("d0");
    byn_fiber_return();
    note("d1");
}

static void outer(void* p) {
    (void)p;
    note("c0");
    byn_fiber_return();
    byn_fiber* d = byn_fiber_create(inner, NULL);
    byn_fiber_switch(d);
    note(byn_fiber_done(d) ? "c-d-done" : "c-d-live");
    byn_fiber_switch(d);
    note(byn_fiber_done(d) ? "c-d-done" : "c-d-live");
    byn_fiber_destroy(d);
    note("c1");
}

/* ── x86-64 rounding modes ── */

#if defined(__x86_64__) || defined(_M_X64)
#if defined(__GNUC__) || defined(__clang__)
static int rounding(void) { /* MXCSR RC in bits 13-14 and x87 RC in bits 10-11, as 0-3 each, packed */
    uint32_t mxcsr;
    uint16_t cw;
    __asm__ volatile("stmxcsr %0" : "=m"(mxcsr));
    __asm__ volatile("fnstcw %0" : "=m"(cw));
    return (int)((mxcsr >> 13) & 3) * 4 + ((cw >> 10) & 3);
}
#define BYN_TEST_ROUNDING
#endif
#endif

#ifdef BYN_TEST_ROUNDING
static byn_fiber* up_fiber;
static byn_fiber* down_fiber;
static int round_bad;

static void round_up(void* p) {
    (void)p;
    fesetround(FE_UPWARD);
    int mine = rounding();
    byn_fiber_switch(down_fiber);
    if (rounding() != mine) round_bad++;
    fesetround(FE_TONEAREST);
}

static void round_down(void* p) {
    (void)p;
    if (rounding() != 0) round_bad++; /* a new fiber starts at the defaults: round to nearest in both */
    fesetround(FE_DOWNWARD);
    byn_fiber_switch(up_fiber);
}
#endif

/* ── Guard page ── */

#ifndef _WIN32
static void on_fault(int sig) {
    _exit(sig == SIGSEGV || sig == SIGBUS ? 70 : 71);
}

static void catch_faults(void) {
    static char alt[65536];
    stack_t ss = {0};
    ss.ss_sp = alt;
    ss.ss_size = sizeof alt;
    sigaltstack(&ss, NULL);
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_fault;
    sa.sa_flags = SA_ONSTACK;
    sigaction(SIGSEGV, &sa, NULL);
    sigaction(SIGBUS, &sa, NULL);
}

/* Exit status of a child running f(arg): 70 when it faulted, 0 when f returned. */
static int in_child(void (*f)(void*), void* arg) {
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        catch_faults();
        f(arg);
        _exit(0);
    }
    int st = 0;
    if (pid < 0 || waitpid(pid, &st, 0) != pid || !WIFEXITED(st)) return -1;
    return WEXITSTATUS(st);
}

#ifndef BYN_FIBER_THREAD
static void poke(void* p) {
    *(volatile char*)p = 1;
}
#endif

/* Called through a volatile pointer, so the recursion cannot become a loop. */
static int deep(int n);
static int (*volatile deep_call)(int) = deep;

static int deep(int n) {
    volatile char pad[4096];
    pad[0] = (char)n;
    pad[sizeof pad - 1] = (char)n;
    return n > 1000000 ? 0 : deep_call(n + 1) + pad[0];
}

static void deep_fiber(void* p) {
    (void)p;
#ifdef BYN_FIBER_THREAD
    catch_faults(); /* the alternate signal stack is per thread, and this fiber is a thread */
#endif
    deep(0);
}

static void overflow(void* p) {
    (void)p;
    byn_fiber* f = byn_fiber_create(deep_fiber, NULL);
    byn_fiber_switch(f);
}
#endif

static void nothing(void* p) {
    (void)p;
}

int main(void) {
    side a = {"a", NULL, 0}, b = {"b", NULL, 0};
    byn_fiber* fa = byn_fiber_create(play, &a);
    byn_fiber* fb = byn_fiber_create(play, &b);
    a.other = fb;
    b.other = fa;
    byn_fiber_switch(fa);
    if (!byn_fiber_done(fa) || byn_fiber_done(fb)) fail("ping-pong: a should be done and b not");
    if (a.bad || b.bad) fail("ping-pong: a value held across a switch changed");
    byn_fiber_destroy(fa);
    byn_fiber_destroy(fb);

    byn_fiber* c = byn_fiber_create(outer, NULL);
    byn_fiber_switch(c);
    note(byn_fiber_done(c) ? "main-c-done" : "main-c-live");
    byn_fiber_switch(c);
    note(byn_fiber_done(c) ? "main-c-done" : "main-c-live");
    byn_fiber_destroy(c);
    printf("trace%s\n", trace);

#ifdef BYN_TEST_ROUNDING
    up_fiber = byn_fiber_create(round_up, NULL);
    down_fiber = byn_fiber_create(round_down, NULL);
    byn_fiber_switch(up_fiber);
    if (round_bad || rounding() != 0) fail("rounding: a fiber's MXCSR or x87 control word leaked to another");
    byn_fiber_destroy(up_fiber);
    byn_fiber_destroy(down_fiber);
#endif

    byn_fiber* many[40];
    for (int i = 0; i < 40; i++) many[i] = byn_fiber_create(nothing, NULL);
    int empty = byn_fiber_cache_count();
    for (int i = 0; i < 40; i++) byn_fiber_switch(many[i]);
    for (int i = 0; i < 40; i++) byn_fiber_destroy(many[i]);
    int full = byn_fiber_cache_count();
    for (int i = 0; i < 16; i++) many[i] = byn_fiber_create(nothing, NULL);
    int reused = byn_fiber_cache_count();
    for (int i = 0; i < 16; i++) byn_fiber_switch(many[i]);
    for (int i = 0; i < 16; i++) byn_fiber_destroy(many[i]);
    printf("cache %d, after 40 destroyed %d, after 16 created %d, after 16 destroyed %d\n", empty, full, reused,
           byn_fiber_cache_count());

#ifdef _WIN32
    printf("guard skipped: no fork on Windows; CreateFiberEx places the stack's guard page\n");
#elif defined(BYN_FIBER_THREAD)
    byn_fiber* g = byn_fiber_create(nothing, NULL);
    if (byn_fiber_guard(g)) fail("guard: the thread backend has no guard of its own");
    int deep_rc = in_child(overflow, NULL);
    printf("guard: a thread's own, overflow %s\n", deep_rc == 70 ? "faults" : "no fault");
    byn_fiber_destroy(g);
#else
    byn_fiber* g = byn_fiber_create(nothing, NULL);
    char* guard = byn_fiber_guard(g);
    long page = sysconf(_SC_PAGESIZE);
    int low = in_child(poke, guard), high = in_child(poke, guard + page - 1), above = in_child(poke, guard + page);
    int deep_rc = in_child(overflow, NULL);
    printf("guard: first byte %s, last byte %s, byte above %s, overflow %s\n", low == 70 ? "faults" : "writable",
           high == 70 ? "faults" : "writable", above == 70 ? "faults" : "writable", deep_rc == 70 ? "faults" : "no fault");
    byn_fiber_destroy(g);
#endif

    if (!failed) printf("ok\n");
    return failed;
}
