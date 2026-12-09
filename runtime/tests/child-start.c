/* byn_child_start / byn_child_take / byn_child_wait (spec 027 T110, POSIX): Io.run's refusals and lookup; a child
 * started while the parent ignores SIGPIPE, SIGINT, SIGHUP and SIGUSR2 and blocks SIGTERM, SIGUSR1 and SIGCHLD has
 * every signal at its default and an empty mask, on the posix_spawn path and on the fork (`directory:`) path; it stays
 * in the parent's process group (Q1311 (a), T166); the parent ends of its pipes are non-blocking and its own ends are not; a take moves the
 * descriptor once; the live list holds each child until its wait; outside a scheduled fiber the wait blocks. The child
 * is this program run as `probe`. Prints one line per check, then "ok", else one line per failed check. An alarm ends a
 * hung wait. Backs run/child-stream-lines (T112) and run/child-directory-signals (T119). */
#if defined(__linux__) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700 /* sigaction, getpgid under -std=c11 */
#endif
#include "bayan-rt.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static int failed;
static const char* self;

static void fail(const char* what) {
    printf("FAIL %s\n", what);
    failed = 1;
}

static byn_str S(const char* s) {
    return (byn_str){(const uint8_t*)s, (int64_t)strlen(s)};
}

/* The child: its ignored and blocked signals among 1-31, whether it leads its group, and whether its fds 0-2 are
 * non-blocking. */
static int probe(void) {
    char line[256];
    int n = snprintf(line, sizeof line, "ign:");
    for (int sig = 1; sig < 32; sig++) {
        struct sigaction sa;
        if (sigaction(sig, NULL, &sa) == 0 && sa.sa_handler == SIG_IGN) n += snprintf(line + n, sizeof line - n, " %d", sig);
    }
    n += snprintf(line + n, sizeof line - n, " mask:");
    sigset_t m;
    sigprocmask(SIG_BLOCK, NULL, &m);
    for (int sig = 1; sig < 32; sig++)
        if (sigismember(&m, sig) == 1) n += snprintf(line + n, sizeof line - n, " %d", sig);
    n += snprintf(line + n, sizeof line - n, " group:%s fds:", getpgrp() == getpid() ? "own" : "shared");
    for (int fd = 0; fd < 3; fd++) n += snprintf(line + n, sizeof line - n, "%s", fcntl(fd, F_GETFL) & O_NONBLOCK ? "n" : "b");
    printf("%s\n", line);
    return 0;
}

/* Reads fd to its end through the event loop. */
static void drain(int fd, char* buf, size_t cap) {
    size_t len = 0;
    for (;;) {
        ssize_t r = read(fd, buf + len, cap - 1 - len);
        if (r > 0) {
            len += (size_t)r;
            continue;
        }
        if (r == 0 || (errno != EAGAIN && errno != EINTR)) break;
        int ready;
        byn_sched_wait_fd(fd, BYN_WAIT_READ, &ready);
    }
    buf[len] = 0;
    if (len > 0 && buf[len - 1] == '\n') buf[len - 1] = 0;
}

/* ── refusals (shared with Io.run) ── */

static void refusals(void) {
    byn_child* c = (byn_child*)1;
    byn_str nul = {(const uint8_t*)"a\0b", 3};
    byn_str eqk = S("A=B"), val = S("v");
    byn_str dir_missing = S("/nonexistent-bayan-dir"), dir_file = S(self);
    printf("refuse empty:%u nul-arg:%u nul-dir:%u bad-env:%u missing:%u no-dir:%u file-dir:%u",
           byn_child_start(S(""), NULL, 0, NULL, NULL, NULL, NULL, 0, &c),
           byn_child_start(S("sh"), &nul, 1, NULL, NULL, NULL, NULL, 0, &c),
           byn_child_start(S("sh"), NULL, 0, &nul, NULL, NULL, NULL, 0, &c),
           byn_child_start(S("sh"), NULL, 0, NULL, &eqk, &val, NULL, 1, &c),
           byn_child_start(S("no-such-program-bayan"), NULL, 0, NULL, NULL, NULL, NULL, 0, &c),
           byn_child_start(S("sh"), NULL, 0, &dir_missing, NULL, NULL, NULL, 0, &c),
           byn_child_start(S("sh"), NULL, 0, &dir_file, NULL, NULL, NULL, 0, &c));
    printf(" out:%s live:%lld\n", c ? "set" : "null", (long long)byn_child_live_count());
}

/* ── signals, group and pipe flags, on both start paths ── */

