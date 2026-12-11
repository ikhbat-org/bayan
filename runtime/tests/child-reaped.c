/* A drop never signals a child the event loop already reaped (spec 027 R10, rv-027-t110; POSIX): its pid may name
 * another process by then. This driver defines `kill` itself, so the runtime's calls land here and are only counted.
 * A scheduled child that exits and is reaped by the loop while another fiber sleeps, then dropped, gets no signal; a
 * running child dropped at once gets its two (group and pid), the control that the stub sees the calls. Prints one line
 * per case, then "ok". An alarm ends a hung wait. */
#if defined(__linux__) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700
#endif
#include "bayan-rt.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int failed;
static int target;
static int kills; /* calls naming target or its group */

int kill(pid_t pid, int sig) {
    (void)sig;
    if (target && (pid == target || pid == -target)) kills++;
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

static void sleeper(void* p) {
    (void)p;
    byn_sched_sleep(200000000);
}

static void reaped(void* p) {
    (void)p;
    byn_child* c = sh("exit 0");
    target = (int)byn_child_pid(c);
    kills = 0;
    byn_sched_spawn(sleeper, NULL); /* its sleep is where the loop polls and reaps the exited child */
    byn_sched_sleep(300000000);
    byn_child_drop(c);
    printf("reaped kills:%d live:%lld\n", kills, (long long)byn_child_live_count());
    if (kills != 0) failed = 1;
}

static void running(void* p) {
    (void)p;
    byn_child* c = sh("sleep 0.2");
    target = (int)byn_child_pid(c);
    kills = 0;
    byn_child_drop(c); /* the stub delivers nothing: the child exits on its own within the kill-wait */
    printf("running kills:%d live:%lld\n", kills, (long long)byn_child_live_count());
    if (kills != 1) failed = 1;
}

int main(void) {
    alarm(30);
    byn_sched_spawn(reaped, NULL);
    byn_sched_run();
    byn_sched_spawn(running, NULL);
    byn_sched_run();
    if (!failed) printf("ok\n");
    return failed;
}
