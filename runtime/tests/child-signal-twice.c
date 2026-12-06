/* Second fatal signal arriving during byn_child_on_fatal's notice wait (POSIX).
 * A forked worker starts `/bin/sh -c "trap '' TERM; exec sleep 5"` through byn_child_start; its parent sends SIGTERM,
 * then SIGINT 30 ms later while the handler is in its 100 ms notice wait. The handler must reset all fatal signals to
 * SIG_DFL and unblock the first signal before raise(sig), so the worker prints one "still running" notice and dies of
 * SIGTERM (not a second notice or SIGINT). */
#include "bayan-rt.h"
#include <errno.h>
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

int main(void) {
    alarm(30);
    int ready[2], err[2];
    if (pipe(ready) != 0 || pipe(err) != 0) return 2;
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        close(ready[0]);
        close(err[0]);
        dup2(err[1], 2);
        close(err[1]);
        signal(SIGTERM, SIG_DFL);
        signal(SIGINT, SIG_DFL);
        signal(SIGHUP, SIG_DFL);
        signal(SIGQUIT, SIG_DFL);
        byn_str args[2] = {S("-c"), S("trap '' TERM; exec sleep 5")};
        byn_child* c = NULL;
        if (byn_child_start(S("/bin/sh"), args, 2, NULL, NULL, NULL, NULL, 0, &c) != 0) _exit(3);
        (void)poll(NULL, 0, 50); /* let sh install the trap and exec sleep */
        char at[16];
        int k = snprintf(at, sizeof at, "%lld\n", (long long)byn_child_pid(c));
        (void)!write(ready[1], at, (size_t)k);
        close(ready[1]);
        for (;;) pause();
    }
    close(ready[1]);
    close(err[1]);
    char at[16] = {0};
    if (read(ready[0], at, sizeof at - 1) <= 0) return 2;
    close(ready[0]);
    int child = atoi(at);

    kill(pid, SIGTERM);
    (void)poll(NULL, 0, 30);
    kill(pid, SIGINT);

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
