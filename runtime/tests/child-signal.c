/* A parent killed by a signal takes its streamed children with it (spec 027 R10, rv-027-t110; POSIX). Each child
 * leads its own group, so a signal to the parent alone does not reach it; the runtime's handler, installed at the
 * first start for SIGINT, SIGTERM, SIGHUP and SIGQUIT where still SIG_DFL, kills the trees and re-raises. A forked
 * program starts a shell with a grandchild in its group, both holding a pipe this process reads, and waits; it is sent
 * SIGTERM, must die of SIGTERM, and the pipe's end of stream says the tree is gone. Prints one line, then "ok". An
 * alarm ends a hung wait. */
#if defined(__linux__) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700
#endif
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

int main(void) {
    alarm(30);
    int keep[2], ready[2];
    if (pipe(keep) != 0 || pipe(ready) != 0) return 2;
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        close(keep[0]);
        close(ready[0]);
        /* keep[1] stays open and inheritable, so the child and grandchild hold it. */
        byn_str args[2] = {S("-c"), S("sleep 30 & sleep 30")};
        byn_child* c = NULL;
        if (byn_child_start(S("/bin/sh"), args, 2, NULL, NULL, NULL, NULL, 0, &c) != 0) _exit(3);
        close(keep[1]);
        (void)!write(ready[1], "r", 1);
        for (;;) pause();
    }
    close(keep[1]);
    close(ready[1]);
    char b;
    if (read(ready[0], &b, 1) != 1) return 2;
    (void)poll(NULL, 0, 50); /* the grandchild exists */
    kill(pid, SIGTERM);
    int status;
    waitpid(pid, &status, 0);
    struct pollfd pf = {keep[0], POLLIN, 0};
    bool gone = poll(&pf, 1, 3000) == 1 && read(keep[0], &b, 1) == 0;
    bool term = WIFSIGNALED(status) && WTERMSIG(status) == SIGTERM;
    printf("sigterm died:%s tree-gone:%s\n", term ? "yes" : "no", gone ? "yes" : "no");
    if (!term || !gone) return 1;
    printf("ok\n");
    return 0;
}
