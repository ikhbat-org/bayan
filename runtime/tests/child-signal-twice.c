/* Second fatal signal arriving during byn_child_on_fatal's notice wait (POSIX).
 * A forked worker starts this binary with `--child <fd>` through byn_child_start; the child installs a SIGTERM handler
 * that writes 't' to <fd>, then writes 'r' to stdout so the worker knows the handler is installed before reporting
 * ready to the parent. The parent sends SIGTERM, waits for 't' (confirming byn_child_on_fatal has entered and forwarded
 * SIGTERM, and is now in its notice wait), then sends SIGINT. The handler must reset all fatal signals to SIG_DFL and
 * unblock the first signal before raise(sig), so the worker prints one "still running" notice and dies of SIGTERM (not
 * a second notice or SIGINT). */
#if defined(__linux__) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700
#endif
#include "bayan-rt.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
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

static int make_pipe(int fds[2], int keep_write_inheritable) {
    if (pipe(fds) != 0) return -1;
    if (fcntl(fds[0], F_SETFD, FD_CLOEXEC) != 0 ||
        (!keep_write_inheritable && fcntl(fds[1], F_SETFD, FD_CLOEXEC) != 0)) {
        close(fds[0]);
        close(fds[1]);
        return -1;
    }
    return 0;
}

static int64_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static void kill_child(pid_t child) {
    if (child <= 0) return;
    if (kill(child, SIGKILL) == 0 || errno != ESRCH)
        while (waitpid(child, NULL, WNOHANG) < 0 && errno == EINTR) {}
}

static void cleanup(pid_t worker, int worker_reaped, pid_t child) {
    kill_child(child);
    if (worker > 0 && !worker_reaped) {
        kill(worker, SIGKILL);
        while (waitpid(worker, NULL, 0) < 0 && errno == EINTR) {}
    }
}

static void worker_abort(byn_child* c, int code) {
    if (c) {
        pid_t cpid = (pid_t)byn_child_pid(c);
        if (cpid > 0) {
            kill(cpid, SIGKILL);
            while (waitpid(cpid, NULL, 0) < 0 && errno == EINTR) {}
        }
    }
    _exit(code);
}

/* Waits at most bound_ms for 't' on seen_rd while also watching worker exit. Returns 1 on 't', 0 on failure. */
static int wait_for_term_forward(int seen_rd, int err_rd, pid_t worker, int* worker_reaped, int64_t bound_ms) {
    int64_t deadline = now_ms() + bound_ms;
    for (;;) {
        int64_t rem = deadline - now_ms();
        if (rem <= 0) {
            fprintf(stderr, "timed out waiting for child to receive SIGTERM\n");
            return 0;
        }
        int step = rem > 50 ? 50 : (int)rem;
        struct pollfd pfds[2] = {
            {seen_rd, POLLIN, 0},
            {err_rd, 0, 0},
        };
        int pr = poll(pfds, 2, step);
        if (pr < 0) {
            if (errno == EINTR) continue;
            fprintf(stderr, "poll failed waiting for SIGTERM forward: %s\n", strerror(errno));
            return 0;
        }
        if (pr > 0 && (pfds[0].revents & (POLLIN | POLLHUP | POLLERR))) {
            char sig_byte = 0;
            ssize_t sr;
            while ((sr = read(seen_rd, &sig_byte, 1)) < 0 && errno == EINTR) {}
            if (sr == 1 && sig_byte == 't') return 1;
            fprintf(stderr, "unexpected read from seen pipe (sr=%zd byte=%d)\n", sr, (int)(unsigned char)sig_byte);
            return 0;
        }
        int wst = 0;
        pid_t wr;
        while ((wr = waitpid(worker, &wst, WNOHANG)) < 0 && errno == EINTR) {}
        if (wr == worker) {
            *worker_reaped = 1;
            fprintf(stderr, "worker exited before forwarding SIGTERM (status=%d)\n", wst);
            return 0;
        }
        if (wr < 0) {
            fprintf(stderr, "waitpid failed while waiting for SIGTERM forward: %s\n", strerror(errno));
            return 0;
        }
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

    const int max_attempts = 5;
    for (int attempt = 1; attempt <= max_attempts; attempt++) {
        int ready[2], seen[2], err[2];
        if (make_pipe(ready, 0) != 0 || make_pipe(seen, 1) != 0 || make_pipe(err, 0) != 0) {
            fprintf(stderr, "pipe failed: %s\n", strerror(errno));
            return 2;
        }
        fflush(stdout);
        fflush(stderr);
        pid_t pid = fork();
        if (pid < 0) {
            fprintf(stderr, "fork failed: %s\n", strerror(errno));
            close(ready[0]); close(ready[1]);
            close(seen[0]); close(seen[1]);
            close(err[0]); close(err[1]);
            return 2;
        }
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
            if (!out) worker_abort(c, 4);
            int ofd = byn_child_pipe_fd(out);
            char ch = 0;
            for (;;) {
                struct pollfd pfd = {ofd, POLLIN, 0};
                int pr = poll(&pfd, 1, -1);
                if (pr < 0 && errno == EINTR) continue;
                if (pr <= 0) worker_abort(c, 5);
                ssize_t n = read(ofd, &ch, 1);
                if (n == 1) break;
                if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
                worker_abort(c, 6);
            }
            byn_child_pipe_drop(out);
            if (ch != 'r') worker_abort(c, 7);
            char at[32];
            int k = snprintf(at, sizeof at, "%lld\n", (long long)byn_child_pid(c));
            (void)!write(ready[1], at, (size_t)k);
            close(ready[1]);
            for (;;) pause();
        }
        close(ready[1]);
        close(seen[1]);
        close(err[1]);
        char at[32] = {0};
        ssize_t rr;
        while ((rr = read(ready[0], at, sizeof at - 1)) < 0 && errno == EINTR) {}
        close(ready[0]);
        if (rr <= 0) {
            fprintf(stderr, "worker exited before reporting ready\n");
            close(seen[0]);
            close(err[0]);
            cleanup(pid, 0, -1);
            return 2;
        }
        pid_t child = (pid_t)strtol(at, NULL, 10);

        kill(pid, SIGTERM);
        int worker_reaped = 0;
        int got_t = wait_for_term_forward(seen[0], err[0], pid, &worker_reaped, 5000);
        close(seen[0]);
        if (!got_t) {
            close(err[0]);
            cleanup(pid, worker_reaped, child);
            return 2;
        }

        int wst = 0;
        pid_t wr;
        while ((wr = waitpid(pid, &wst, WNOHANG)) < 0 && errno == EINTR) {}
        if (wr != 0) {
            fprintf(stderr, "inconclusive: worker exited before SIGINT (attempt %d/%d)\n", attempt, max_attempts);
            close(err[0]);
            cleanup(pid, wr == pid, child);
            continue;
        }
        if (kill(pid, SIGINT) != 0) {
            fprintf(stderr, "kill(SIGINT) failed: %s\n", strerror(errno));
            close(err[0]);
            cleanup(pid, 0, child);
            return 2;
        }

        int status = 0;
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}

        char text[2048];
        ssize_t got = 0, r;
        while (got < (ssize_t)(sizeof text - 1)) {
            r = read(err[0], text + got, sizeof text - 1 - (size_t)got);
            if (r < 0 && errno == EINTR) continue;
            if (r <= 0) break;
            got += r;
        }
        text[got] = 0;
        close(err[0]);

        kill_child(child);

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

    fprintf(stderr, "inconclusive: all %d attempts saw worker exit before SIGINT\n", max_attempts);
    return 2;
}
