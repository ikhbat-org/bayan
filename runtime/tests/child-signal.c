/* A parent killed by a signal and its streamed children (spec 027 R10, T166, Q1311 (a); POSIX). Children share the
 * parent's process group. The runtime's handler, installed at the first start for SIGINT, SIGTERM, SIGHUP and SIGQUIT
 * where still SIG_DFL, forwards a signal sent to the parent alone to each live child and re-raises it; a terminal's
 * signal reaches the children through the group, so it is not forwarded again. Each case runs a forked program that
 * starts `exec sleep 30` holding a pipe this process reads, and the pipe's end of stream says the child is gone:
 *   term: SIGTERM sent to the parent; int: SIGINT sent to the parent; tty-int: Ctrl-C typed on a pseudo-terminal whose
 *   foreground group is the parent's. The program must die of that signal, and its child with it.
 * Then the sent-or-terminal rule itself (byn_child_signal_sent). Prints one line per case, then "ok". An alarm ends a
 * hung wait. */
#if defined(__linux__) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700
#endif
#include "bayan-rt.h"
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

static int failed;

static byn_str S(const char* s) {
    return (byn_str){(const uint8_t*)s, (int64_t)strlen(s)};
}

/* mode 0: signal sent with kill; mode 1: typed on a pty. */
static void one(const char* name, int sig, int mode) {
    int keep[2], ready[2];
    if (pipe(keep) != 0 || pipe(ready) != 0) exit(2);
    int master = -1;
    char* slave = NULL;
    if (mode == 1) {
        master = posix_openpt(O_RDWR | O_NOCTTY);
        if (master < 0 || grantpt(master) != 0 || unlockpt(master) != 0 || !(slave = ptsname(master))) {
            printf("%s no pty\n", name);
            failed = 1;
            return;
        }
    }
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        close(keep[0]);
        close(ready[0]);
        if (mode == 1) {
            /* a new session whose controlling terminal is the pty; its group is the terminal's foreground group */
            close(master);
            if (setsid() < 0) _exit(4);
            int t = open(slave, O_RDWR);
            if (t < 0) _exit(5);
#ifdef TIOCSCTTY
            ioctl(t, TIOCSCTTY, 0);
#endif
        }
        /* keep[1] stays open and inheritable, so the child holds it. */
        byn_str args[2] = {S("-c"), S("exec sleep 30")};
        byn_child* c = NULL;
        if (byn_child_start(S("/bin/sh"), args, 2, NULL, NULL, NULL, NULL, 0, &c) != 0) _exit(3);
        close(keep[1]);
        (void)poll(NULL, 0, 50); /* the shell has exec'd sleep */
        (void)!write(ready[1], "r", 1);
        for (;;) pause();
    }
    close(keep[1]);
    close(ready[1]);
    char b;
    if (read(ready[0], &b, 1) != 1) exit(2);
    close(ready[0]);
    if (mode == 0) kill(pid, sig);
    else {
        struct termios tio;
        tcgetattr(master, &tio);
        char intr = (char)tio.c_cc[VINTR];
        (void)!write(master, &intr, 1);
    }
    int status;
    waitpid(pid, &status, 0);
    struct pollfd pf = {keep[0], POLLIN, 0};
    bool gone = poll(&pf, 1, 3000) == 1 && read(keep[0], &b, 1) == 0;
    close(keep[0]);
    if (master >= 0) close(master);
    bool died = WIFSIGNALED(status) && WTERMSIG(status) == sig;
    printf("%s died:%s child-gone:%s\n", name, died ? "yes" : "no", gone ? "yes" : "no");
    if (!died || !gone) failed = 1;
}

int main(void) {
    alarm(30);
    one("term", SIGTERM, 0);
    one("int", SIGINT, 0);
    one("tty-int", SIGINT, 1);
#ifdef __linux__
    int tty = 0x80; /* SI_KERNEL */
#else
    int tty = 0;
#endif
    printf("forward int-sent:%d int-tty:%d quit-tty:%d hup-tty:%d hup-queued:%d term-tty:%d\n",
           byn_child_signal_sent(SIGINT, SI_USER), byn_child_signal_sent(SIGINT, tty), byn_child_signal_sent(SIGQUIT, tty),
           byn_child_signal_sent(SIGHUP, tty), byn_child_signal_sent(SIGHUP, SI_QUEUE), byn_child_signal_sent(SIGTERM, tty));
    if (!failed) printf("ok\n");
    return failed;
}
