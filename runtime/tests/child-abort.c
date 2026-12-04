/* The abort path kills every live child (spec 027 T124, R10, R12c; POSIX): a panic in one fiber runs only that fiber's
 * `defer panicking` handler, then the process-wide Panic.handler, then aborts, and the tree of each streamed child it
 * started (a shell and a grandchild in its group) is gone after the abort; the same through the panic-in-a-handler
 * abort; out of memory takes the first path. Each program runs in a forked process; this one holds the read end of a
 * pipe whose write end only the children's trees keep, so its end of stream says every holder died. Prints one line
 * per case, then "ok". An alarm ends a hung wait. Backs run/panic-kills-children and run/oom-kills-children (T125). */
#if defined(__linux__) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700 /* sigaction under -std=c11 */
#endif
#include "bayan-rt.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static int failed;
static int mode; /* 0 panic, 1 panic in a handler, 2 out of memory */

static byn_str S(const char* s) {
    return (byn_str){(const uint8_t*)s, (int64_t)strlen(s)};
}

static void say(const char* s) {
    ssize_t put = write(1, s, strlen(s));
    (void)put;
}

static void hook(byn_panic_info p) {
    (void)p;
    say("hook ");
}

/* Fiber A: a handler of its own, then it parks; a panic in B must not run it. */
static void fiber_a(void* p) {
    (void)p;
    byn_panic_handler h;
    if (BYN_PANIC_CATCH(&h)) {
        say("A-handler ");
        byn_panic_resume();
    }
    byn_panic_push(&h);
    byn_sched_sleep(10LL * 1000000000);
    byn_panic_pop(&h);
}

/* Fiber B: two children, each a shell with a grandchild in its group, all holding the inherited pipe; then a panic. */
static void fiber_b(void* p) {
    (void)p;
    byn_str args[2] = {S("-c"), S("sleep 30 & sleep 30")};
    for (int i = 0; i < 2; i++) {
        byn_child* c = NULL;
        if (byn_child_start(S("/bin/sh"), args, 2, NULL, NULL, NULL, NULL, 0, &c) != 0) _exit(3);
    }
    byn_sched_sleep(50000000); /* the grandchildren exist */
    byn_panic_handler h;
    if (BYN_PANIC_CATCH(&h)) {
        say("B-handler ");
        if (mode == 1) byn_panic("again", NULL, 0);
        byn_panic_resume();
    }
    byn_panic_push(&h);
    if (mode == 2) byn_panic("out of memory", NULL, 0); /* every allocation failure panics so (027 plan, Runtime) */
    byn_panic("boom", NULL, 0);
}

static void one(int m, const char* name) {
    int keep[2], out[2];
    if (pipe(keep) != 0 || pipe(out) != 0) exit(2);
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        mode = m;
        close(keep[0]);
        close(out[0]);
        dup2(out[1], 1);
        dup2(out[1], 2);
        close(out[1]);
        /* keep[1] stays open and inheritable, so each child and grandchild holds it; this process's copy closes when
         * it aborts. */
        byn_on_panic = hook;
        byn_sched_spawn(fiber_a, NULL);
        byn_sched_spawn(fiber_b, NULL);
        byn_sched_run();
        _exit(0);
    }
    close(keep[1]);
    close(out[1]);
    int status;
    waitpid(pid, &status, 0);
    char text[512];
    ssize_t n = read(out[0], text, sizeof text - 1);
    text[n > 0 ? n : 0] = 0;
    for (char* c = text; *c; c++)
        if (*c == '\n') *c = '|';
    close(out[0]);
    struct pollfd pf = {keep[0], POLLIN, 0};
    int ready = poll(&pf, 1, 3000);
    char b;
    bool gone = ready == 1 && read(keep[0], &b, 1) == 0;
    close(keep[0]);
    printf("%s aborted:%s trees-gone:%s out:%s\n", name,
           WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT ? "yes" : "no", gone ? "yes" : "no", text);
    if (!gone) failed = 1;
}

int main(void) {
    alarm(30);
    one(0, "panic");
    one(1, "handler-panic");
    one(2, "oom");
    if (!failed) printf("ok\n");
    return failed;
}
