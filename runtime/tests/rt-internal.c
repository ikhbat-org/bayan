/* byn_rt_cpu_count, byn_rt_create_exclusive, byn_rt_lock_file and byn_rt_flock_holds_on (spec 029 T3, T4): the count is at
 * least 1; an exclusive create is true and then false on the same path; on POSIX a lock a child process holds makes the
 * parent's try report refused, and the parent takes it once the child has exited; on Windows the lock reports not holding;
 * an unknown statfs type is not holding. Run in a scratch directory. Prints "ok", else one line per failed check. */
#if !defined(_WIN32) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700 /* fork, pipe under -std=c11 */
#endif
#include "bayan-rt.h"
#include <stdio.h>
#include <string.h>
#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#endif

static int failed;

static void fail(const char* what) {
    printf("%s\n", what);
    failed = 1;
}

static byn_str str(const char* s) {
    return (byn_str){(const uint8_t*)s, (int64_t)strlen(s)};
}

int main(void) {
    if (byn_rt_cpu_count() < 1) fail("cpu count below 1");

    remove("claim-0");
    if (!byn_rt_create_exclusive(str("claim-0"))) fail("first create false");
    if (byn_rt_create_exclusive(str("claim-0"))) fail("second create true");
    remove("claim-0");
    if (byn_rt_create_exclusive(str("no-such-dir/claim-0"))) fail("create in a missing directory true");

    if (byn_rt_flock_holds_on(0x01021994) != true) fail("tmpfs not holding");
    if (byn_rt_flock_holds_on(0x01021997)) fail("v9fs holding");
    if (byn_rt_flock_holds_on(0x12345678)) fail("unknown type holding");

#ifdef _WIN32
    if (byn_rt_lock_file(str("run.lock"), false) != BYN_LOCK_NOT_HOLDING) fail("windows try not not-holding");
    if (byn_rt_lock_file(str("run.lock"), true) != BYN_LOCK_NOT_HOLDING) fail("windows lock not not-holding");
#else
    int ready[2], done[2];
    if (pipe(ready) != 0 || pipe(done) != 0) {
        fail("pipe");
        return 0;
    }
    pid_t pid = fork();
    if (pid == 0) {
        /* The child takes the lock, says so, and holds it until the parent closes `done`. */
        close(ready[0]);
        close(done[1]);
        char r = (char)('0' + (byn_rt_lock_file(str("run.lock"), true) - BYN_LOCK_NOT_HOLDING));
        (void)!write(ready[1], &r, 1);
        char x;
        (void)!read(done[0], &x, 1);
        _exit(0);
    }
    close(ready[1]);
    close(done[0]);
    char r = 0;
    if (read(ready[0], &r, 1) != 1) fail("child said nothing");
    int child = r - '0' + BYN_LOCK_NOT_HOLDING;
#ifdef __linux__
    /* A scratch directory on a file system the classifier does not know (WSL drvfs) is not holding, and that is right. */
    bool holds = child != BYN_LOCK_NOT_HOLDING;
#else
    bool holds = true;
#endif
    if (holds) {
        if (child != BYN_LOCK_HELD) fail("child did not take the lock");
        if (byn_rt_lock_file(str("run.lock"), false) != BYN_LOCK_REFUSED) fail("parent try not refused while the child holds");
    }
    close(done[1]);
    int status;
    waitpid(pid, &status, 0);
    if (holds && byn_rt_lock_file(str("run.lock"), false) != BYN_LOCK_HELD) fail("parent try not held after the child exited");
    remove("run.lock");
#endif
    if (!failed) printf("ok\n");
    return 0;
}
