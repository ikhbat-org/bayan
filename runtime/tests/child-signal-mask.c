/* Fatal-signal masking around child reaping, handler sa_mask, and live-list link/unlink (POSIX).
 * Interposes waitpid and sigprocmask via dlsym(RTLD_NEXT, ...) to verify:
 *   1. waitpid in byn_child_wait (non-sched), byn_child_drop (non-sched), and byn_loop_reap (sched) runs with all
 *      four fatal signals (SIGINT, SIGTERM, SIGHUP, SIGQUIT) blocked, and unblocks them afterwards.
 *   2. byn_child_fatal_on sets all four fatal signals in sa.sa_mask for each installed handler.
 *   3. byn_child_link (on posix_spawn start) and byn_child_unlink (on free of an already-reaped child) each block all
 *      four fatal signals with pthread_sigmask.
 * Prints one line per check, then "ok". */
#define _DARWIN_C_SOURCE
#define _GNU_SOURCE
#include "bayan-rt.h"
#include <dlfcn.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static int failed;
static const int fatal_sigs[] = {SIGINT, SIGTERM, SIGHUP, SIGQUIT};

static int (*real_sigprocmask)(int, const sigset_t*, sigset_t*);
static pid_t (*real_waitpid)(pid_t, int*, int);
static int (*real_kill)(pid_t, int);

static bool all_fatal_in(const sigset_t* set) {
    for (size_t i = 0; i < sizeof fatal_sigs / sizeof fatal_sigs[0]; i++)
        if (!sigismember(set, fatal_sigs[i])) return false;
    return true;
}

static bool any_fatal_in(const sigset_t* set) {
    for (size_t i = 0; i < sizeof fatal_sigs / sizeof fatal_sigs[0]; i++)
        if (sigismember(set, fatal_sigs[i])) return true;
    return false;
}

static int wp_calls;
static int wp_unmasked;
static int block_calls;
static int delay_one_waitpid;
static volatile sig_atomic_t reap_signal_armed;
static volatile sig_atomic_t reap_signal_reaped;
static pid_t reap_signal_pid;
static pid_t sched_reap_pid;
static int sched_reaped;

int kill(pid_t pid, int sig) {
    if (!real_kill)
        real_kill = (int (*)(pid_t, int))dlsym(RTLD_NEXT, "kill");
    if (reap_signal_reaped && pid == reap_signal_pid) _exit(42);
    return real_kill(pid, sig);
}

int sigprocmask(int how, const sigset_t* set, sigset_t* oldset) {
    if (!real_sigprocmask)
        real_sigprocmask = (int (*)(int, const sigset_t*, sigset_t*))dlsym(RTLD_NEXT, "sigprocmask");
    if (how == SIG_BLOCK && set && all_fatal_in(set)) block_calls++;
    return real_sigprocmask(how, set, oldset);
}

/* byn_child_fatal_block uses pthread_sigmask (macOS's sigprocmask sets every thread's mask). */
static int (*real_pthread_sigmask)(int, const sigset_t*, sigset_t*);

int pthread_sigmask(int how, const sigset_t* set, sigset_t* oldset) {
    if (!real_pthread_sigmask)
        real_pthread_sigmask = (int (*)(int, const sigset_t*, sigset_t*))dlsym(RTLD_NEXT, "pthread_sigmask");
    if (how == SIG_BLOCK && set && all_fatal_in(set)) block_calls++;
    return real_pthread_sigmask(how, set, oldset);
}

pid_t waitpid(pid_t pid, int* status, int options) {
    if (!real_waitpid)
        real_waitpid = (pid_t (*)(pid_t, int*, int))dlsym(RTLD_NEXT, "waitpid");
    if (!real_sigprocmask)
        real_sigprocmask = (int (*)(int, const sigset_t*, sigset_t*))dlsym(RTLD_NEXT, "sigprocmask");
    sigset_t cur;
    real_sigprocmask(SIG_SETMASK, NULL, &cur);
    wp_calls++;
    if (!all_fatal_in(&cur)) wp_unmasked++;
    if (delay_one_waitpid) {
        delay_one_waitpid = 0;
        return 0;
    }
    pid_t r = real_waitpid(pid, status, options);
    if (sched_reap_pid && r == sched_reap_pid) sched_reaped = 1;
    if (reap_signal_armed && r == reap_signal_pid) {
        reap_signal_armed = 0;
        reap_signal_reaped = 1;
        real_kill(getpid(), SIGTERM);
    }
    return r;
}

static byn_str S(const char* s) {
    return (byn_str){(const uint8_t*)s, (int64_t)strlen(s)};
}

static byn_child* sh(const char* script) {
    byn_str args[2] = {S("-c"), S(script)};
    byn_child* c = NULL;
    if (byn_child_start(S("/bin/sh"), args, 2, NULL, NULL, NULL, NULL, 0, &c) != 0) {
        printf("FAIL start %s\n", script);
        exit(1);
    }
    return c;
}

static bool fatal_clear(void) {
    sigset_t cur;
    real_sigprocmask(SIG_SETMASK, NULL, &cur);
    return !any_fatal_in(&cur);
}

static int sched_reap_ok;
static int unlink_blocks;
static byn_child* wake_blocking_child;
static int wake_sched_done;

static void wake_sched_fiber(void* p) {
    (void)p;
    byn_child* sc = sh("sleep 0.03");
    int32_t code = -1;
    int64_t detail = 0;
    if (byn_child_wait(sc, &code, &detail) == 0 && code == 0) wake_sched_done = 1;
}

