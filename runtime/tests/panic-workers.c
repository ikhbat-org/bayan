/* One abort for several panics (spec 027 T216, plan P7, R12c; POSIX). Each round forks a program with three I/O
 * workers: fibers on workers 1 and 2 each start a streamed child (`exec sleep 30`, holding a pipe this process reads),
 * push a `defer panicking` handler, spin until worker 0 says go, and panic at the same moment. The first panic sets the
 * process-wide `aborting` flag and runs its handler, Panic.onPanic and the trace once; the other worker's panic runs no
 * handler and waits for that abort. Over 30 rounds: one handler line, one hook line and one `panic:` trace each time,
 * the program dies of SIGABRT, and both children are gone (killed by the one byn_kill_all_children). Also: the flag is
 * clear before any panic. The `run/panic-two-workers` case is T223's. Prints one line, then "ok". */
#include "bayan-rt.h"
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static byn_str S(const char* s) {
    return (byn_str){(const uint8_t*)s, (int64_t)strlen(s)};
}

static int64_t load(int64_t* p) {
    return __atomic_load_n(p, __ATOMIC_SEQ_CST);
}

static int64_t go, started;
static int keep_write;

static void hook(byn_panic_info p) {
    (void)p;
    (void)!write(2, "hook\n", 5);
}

static void panicker(void* p) {
    (void)p;
    byn_str args[2] = {S("-c"), S("exec sleep 30")};
    byn_child* c = NULL;
    if (byn_child_start(S("/bin/sh"), args, 2, NULL, NULL, NULL, NULL, 0, &c) != 0) _exit(3);
    __atomic_add_fetch(&started, 1, __ATOMIC_SEQ_CST);
    byn_panic_handler h;
    if (BYN_PANIC_CATCH(&h)) {
        (void)!write(2, "handler\n", 8);
        byn_panic_resume();
    }
    byn_panic_push(&h);
    while (!load(&go)) {}
    byn_panic("boom", NULL, 0);
}

static void driver(void* p) {
    (void)p;
    byn_worker_spawn(byn_worker_io(1), panicker, NULL);
    byn_worker_spawn(byn_worker_io(2), panicker, NULL);
    while (load(&started) < 2) byn_sched_sleep(1000000);
    close(keep_write);
    byn_sched_sleep(30000000); /* both shells have exec'd sleep */
    __atomic_store_n(&go, 1, __ATOMIC_SEQ_CST);
    byn_sched_sleep(5000000000LL);
}

/* One round: returns a bit set of failures, 0 when the round was as expected. */
static int round_once(void) {
    int keep[2], err[2];
    if (pipe(keep) != 0 || pipe(err) != 0) exit(2);
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        close(keep[0]);
        close(err[0]);
        dup2(err[1], 2);
        close(err[1]);
        keep_write = keep[1];
        byn_on_panic = hook;
        byn_worker_start(3, 0, 64);
        byn_sched_spawn(driver, NULL);
        byn_sched_run();
        _exit(0);
    }
    close(keep[1]);
    close(err[1]);
    int status;
    waitpid(pid, &status, 0);
    char text[2048];
    ssize_t got = 0, r;
    while ((r = read(err[0], text + got, sizeof text - 1 - (size_t)got)) > 0) got += r;
    text[got] = 0;
    close(err[0]);
    int handlers = 0, hooks = 0, traces = 0;
    for (char* line = strtok(text, "\n"); line; line = strtok(NULL, "\n")) {
        handlers += strcmp(line, "handler") == 0;
        hooks += strcmp(line, "hook") == 0;
        traces += strncmp(line, "panic: ", 7) == 0;
    }
    struct pollfd pf = {keep[0], POLLIN, 0};
    char b;
    bool gone = poll(&pf, 1, 3000) == 1 && read(keep[0], &b, 1) == 0;
    close(keep[0]);
    bool aborted = WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT;
    return (handlers != 1) | (hooks != 1) << 1 | (traces != 1) << 2 | !aborted << 3 | !gone << 4;
}

int main(void) {
    alarm(120);
    int flag_before = (int)byn_panic_aborting();
    int bad = 0;
    for (int i = 0; i < 30; i++) bad |= round_once();
    printf("two-panics rounds:30 one-handler:%d one-hook:%d one-trace:%d aborted:%d children-gone:%d flag-before:%d\n",
           !(bad & 1), !(bad & 2), !(bad & 4), !(bad & 8), !(bad & 16), flag_before);
    if (bad == 0 && flag_before == 0) printf("ok\n");
    return bad != 0;
}
