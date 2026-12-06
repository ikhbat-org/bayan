/* A parent killed by a signal and its streamed children (spec 027 R10, T166, Q1311 (a); POSIX). Children share the
 * parent's process group. The runtime's handler, installed at the first start for SIGINT, SIGTERM, SIGHUP and SIGQUIT
 * where still SIG_DFL, forwards a signal sent to the parent alone to each live child and re-raises it; a terminal's
 * signal reaches the children through the group, so it is not forwarded again. Each case runs a forked program that
 * starts `exec sleep 30` holding a pipe this process reads, and the pipe's end of stream says the child is gone:
 *   term: SIGTERM sent to the parent; int: SIGINT sent to the parent; tty-int: Ctrl-C typed on a pseudo-terminal whose
 *   foreground group is the parent's. The program must die of that signal, and its child with it.
 * Each prints no notice. Then T167's notice, with a child that ignores SIGINT: after a sent SIGINT and after a typed
 * Ctrl-C (whose program leads its own group, so the group line appears), the dying program lists the child and the
 * commands that stop it on stderr; pids are shown as <child> and <group>, and the driver then kills the child. Then the
 * sent-or-terminal rule itself (byn_child_signal_sent). Prints one line per case, then "ok". An alarm ends a hung
 * wait. */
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

/* Replaces each decimal run equal to child or group in text by <child> or <group>, into out. */
static void mask(const char* text, int child, int group, char* out, size_t cap) {
    size_t n = 0;
    for (const char* p = text; *p && n + 8 < cap;) {
        if (*p >= '0' && *p <= '9') {
            char* end;
            long v = strtol(p, &end, 10);
            const char* tag = v == child ? "<child>" : v == group ? "<group>" : NULL;
            if (tag) n += (size_t)snprintf(out + n, cap - n, "%s", tag);
            else n += (size_t)snprintf(out + n, cap - n, "%.*s", (int)(end - p), p);
            p = end;
        } else out[n++] = *p == '\n' ? '|' : *p, p++;
    }
    out[n] = 0;
}

/* mode 0: signal sent with kill from parent; mode 1: typed on a pty; mode 2: kill(getpid(), sig) in the program.
 * script: the child's sh script. expect_gone: check gone before any cleanup kill. */
static void one(const char* name, int sig, int mode, const char* script, bool expect_gone) {
    int keep[2], ready[2], err[2];
    if (pipe(keep) != 0 || pipe(ready) != 0 || pipe(err) != 0) exit(2);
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
        close(err[0]);
        dup2(err[1], 2);
        close(err[1]);
        if (mode == 1) {
            /* a new session whose controlling terminal is the pty; its group is the terminal's foreground group */
            close(master);
            if (setsid() < 0) _exit(4);
            int t = open(slave, O_RDWR);
            if (t < 0) _exit(5);
#ifdef TIOCSCTTY
            ioctl(t, TIOCSCTTY, 0);
#endif
            /* Clear ECHO so macOS ptsclose() does not block draining echoed ^C while master stays open. */
            struct termios st;
            if (tcgetattr(t, &st) == 0) {
                st.c_lflag &= ~(tcflag_t)ECHO;
                tcsetattr(t, TCSANOW, &st);
            }
        }
        /* keep[1] stays open and inheritable, so the child holds it. */
        byn_str args[2] = {S("-c"), S(script)};
        byn_child* c = NULL;
        if (byn_child_start(S("/bin/sh"), args, 2, NULL, NULL, NULL, NULL, 0, &c) != 0) _exit(3);
        close(keep[1]);
        (void)poll(NULL, 0, 50); /* the shell has exec'd sleep */
        char at[16];
        int k = snprintf(at, sizeof at, "%lld\n", (long long)byn_child_pid(c));
        (void)!write(ready[1], at, (size_t)k);
        if (mode == 2) kill(getpid(), sig);
        for (;;) pause();
    }
    close(keep[1]);
    close(ready[1]);
    close(err[1]);
    char b, at[16] = {0};
    if (read(ready[0], at, sizeof at - 1) <= 0) exit(2);
    close(ready[0]);
    int child = atoi(at);
    if (mode == 0) kill(pid, sig);
    else if (mode == 1) {
        struct termios tio;
        tcgetattr(master, &tio);
        char intr = (char)tio.c_cc[VINTR];
        (void)!write(master, &intr, 1);
    }
    int status;
    waitpid(pid, &status, 0);
    char text[1024];
    ssize_t got = 0, r;
    while ((r = read(err[0], text + got, sizeof text - 1 - (size_t)got)) > 0) got += r;
    text[got] = 0;
    close(err[0]);
    char notice[1024];
    mask(text, child, (int)pid, notice, sizeof notice);
    struct pollfd pf = {keep[0], POLLIN, 0};
    bool gone;
    if (expect_gone) {
        gone = poll(&pf, 1, 500) == 1 && read(keep[0], &b, 1) == 0;
        if (!gone && kill(child, 0) == 0) kill(child, SIGKILL);
    } else {
        if (kill(child, 0) == 0) kill(child, SIGKILL); /* the child the notice named */
        gone = poll(&pf, 1, 3000) == 1 && read(keep[0], &b, 1) == 0;
    }
    close(keep[0]);
    if (master >= 0) close(master);
    bool died = WIFSIGNALED(status) && WTERMSIG(status) == sig;
    printf("%s died:%s child-gone:%s notice:%s\n", name, died ? "yes" : "no", gone ? "yes" : "no",
           *notice ? notice : "none");
    if (!died || !gone) failed = 1;
}

int main(void) {
    alarm(30);
    one("term", SIGTERM, 0, "exec sleep 30", true);
    one("int", SIGINT, 0, "exec sleep 30", true);
    one("self-int", SIGINT, 2, "exec sleep 30", true);
    one("tty-int", SIGINT, 1, "exec sleep 30", true);
    one("ignored-int", SIGINT, 0, "trap '' INT; exec sleep 30", false);
    one("ignored-tty-int", SIGINT, 1, "trap '' INT; exec sleep 30", false);
#ifdef __linux__
    int tty = 0x80; /* SI_KERNEL */
#else
    int tty = 0;
#endif
    printf("forward int-sent:%d int-tty:%d quit-tty:%d hup-tty:%d hup-queued:%d term-tty:%d\n",
           byn_child_signal_sent(SIGINT, SI_USER, 1234), byn_child_signal_sent(SIGINT, tty, 0),
           byn_child_signal_sent(SIGQUIT, tty, 0), byn_child_signal_sent(SIGHUP, tty, 0),
           byn_child_signal_sent(SIGHUP, SI_QUEUE, 1234), byn_child_signal_sent(SIGTERM, tty, 0));
    if (!failed) printf("ok\n");
    return failed;
}
