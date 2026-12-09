/* SIGPIPE on two workers at once (review 2026-12-10 of spec 027 phase 2 wave 1; POSIX). A fiber on worker 0 (this
 * thread, SIGPIPE unblocked and at SIG_DFL) and one on worker 1 each start a child that closes its stdin, then write to
 * that stdin 100000 times. Every write fails `closed` (EPIPE), the process is not killed by SIGPIPE (a write on worker 0
 * while worker 1 put SIG_DFL back would kill it: exit 141), and at the end SIGPIPE is still SIG_DFL and not pending
 * (a worker that saved worker 0's SIG_IGN and put it back would leave it ignored). Prints one line, then "ok". */
#if defined(__linux__) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700 /* sigaction under -std=c11 */
#endif
#include "bayan-rt.h"
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define CLOSED 99u
#define WRITES 100000

static byn_str S(const char* s) {
    return (byn_str){(const uint8_t*)s, (int64_t)strlen(s)};
}

static int64_t closed[2], ended;

static void writer(void* p) {
    int k = (int)(intptr_t)p;
    byn_str args[2] = {S("-c"), S("exec 0<&-; sleep 5")};
    byn_child* c = NULL;
    if (byn_child_start(S("/bin/sh"), args, 2, NULL, NULL, NULL, NULL, 0, &c) != 0) {
        printf("FAIL start\n");
        _exit(1);
    }
    byn_child_pipe* in = byn_child_take(c, BYN_CHILD_STDIN);
    byn_sched_sleep(200000000); /* the shell has closed its stdin */
    for (int i = 0; i < WRITES; i++)
        if (byn_child_pipe_write(in, (const uint8_t*)"x", 1, CLOSED) == CLOSED) closed[k]++;
    byn_child_pipe_drop(in);
    byn_child_drop(c);
    __atomic_add_fetch(&ended, 1, __ATOMIC_SEQ_CST);
}

static void driver(void* p) {
    (void)p;
    byn_worker_spawn(byn_worker_io(1), writer, (void*)1);
    writer((void*)0);
    while (__atomic_load_n(&ended, __ATOMIC_SEQ_CST) < 2) byn_sched_sleep(1000000);
}

int main(void) {
    alarm(120);
    struct sigaction dfl, now;
    memset(&dfl, 0, sizeof dfl);
    dfl.sa_handler = SIG_DFL;
    sigemptyset(&dfl.sa_mask);
    sigaction(SIGPIPE, &dfl, NULL);
    byn_worker_start(2, 0, 0);
    byn_sched_spawn(driver, NULL);
    byn_sched_run();
    byn_worker_stop();
    sigaction(SIGPIPE, NULL, &now);
    sigset_t pending;
    sigpending(&pending);
    int all = closed[0] == WRITES && closed[1] == WRITES;
    int dflt = now.sa_handler == SIG_DFL;
    int none = sigismember(&pending, SIGPIPE) == 0;
    printf("two-writers closed:%d sigpipe:%s pending:%s\n", all, dflt ? "default" : "changed", none ? "no" : "yes");
    if (all && dflt && none) printf("ok\n");
    return !(all && dflt && none);
}
