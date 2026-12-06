/* Second fatal signal arriving during byn_child_on_fatal's notice wait (POSIX).
 * A forked worker starts this binary with `--child <fd>` through byn_child_start; the child installs a SIGTERM handler
 * that writes 't' to <fd>, then writes 'r' to stdout so the worker knows the handler is installed before reporting
 * ready to the parent. The parent sends SIGTERM, waits for 't' (confirming byn_child_on_fatal has entered and forwarded
 * SIGTERM, and is now in its notice wait), then sends SIGINT. The handler must reset all fatal signals to SIG_DFL and
 * unblock the first signal before raise(sig), so the worker prints one "still running" notice and dies of SIGTERM (not
 * a second notice or SIGINT). */
#include "bayan-rt.h"
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static int seen_fd = -1;

static void on_child_term(int sig) {
    (void)sig;
    if (seen_fd >= 0) (void)!write(seen_fd, "t", 1);
}

static byn_str S(const char* s) {
    return (byn_str){(const uint8_t*)s, (int64_t)strlen(s)};
}

static const char* sig_name(int status) {
    if (!WIFSIGNALED(status)) return "not-signaled";
    switch (WTERMSIG(status)) {
    case SIGTERM: return "SIGTERM";
    case SIGINT: return "SIGINT";
    case SIGHUP: return "SIGHUP";
    case SIGQUIT: return "SIGQUIT";
    default: return "other";
    }
}

int main(int argc, char** argv) {
    alarm(30);
    if (argc == 3 && strcmp(argv[1], "--child") == 0) {
        seen_fd = atoi(argv[2]);
        struct sigaction sa;
        memset(&sa, 0, sizeof sa);
        sa.sa_handler = on_child_term;
        sigemptyset(&sa.sa_mask);
        if (sigaction(SIGTERM, &sa, NULL) != 0) _exit(4);
        if (write(1, "r", 1) != 1) _exit(5);
        for (;;) pause();
    }

    int ready[2], seen[2], err[2];
    if (pipe(ready) != 0 || pipe(seen) != 0 || pipe(err) != 0) return 2;
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        close(ready[0]);
        close(seen[0]);
        close(err[0]);
        dup2(err[1], 2);
        close(err[1]);
        signal(SIGTERM, SIG_DFL);
        signal(SIGINT, SIG_DFL);
        signal(SIGHUP, SIG_DFL);
        signal(SIGQUIT, SIG_DFL);
        byn_child_set_notice_wait(200);
        char fd_buf[16];
        snprintf(fd_buf, sizeof fd_buf, "%d", seen[1]);
        byn_str args[2] = {S("--child"), S(fd_buf)};
        byn_child* c = NULL;
        if (byn_child_start(S(argv[0]), args, 2, NULL, NULL, NULL, NULL, 0, &c) != 0) _exit(3);
        close(seen[1]);
        byn_child_pipe* out = byn_child_take(c, BYN_CHILD_STDOUT);
        if (!out) _exit(4);
        int ofd = byn_child_pipe_fd(out);
        char ch = 0;
        for (;;) {
            struct pollfd pfd = {ofd, POLLIN, 0};
            int pr = poll(&pfd, 1, -1);
            if (pr < 0 && errno == EINTR) continue;
            if (pr <= 0) _exit(5);
            ssize_t n = read(ofd, &ch, 1);
            if (n == 1) break;
            if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
            _exit(6);
        }
        byn_child_pipe_drop(out);
        if (ch != 'r') _exit(7);
        char at[16];
        int k = snprintf(at, sizeof at, "%lld\n", (long long)byn_child_pid(c));
        (void)!write(ready[1], at, (size_t)k);
        close(ready[1]);
        for (;;) pause();
    }
    close(ready[1]);
    close(seen[1]);
    close(err[1]);
    char at[16] = {0};
    ssize_t rr;
    while ((rr = read(ready[0], at, sizeof at - 1)) < 0 && errno == EINTR) {}
    close(ready[0]);
    if (rr <= 0) return 2;
    int child = atoi(at);

    kill(pid, SIGTERM);
    char sig_byte = 0;
    ssize_t sr;
    while ((sr = read(seen[0], &sig_byte, 1)) < 0 && errno == EINTR) {}
    close(seen[0]);
    if (sr != 1 || sig_byte != 't') {
        if (child > 0) kill(child, SIGKILL);
        kill(pid, SIGKILL);
        while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) {}
        return 2;
    }
    if (kill(pid, SIGINT) != 0) {
        if (child > 0) kill(child, SIGKILL);
        while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) {}
        return 2;
    }

    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}

    char text[2048];
    ssize_t got = 0, r;
    while ((r = read(err[0], text + got, sizeof text - 1 - (size_t)got)) > 0) got += r;
    text[got] = 0;
    close(err[0]);

    if (child > 0 && kill(child, 0) == 0) kill(child, SIGKILL);

    int notices = 0;
    const char* p = text;
    while ((p = strstr(p, "still running")) != NULL) {
        notices++;
        p += 13;
    }
    const char* died = sig_name(status);
    printf("notices:%d died:%s\n", notices, died);
    if (notices == 1 && WIFSIGNALED(status) && WTERMSIG(status) == SIGTERM) {
        printf("ok\n");
        return 0;
    }
    return 1;
}
