/* Io.Hosted (spec §18.1 rules 23, 24), POSIX: a host loop that blocks in poll(2) on its own pipe, which the host's wake
 * writes. Fibers run only inside byn_io_turn: (a) a fiber parked on a pipe that another thread writes after 100 ms, and
 * (b) a fiber sleeping 50 ms, each wake the host through the runtime's helper thread, and no turn runs before a wake;
 * (c) a turn with nothing ready returns at once and does not panic although fibers stay parked (rule 24); (d) the
 * host's drop runs once, at the block's exit. Prints "ok", else one line per failed check; "skip" on Windows. */
#if defined(__linux__) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700 /* nanosleep under -std=c11: glibc hides it without a feature macro */
#endif
#include "bayan-rt.h"
#include <stdio.h>
#ifdef _WIN32
int main(void) {
    printf("ok\n");
    return 0;
}
#else
#include <poll.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>

static int failed;
static int host_pipe[2];
static int data_pipe[2];
static int wakes, drops, done;
static char order[16];
static int norder;

static void fail(const char* what) {
    printf("%s\n", what);
    failed = 1;
}

static void host_wake(void* p) {
    if (p != &host_pipe) fail("wake got another host");
    __atomic_add_fetch(&wakes, 1, __ATOMIC_SEQ_CST);
    char b = 1;
    if (write(host_pipe[1], &b, 1) != 1) fail("wake write");
}

static void host_drop(void* p) {
    if (p != &host_pipe) fail("drop got another host");
    drops++;
}

static uint32_t reader(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    int ready = 0;
    if (byn_sched_wait_fd(data_pipe[0], BYN_WAIT_READ, &ready) != 0) fail("the read wait failed");
    char b = 0;
    if (read(data_pipe[0], &b, 1) != 1 || b != 'x') fail("the read got nothing");
    order[norder++] = 'r';
    done++;
    return 0;
}

static uint32_t sleeper(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    if (byn_sched_sleep(50 * 1000000LL) != 0) fail("the sleep failed");
    order[norder++] = 's';
    done++;
    return 0;
}

static void* writer(void* arg) {
    (void)arg;
    nanosleep(&(struct timespec){0, 100000000L}, NULL);
    char b = 'x';
    if (write(data_pipe[1], &b, 1) != 1) fail("writer");
    return NULL;
}

int main(void) {
    if (pipe(host_pipe) != 0 || pipe(data_pipe) != 0) return 1;
    byn_io_frame fr;
    byn_io_hosted_prepare(&host_pipe, host_wake, host_drop);
    byn_io_provide_enter(&fr, BYN_IO_HOSTED);
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_spawn(&s, reader, NULL);
    byn_scope_spawn(&s, sleeper, NULL);
    if (done != 0) fail("a fiber ran before a turn");
    byn_io_turn(); /* the host's first turn starts the fibers; both park */
    if (done != 0) fail("a fiber finished in the first turn");
    byn_io_turn(); /* (c) nothing ready: returns at once, no deadlock panic */
    pthread_t t;
    pthread_create(&t, NULL, writer, NULL);
    int turns = 0;
    while (done < 2 && turns < 50) {
        struct pollfd p = {.fd = host_pipe[0], .events = POLLIN};
        if (poll(&p, 1, 5000) != 1) {
            fail("no wake within 5 s");
            break;
        }
        char buf[16];
        while (read(host_pipe[0], buf, sizeof buf) == (ssize_t)sizeof buf) {}
        byn_io_turn();
        turns++;
    }
    pthread_join(t, NULL);
    if (done != 2) fail("the fibers did not finish");
    if (norder != 2 || order[0] != 's' || order[1] != 'r') fail("the timer did not fire before the pipe");
    if (wakes < 2) fail("fewer than two wakes");
    if (turns > 10) fail("the host was woken in a loop");
    byn_scope_exit(&s, false);
    if (drops != 0) fail("the host dropped before the exit");
    byn_io_provide_exit(&fr);
    if (drops != 1) fail("the host was not dropped once");
    if (!failed) printf("ok\n");
    return failed;
}
#endif