static void signals(void* p) {
    const byn_str* dir = p;
    struct sigaction ign, old[4];
    memset(&ign, 0, sizeof ign);
    ign.sa_handler = SIG_IGN;
    sigemptyset(&ign.sa_mask);
    int ignored[4] = {SIGPIPE, SIGINT, SIGHUP, SIGUSR2};
    for (int i = 0; i < 4; i++) sigaction(ignored[i], &ign, &old[i]);
    sigset_t block, was;
    sigemptyset(&block);
    sigaddset(&block, SIGTERM);
    sigaddset(&block, SIGUSR1);
    sigaddset(&block, SIGCHLD);
    sigprocmask(SIG_BLOCK, &block, &was);
    byn_str arg = S("probe");
    byn_child* c = NULL;
    uint32_t st = byn_child_start(S(self), &arg, 1, dir, NULL, NULL, NULL, 0, &c);
    sigprocmask(SIG_SETMASK, &was, NULL);
    for (int i = 0; i < 4; i++) sigaction(ignored[i], &old[i], NULL);
    if (st != 0 || !c) {
        printf("start failed: %u\n", st);
        failed = 1;
        return;
    }
    byn_child_pipe* in = byn_child_take(c, BYN_CHILD_STDIN);
    byn_child_pipe* out = byn_child_take(c, BYN_CHILD_STDOUT);
    byn_child_pipe* err = byn_child_take(c, BYN_CHILD_STDERR);
    bool again = byn_child_take(c, BYN_CHILD_STDOUT) == NULL;
    char flags[4] = {0};
    byn_child_pipe* ps[3] = {in, out, err};
    for (int i = 0; i < 3; i++) {
        int fl = fcntl(byn_child_pipe_fd(ps[i]), F_GETFL);
        int fd = fcntl(byn_child_pipe_fd(ps[i]), F_GETFD);
        flags[i] = (fl & O_NONBLOCK) && (fd & FD_CLOEXEC) ? 'N' : '-';
    }
    char text[256];
    drain(byn_child_pipe_fd(out), text, sizeof text);
    int32_t code = -1;
    int64_t detail = 0;
    long long live = (long long)byn_child_live_count();
    st = byn_child_wait(c, &code, &detail);
    byn_child_pipe_drop(in);
    byn_child_pipe_drop(out);
    byn_child_pipe_drop(err);
    printf("%s %s | ours:%s retake:%s live:%lld->%lld wait:%u:%d\n", dir ? "fork" : "spawn", text, flags,
           again ? "null" : "set", live, (long long)byn_child_live_count(), st, code);
}

/* ── the group, a PATH lookup, exit codes and a signal, under the scheduler ── */

static void group(void* p) {
    (void)p;
    byn_str args[2] = {S("-c"), S("read x; exit 3")};
    byn_child* c = NULL;
    uint32_t st = byn_child_start(S("sh"), args, 2, NULL, NULL, NULL, NULL, 0, &c);
    if (st != 0) {
        printf("start sh failed: %u\n", st);
        failed = 1;
        return;
    }
    pid_t pid = (pid_t)byn_child_pid(c);
    bool shared = getpgid(pid) == getpgrp();
    int32_t code = -1;
    int64_t detail = 0;
    st = byn_child_wait(c, &code, &detail); /* closes the untaken stdin: `read` ends, then `exit 3` */
    byn_str killargs[2] = {S("-c"), S("kill -TERM $$; exit 9")};
    byn_child* k = NULL;
    uint32_t st2 = byn_child_start(S("/bin/sh"), killargs, 2, NULL, NULL, NULL, NULL, 0, &k);
    int32_t code2 = -1;
    int64_t detail2 = 0;
    if (st2 == 0) st2 = byn_child_wait(k, &code2, &detail2);
    printf("group shared:%s wait:%u:%d signaled:%u:%lld live:%lld\n", shared ? "yes" : "no", st, code, st2,
           (long long)detail2, (long long)byn_child_live_count());
}

int main(int argc, char** argv) {
    if (argc > 1 && strcmp(argv[1], "probe") == 0) return probe();
    alarm(20);
    self = argv[0];
    if (self[0] != '/') {
        printf("run with an absolute path\n");
        return 1;
    }
    refusals();
    byn_sched_spawn(signals, NULL);
    byn_sched_run();
    byn_str dot = S(".");
    byn_sched_spawn(signals, &dot);
    byn_sched_run();
    byn_sched_spawn(group, NULL);
    byn_sched_run();
    /* Io.Blocking: no scheduler, so the wait blocks the thread. */
    byn_str args[2] = {S("-c"), S("exit 4")};
    byn_child* c = NULL;
    uint32_t st = byn_child_start(S("sh"), args, 2, NULL, NULL, NULL, NULL, 0, &c);
    int32_t code = -1;
    int64_t detail = 0;
    if (st == 0) st = byn_child_wait(c, &code, &detail);
    printf("blocking wait:%u:%d live:%lld\n", st, code, (long long)byn_child_live_count());
    if (!failed) printf("ok\n");
    return failed;
}