static void wake_blocking_fiber(void* p) {
    (void)p;
    int64_t until = byn_io_monotonic_nanos() + 150000000LL;
    while (byn_io_monotonic_nanos() < until) (void)poll(NULL, 0, 10);
    /* both children have exited; their SIGCHLD wake bytes sit in byn_loop_wake[0] */
    delay_one_waitpid = 1; /* reproduce the child exiting between WNOHANG waitpid and poll */
    int32_t code = -1;
    int64_t detail = 0;
    byn_child_wait(wake_blocking_child, &code, &detail);
}

/* Blocking byn_child_wait must not drain byn_loop_wake[0], or a fiber parked on another child that exited during the
 * blocking wait loses its wake byte and hangs in byn_loop_poll(-1). */
static bool test_wake_pipe(void) {
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        alarm(3);
        wake_blocking_child = sh("exit 0");
        byn_sched_spawn(wake_sched_fiber, NULL);
        byn_sched_spawn(wake_blocking_fiber, NULL);
        byn_sched_run();
        _exit(wake_sched_done ? 0 : 1);
    }
    int status = 0;
    while (real_waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

/* A fatal signal becoming pending while waitpid reaps the child is delivered right when byn_child_fatal_restore
 * unblocks it, before byn_child_free unlinks the child. c->reaped = true must prevent byn_child_on_fatal from
 * forwarding SIGTERM to the already-reaped pid. */
static bool test_reaped_signal(bool use_drop) {
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        alarm(5);
        byn_child* c = sh("exit 0");
        reap_signal_pid = (pid_t)byn_child_pid(c);
        reap_signal_reaped = 0;
        reap_signal_armed = 1;
        if (use_drop) {
            byn_child_drop(c);
        } else {
            int32_t code = -1;
            int64_t detail = 0;
            byn_child_wait(c, &code, &detail);
        }
        _exit(99);
    }
    int status = 0;
    while (real_waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    return WIFSIGNALED(status) && WTERMSIG(status) == SIGTERM;
}

static void sched_case(void* p) {
    (void)p;
    byn_child* c = sh("sleep 0.3; exit 0");
    sched_reap_pid = (pid_t)byn_child_pid(c);
    sched_reaped = 0;
    wp_calls = wp_unmasked = 0;
    int64_t deadline = byn_io_monotonic_nanos() + 5000000000LL;
    while (!sched_reaped && byn_io_monotonic_nanos() < deadline)
        byn_sched_sleep(10000000); /* wait until the event loop reaps the child */
    sched_reap_pid = 0;
    sched_reap_ok = sched_reaped && wp_calls > 0 && wp_unmasked == 0 && fatal_clear();
    block_calls = 0;
    int32_t code = -1;
    int64_t detail = 0;
    byn_child_wait(c, &code, &detail); /* already reaped: only byn_child_unlink blocks fatal signals */
    unlink_blocks = block_calls;
}

int main(void) {
    alarm(30);
    real_sigprocmask = (int (*)(int, const sigset_t*, sigset_t*))dlsym(RTLD_NEXT, "sigprocmask");
    real_waitpid = (pid_t (*)(pid_t, int*, int))dlsym(RTLD_NEXT, "waitpid");
    real_kill = (int (*)(pid_t, int))dlsym(RTLD_NEXT, "kill");
    for (size_t i = 0; i < sizeof fatal_sigs / sizeof fatal_sigs[0]; i++) signal(fatal_sigs[i], SIG_DFL);

    /* 1. byn_child_link blocks fatal signals on posix_spawn start; sa.sa_mask has all 4 fatal signals. */
    block_calls = 0;
    byn_child* c = sh("exit 0");
    int link_blocks = block_calls;
    bool sa_ok = true;
    for (size_t i = 0; i < sizeof fatal_sigs / sizeof fatal_sigs[0]; i++) {
        struct sigaction sa;
        if (sigaction(fatal_sigs[i], NULL, &sa) != 0 || !all_fatal_in(&sa.sa_mask)) sa_ok = false;
    }

    /* 2. byn_child_wait non-sched blocks fatal signals around waitpid. */
    wp_calls = wp_unmasked = 0;
    int32_t code = -1;
    int64_t detail = 0;
    byn_child_wait(c, &code, &detail);
    bool wait_ok = wp_calls > 0 && wp_unmasked == 0 && fatal_clear();

    /* 3. byn_child_drop non-sched blocks fatal signals around waitpid. */
    c = sh("exit 0");
    wp_calls = wp_unmasked = 0;
    byn_child_drop(c);
    bool drop_ok = wp_calls > 0 && wp_unmasked == 0 && fatal_clear();

    /* 4. byn_loop_reap blocks fatal signals around waitpid; byn_child_unlink blocks fatal signals. */
    byn_sched_spawn(sched_case, NULL);
    byn_sched_run();
    bool unlink_ok = unlink_blocks > 0 && fatal_clear();
    bool link_ok = link_blocks > 0 && fatal_clear();
    bool wake_ok = test_wake_pipe();
    bool wait_reaped_ok = test_reaped_signal(false);
    bool drop_reaped_ok = test_reaped_signal(true);

    printf("wait:%d drop:%d reap:%d sa_mask:%d link:%d unlink:%d wake:%d wait-reaped:%d drop-reaped:%d\n",
           wait_ok, drop_ok, sched_reap_ok, sa_ok, link_ok, unlink_ok, wake_ok, wait_reaped_ok, drop_reaped_ok);
    if (!wait_ok || !drop_ok || !sched_reap_ok || !sa_ok || !link_ok || !unlink_ok || !wake_ok || !wait_reaped_ok || !drop_reaped_ok)
        failed = 1;
    if (!failed) printf("ok\n");
    return failed;
}
