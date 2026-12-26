/* byn_sched_wait_fd / byn_sched_child_register / byn_sched_wait_child (spec 027 T27, POSIX): a fiber parked on a
 * pipe wakes when another fiber writes while a third keeps yielding; closing the write end wakes a reader with a
 * hang-up, and an invalid or negative fd with an error; a fiber parked on a registered child wakes with its exit status, and the
 * SIGCHLD handler appears only at that registration; a child not registered is still there for a blocking waitpid;
 * a timer and a descriptor wait wake in the order of their events; parking on fd 0 and reading leaves its flags as
 * they were; an idle wait after a SIGCHLD does not spin. Prints the traces, then "ok", else one line per failed
 * check. An alarm ends a hung wait. */
#if defined(__linux__) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700 /* sigaction, siginfo_t, waitid under -std=c11: glibc hides them without a feature macro */
#endif
#include "bayan-rt.h"
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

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

static void flush(const char* label) {
    printf("%s%s\n", label, trace);
    tlen = 0;
    trace[0] = 0;
}

static void sleep_ms(int ms) {
    struct timespec ts = {ms / 1000, (long)(ms % 1000) * 1000000};
    nanosleep(&ts, NULL);
}

/* A child that writes one byte to `fd` after `ms` and exits; the parent keeps only the read end. */
static pid_t write_later(int* rd, int ms) {
    int p[2];
    if (pipe(p) != 0) return -1;
    pid_t pid = fork();
    if (pid == 0) {
        close(p[0]);
        sleep_ms(ms);
        ssize_t put = write(p[1], "x", 1);
        _exit(put == 1 ? 0 : 1);
    }
    close(p[1]);
    *rd = p[0];
    return pid;
}

/* ── (a) pipe reader, writer, yielder ── */

static int pa[2];

static void reader(void* p) {
    (void)p;
    note("r-park");
    int r;
    byn_sched_wait_fd(pa[0], BYN_WAIT_READ, &r);
    char c = 0;
    ssize_t got = read(pa[0], &c, 1);
    char at[32];
    snprintf(at, sizeof at, "r-got:%c:%d", got == 1 ? c : '?', r & BYN_WAIT_READ);
    note(at);
}

static void writer(void* p) {
    (void)p;
    note("w0");
    byn_sched_yield();
    note("w-write");
    ssize_t put = write(pa[1], "x", 1);
    if (put != 1) fail("write to the pipe failed");
}

static void yielder(void* p) {
    (void)p;
    for (int i = 0; i < 4; i++) {
        char at[8];
        snprintf(at, sizeof at, "y%d", i);
        note(at);
        byn_sched_yield();
    }
}

/* ── (f) hang-up and an invalid fd ── */

static int ph[2];
static int hup_result, nval_result, neg_result;

static void hup_reader(void* p) {
    (void)p;
    byn_sched_wait_fd(ph[0], BYN_WAIT_READ, &hup_result);
}

static void hup_closer(void* p) {
    (void)p;
    byn_sched_yield();
    close(ph[1]);
}

static void nval_reader(void* p) {
    (void)p;
    byn_sched_wait_fd(*(int*)p, BYN_WAIT_READ, &nval_result);
}

static void neg_reader(void* p) {
    (void)p;
    byn_sched_wait_fd(-1, BYN_WAIT_READ, &neg_result);
}

/* ── (b) child wait ── */

static int child_pid, child_status;

static void child_waiter(void* p) {
    (void)p;
    byn_sched_wait_child(child_pid, &child_status);
}

/* Blocks the thread outside poll past the child's exit, so only the handler's wake byte can end the next poll. */
static void busy(void* p) {
    (void)p;
    struct timespec ts = {0, 80000000};
    while (nanosleep(&ts, &ts) != 0) {}
}

/* ── (d) timer against descriptor ── */

typedef struct race {
    int fd;
    int ms;
} race;

static void race_timer(void* p) {
    byn_sched_sleep((int64_t)((race*)p)->ms * 1000000);
    note("timer");
}

static void race_fd(void* p) {
    int r;
    byn_sched_wait_fd(((race*)p)->fd, BYN_WAIT_READ, &r);
    note(r & BYN_WAIT_READ ? "fd" : "fd-not-readable");
}

