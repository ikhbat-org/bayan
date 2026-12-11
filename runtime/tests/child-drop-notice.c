/* The line a drop prints when its child outlives the kill-wait says what happens to that child (todo 2026-12-04 027
 * T110 review; POSIX). This driver defines `kill` itself, so the kill never arrives and the child outlives a 50 ms
 * kill-wait. Under Io.Blocking nothing reaps it afterwards; in a fiber only a later poll of the event loop does (here a
 * sleep). Prints each stderr line with the pid as N, then "ok". An alarm ends a hung wait. */
#if defined(__linux__) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700
#endif
#include "bayan-rt.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int failed;

int kill(pid_t pid, int sig) {
    (void)pid;
    (void)sig;
    return 0;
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

/* Drops c with stderr sent to a temporary file and prints what it wrote, the pid shown as N. */
static void drop_and_show(const char* label, byn_child* c) {
    int pid = (int)byn_child_pid(c);
    FILE* t = tmpfile();
    int saved = dup(2);
    if (!t || saved < 0) {
        printf("FAIL tmpfile\n");
        exit(1);
    }
    fflush(stderr);
    dup2(fileno(t), 2);
    byn_child_drop(c);
    fflush(stderr);
    dup2(saved, 2);
    close(saved);
    char line[512] = {0};
    rewind(t);
    size_t n = fread(line, 1, sizeof line - 1, t);
    fclose(t);
    line[n] = 0;
    char num[32];
    snprintf(num, sizeof num, "%d", pid);
    char* at = strstr(line, num);
    if (at) {
        memmove(at + 1, at + strlen(num), strlen(at + strlen(num)) + 1);
        *at = 'N';
    }
    printf("%s: %s", label, line);
}

static void scheduled(void* p) {
    (void)p;
    byn_child* c = sh("sleep 0.3");
    drop_and_show("fiber", c);
    /* The event loop still holds the orphan: byn_child_live_count is 0 once dropped, whether or not it was reaped. */
    printf("fiber registered:%lld\n", (long long)byn_sched_child_count());
    byn_sched_sleep(600000000); /* the loop polls while this fiber sleeps, and reaps the orphan */
    printf("fiber registered after poll:%lld\n", (long long)byn_sched_child_count());
}

int main(void) {
    alarm(30);
    byn_child_set_kill(0, 50);
    byn_child* c = sh("sleep 0.3");
    int pid = (int)byn_child_pid(c);
    drop_and_show("blocking", c);
    nanosleep(&(struct timespec){0, 600000000L}, NULL);
    /* Nothing reaped it: it is still this process's child, a zombie, until this wait. */
    int status;
    pid_t r = waitpid(pid, &status, WNOHANG);
    printf("blocking unreaped:%s\n", r == pid ? "yes" : "no");
    if (r != pid) failed = 1;
    byn_sched_spawn(scheduled, NULL);
    byn_sched_run();
    if (!failed) printf("ok\n");
    return failed;
}