static void timer_vs_fd(int timer_ms, int write_ms) {
    static race t, f;
    t.ms = timer_ms;
    pid_t pid = write_later(&f.fd, write_ms);
    byn_sched_spawn(race_timer, &t);
    byn_sched_spawn(race_fd, &f);
    byn_sched_run();
    close(f.fd);
    int status;
    waitpid(pid, &status, 0);
}

/* ── (e) fd 0 flags, in a child whose fd 0 is a pipe ── */

static int stdin_got;

static void stdin_reader(void* p) {
    (void)p;
    int r;
    byn_sched_wait_fd(0, BYN_WAIT_READ, &r);
    char buf[8];
    stdin_got = (int)read(0, buf, sizeof buf);
}

static int stdin_flags_kept(void) {
    int p[2];
    if (pipe(p) != 0) return 0;
    pid_t pid = fork();
    if (pid == 0) {
        close(p[1]);
        dup2(p[0], 0);
        close(p[0]);
        int before = fcntl(0, F_GETFL);
        byn_sched_spawn(stdin_reader, NULL);
        byn_sched_run();
        _exit(stdin_got == 2 && fcntl(0, F_GETFL) == before ? 0 : 1);
    }
    close(p[0]);
    sleep_ms(20);
    ssize_t put = write(p[1], "hi", 2);
    (void)put;
    close(p[1]);
    int status;
    waitpid(pid, &status, 0);
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

int main(void) {
    /* unbuffered: under TSan a forked child's _exit flushes the buffer it inherited, which repeats lines */
    setvbuf(stdout, NULL, _IONBF, 0);
    alarm(20);

    if (pipe(pa) != 0) return 2;
    byn_sched_spawn(reader, NULL);
    byn_sched_spawn(writer, NULL);
    byn_sched_spawn(yielder, NULL);
    byn_sched_run();
    flush("pipe");

    if (pipe(ph) != 0) return 2;
    int bad = ph[1] + 100;
    byn_sched_spawn(hup_reader, NULL);
    byn_sched_spawn(hup_closer, NULL);
    byn_sched_spawn(nval_reader, &bad);
    byn_sched_spawn(neg_reader, NULL);
    byn_sched_run();
    close(ph[0]);
    printf("hang-up %d, invalid fd error %d, negative fd error %d\n", (hup_result & BYN_WAIT_HUP) != 0,
           (nval_result & BYN_WAIT_ERR) != 0, (neg_result & BYN_WAIT_ERR) != 0);

    struct sigaction old;
    sigaction(SIGCHLD, NULL, &old);
    int before_default = old.sa_handler == SIG_DFL;
    pid_t stray = fork();
    if (stray == 0) _exit(3);
    siginfo_t info;
    waitid(P_PID, (id_t)stray, &info, WEXITED | WNOWAIT); /* a zombie before the loop first reaps */
    child_pid = fork();
    if (child_pid == 0) {
        sleep_ms(30); /* exits while the busy fiber holds the thread, not in poll */
        _exit(7);
    }
    byn_sched_child_register(child_pid);
    sigaction(SIGCHLD, NULL, &old);
    int installed = old.sa_handler != SIG_DFL && old.sa_handler != SIG_IGN &&
        (old.sa_flags & (SA_RESTART | SA_NOCLDSTOP)) == (SA_RESTART | SA_NOCLDSTOP);
    byn_sched_spawn(child_waiter, NULL);
    byn_sched_spawn(busy, NULL);
    byn_sched_run();
    printf("handler default before %d, installed at registration %d\n", before_default, installed);
    printf("child exit %d\n", WIFEXITED(child_status) ? WEXITSTATUS(child_status) : -1);
    int status = 0;
    pid_t got = waitpid(stray, &status, 0);
    printf("unregistered child left for waitpid %d, exit %d\n", got == stray, WIFEXITED(status) ? WEXITSTATUS(status) : -1);

    timer_vs_fd(150, 10);
    timer_vs_fd(10, 150);
    flush("race");

    /* A wake byte left in the pipe would make every poll return at once: a 100 ms sleep would spin. */
    static race idle = {-1, 100};
    clock_t cpu = clock();
    byn_sched_spawn(race_timer, &idle);
    byn_sched_run();
    tlen = 0;
    printf("idle wait spins %d\n", (double)(clock() - cpu) / CLOCKS_PER_SEC > 0.05);

    printf("stdin flags kept %d\n", stdin_flags_kept());

    if (!failed) printf("ok\n");
    return failed;
}
