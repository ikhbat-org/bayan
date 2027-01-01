/* Interrupt forwarding (spec 029 T5, T6; decisions 2026-12-03-016 and -017), POSIX: one line per check, `ok` or what
 * was wrong. The driver starts this program again as a Bayān "parent" (it calls byn_io_run_with / byn_rt_run_group) whose
 * child is this program again as a "sleeper" (it writes its pid and sleeps); it signals the parent and checks how the
 * parent died, how long that took and whether the child is gone. BAYAN_INTERRUPT_DEPTH is removed first, so the parent is at
 * depth 0 (a 1500 ms grace). Timings go to stderr. Builds on Linux and macOS; the PR_SET_PDEATHSIG check is Linux only.
 * `unreaped` runs only the timed-out-unreaped check, against a runtime whose SIGKILL of the timeout path always fails. */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _XOPEN_SOURCE 700 /* realpath */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE /* mkdtemp */
#endif
#endif
#include "bayan-rt.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define S(x) ((byn_str){(const uint8_t*)(x), (int64_t)strlen(x)})

extern char** environ;
static char self[4096];
static char dir[4096];
static int failures = 0;

static int64_t now_ms(void) { return byn_io_monotonic_nanos() / 1000000; }

static void nap(int ms) {
    struct timespec t = {ms / 1000, (long)(ms % 1000) * 1000000L};
    nanosleep(&t, NULL);
}

static void put(const char* path, const char* text) {
    char tmp[4200];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE* f = fopen(tmp, "w");
    if (!f) _exit(90);
    fputs(text, f);
    fclose(f);
    rename(tmp, path);
}

/* The file's first line, waited for up to `ms`; empty when it never came. */
static void await(const char* path, char* out, size_t n, int ms) {
    out[0] = 0;
    int64_t end = now_ms() + ms;
    while (now_ms() < end) {
        FILE* f = fopen(path, "r");
        if (f) {
            if (fgets(out, (int)n, f)) {
                fclose(f);
                out[strcspn(out, "\n")] = 0;
                return;
            }
            fclose(f);
        }
        nap(5);
    }
}

/* Whether `pid` runs: not when kill says ESRCH, nor (Linux) when it is a zombie a non-reaping init holds. */
static bool alive(pid_t pid) {
    if (kill(pid, 0) != 0) return errno != ESRCH;
#ifdef __linux__
    char path[64];
    snprintf(path, sizeof path, "/proc/%ld/stat", (long)pid);
    FILE* f = fopen(path, "r");
    if (!f) return false;
    char line[512];
    bool zombie = false;
    if (fgets(line, sizeof line, f)) {
        char* close = strrchr(line, ')');
        zombie = close && close[1] == ' ' && (close[2] == 'Z' || close[2] == 'X');
    }
    fclose(f);
    return !zombie;
#else
    return true;
#endif
}

/* Polls until `pid` is no longer alive, up to `ms`; returns whether it still runs. */
static bool wait_gone(pid_t pid, int ms) {
    int64_t end = now_ms() + ms;
    while (alive(pid) && now_ms() < end) nap(5);
    return alive(pid);
}

static void report(const char* name, const char* why) {
    if (why) {
        printf("FAIL %s: %s\n", name, why);
        failures++;
    } else printf("ok %s\n", name);
}

/* ── the child: writes `<pid> <pgid>` and sleeps ─────────────────────────────── */

static void on_term(int sig) {
    (void)sig;
    char path[4200];
    snprintf(path, sizeof path, "%s/marker", dir);
    put(path, "TERM\n");
    _exit(0);
}

static void on_int(int sig) {
    (void)sig;
    char path[4200];
    snprintf(path, sizeof path, "%s/marker", dir);
    put(path, "INT\n");
    _exit(0);
}

static void on_term_stay(int sig) {
    (void)sig;
    char path[4200];
    snprintf(path, sizeof path, "%s/got-term", dir);
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        ssize_t unused = write(fd, "1\n", 2);
        (void)unused;
        close(fd);
    }
}

static int sleeper(const char* pidfile, const char* how) {
    if (strcmp(how, "ignore") == 0) {
        signal(SIGINT, SIG_IGN);
        signal(SIGTERM, SIG_IGN);
        signal(SIGHUP, SIG_IGN);
        signal(SIGQUIT, SIG_IGN);
    } else if (strcmp(how, "ignore-ack") == 0) {
        signal(SIGINT, SIG_IGN);
        signal(SIGHUP, SIG_IGN);
        signal(SIGQUIT, SIG_IGN);
        struct sigaction sa;
        memset(&sa, 0, sizeof sa);
        sa.sa_handler = on_term_stay;
        sigemptyset(&sa.sa_mask);
        sigaction(SIGTERM, &sa, NULL);
    } else if (strcmp(how, "mark") == 0) {
        signal(SIGTERM, on_term);
        signal(SIGINT, on_int);
    }
    char text[128];
    snprintf(text, sizeof text, "%ld %ld %s\n", (long)getpid(), (long)getpgrp(), getenv("BAYAN_INTERRUPT_DEPTH") ? getenv("BAYAN_INTERRUPT_DEPTH") : "-");
    put(pidfile, text);
    for (int i = 0; i < 600; i++) nap(100);
    return 0;
}

/* ── the parent: a Bayān program with one child ──────────────────────────────── */

static int parent(const char* kind, const char* pidfile, const char* how) {
    struct rlimit none = {0, 0};
    setrlimit(RLIMIT_CORE, &none); /* SIGQUIT dumps no core, here or in the child */
    if (strcmp(kind, "ignore-int") == 0) signal(SIGINT, SIG_IGN);
    if (strcmp(kind, "chld-ign") == 0) signal(SIGCHLD, SIG_IGN); /* children reaped by the kernel: the handler's waitpid gets ECHILD */
    byn_arena* arena = byn_arena_new();
    byn_alloc* alloc = byn_arena_alloc(arena);
    byn_process out = {0};
    if (strcmp(kind, "finished") == 0 || strcmp(kind, "unreaped") == 0) {
        byn_str args[3] = {S("sleeper"), S(pidfile), S(how)};
        if (strcmp(kind, "finished") == 0) {
            byn_str quick[2] = {S("-c"), S("exit 0")};
            byn_io_run_with(S("sh"), quick, 2, NULL, NULL, -1, NULL, NULL, NULL, 0, 10000, &out, NULL, alloc);
        } else {
            /* the child ignores SIGTERM and the patched runtime's SIGKILL fails: timed out, left unreaped */
            char sleeperfile[4200];
            snprintf(sleeperfile, sizeof sleeperfile, "%s.child", pidfile);
            args[1] = S(sleeperfile);
            byn_io_run_with(S(self), args, 3, NULL, NULL, -1, NULL, NULL, NULL, 0, 200, &out, NULL, alloc);
        }
        char text[64];
        snprintf(text, sizeof text, "%ld groups %d\n", (long)getpid(), byn_rt_interrupt_groups());
        put(pidfile, text);
        for (int i = 0; i < 600; i++) nap(100);
        byn_arena_free(arena);
        return 0;
    }
    byn_str args[3] = {S("sleeper"), S(pidfile), S(how)};
    if (strcmp(kind, "group") == 0) {
        int32_t code = -1;
        byn_arena_free(arena);
        return byn_rt_run_group(S(self), args, 3, &code) && code == 0 ? 0 : 3;
    }
    byn_io_run_with(S(self), args, 3, NULL, NULL, -1, NULL, NULL, NULL, 0, 60000, &out, NULL, alloc);
    byn_arena_free(arena);
    return 0;
}

/* ── the driver ──────────────────────────────────────────────────────────────── */

typedef struct run {
    pid_t parent;
    pid_t child;
    pid_t child_group;
    char depth[16];
    char line[128];
} run;

static pid_t start(const char* kind, const char* how, const char* pidfile, char** envp) {
    unlink(pidfile);
    pid_t p = fork();
    if (p == 0) {
        char* argv[] = {self, "parent", (char*)kind, (char*)pidfile, (char*)how, NULL};
        execve(self, argv, envp ? envp : environ);
        _exit(127);
    }
    return p;
}

/* Waits up to `ms` for the parent; its wait status, or -1 when it still runs (it is then killed). */
static int finish(pid_t p, int ms, int64_t* took, int64_t from) {
    int64_t end = now_ms() + ms;
    int status;
    for (;;) {
        pid_t r = waitpid(p, &status, WNOHANG);
        if (r == p) {
            *took = now_ms() - from;
            return status;
        }
        if (now_ms() >= end) break;
        nap(2);
    }
    kill(p, SIGKILL);
    waitpid(p, &status, 0);
    *took = now_ms() - from;
    return -1;
}

static bool begin(run* r, const char* kind, const char* how) {
    char pidfile[4200];
    snprintf(pidfile, sizeof pidfile, "%s/pid", dir);
    char marker[4200];
    snprintf(marker, sizeof marker, "%s/marker", dir);
    unlink(marker);
    char got_term[4200];
    snprintf(got_term, sizeof got_term, "%s/got-term", dir);
    unlink(got_term);
    r->parent = start(kind, how, pidfile, NULL);
    await(pidfile, r->line, sizeof r->line, 10000);
    long c = 0, g = 0;
    r->depth[0] = 0;
    if (sscanf(r->line, "%ld %ld %15s", &c, &g, r->depth) < 2) return false;
    r->child = (pid_t)c;
    r->child_group = (pid_t)g;
    return true;
}

/* `begin` with the parent started at `depth` (BAYAN_INTERRUPT_DEPTH set to it in the parent's environment). */
static bool begin_at(run* r, const char* kind, const char* how, int depth) {
    int count = 0;
    while (environ[count]) count++;
    char** envp = (char**)calloc((size_t)count + 2, sizeof(char*));
    int k = 0;
    for (int i = 0; i < count; i++)
        if (strncmp(environ[i], "BAYAN_INTERRUPT_DEPTH=", 22) != 0) envp[k++] = environ[i];
    char var[64];
    snprintf(var, sizeof var, "BAYAN_INTERRUPT_DEPTH=%d", depth);
    envp[k++] = var;
    envp[k] = NULL;
    char pidfile[4200];
    snprintf(pidfile, sizeof pidfile, "%s/pid", dir);
    r->parent = start(kind, how, pidfile, envp);
    free(envp);
    await(pidfile, r->line, sizeof r->line, 10000);
    long c = 0, g = 0;
    r->depth[0] = 0;
    if (sscanf(r->line, "%ld %ld %15s", &c, &g, r->depth) < 2) return false;
    r->child = (pid_t)c;
    r->child_group = (pid_t)g;
    return true;
}

static void cleanup(run* r) {
    if (r->child > 0 && alive(r->child)) kill(r->child, SIGKILL);
}

static const char* signame(int sig) {
    switch (sig) {
    case SIGINT: return "SIGINT";
    case SIGTERM: return "SIGTERM";
    case SIGHUP: return "SIGHUP";
    case SIGQUIT: return "SIGQUIT";
    default: return "?";
    }
}

static char why[256];

/* `kind`/`how` parent, `sig` sent; the parent must die by `dies` within `limit` ms (and after `least` ms), the child gone. */
static const char* expect(run* r, int sig, int dies, int least, int limit, int64_t* took) {
    int64_t from = now_ms();
    kill(r->parent, sig);
    int status = finish(r->parent, limit + 3000, took, from);
    bool child_alive = wait_gone(r->child, 500);
    if (status == -1) snprintf(why, sizeof why, "the parent still ran after %d ms", limit + 3000);
    else if (!WIFSIGNALED(status) || WTERMSIG(status) != dies)
        snprintf(why, sizeof why, "the parent ended with status %d, not by %s", status, signame(dies));
    else if (*took > limit) snprintf(why, sizeof why, "took %lld ms, over %d", (long long)*took, limit);
    else if (*took < least) snprintf(why, sizeof why, "took %lld ms, under %d", (long long)*took, least);
    else if (child_alive) snprintf(why, sizeof why, "the child %ld still runs", (long)r->child);
    else return NULL;
    return why;
}

static void forwarded(int sig) {
    run r = {0};
    char name[64];
    snprintf(name, sizeof name, "%s forwarded", signame(sig));
    if (!begin(&r, "timed", "plain")) {
        report(name, "the child never started");
        kill(r.parent, SIGKILL);
        waitpid(r.parent, NULL, 0);
        return;
    }
    int64_t took = 0;
    const char* w = r.child_group != r.child ? "the timed child does not lead its group" : expect(&r, sig, sig, 0, 1000, &took);
    fprintf(stderr, "%s: %lld ms\n", name, (long long)took);
    report(name, w);
    cleanup(&r);
}

static void unreaped(void) {
    char pidfile[4200];
    snprintf(pidfile, sizeof pidfile, "%s/pid", dir);
    pid_t p = start("unreaped", "ignore", pidfile, NULL);
    char line[128];
    await(pidfile, line, sizeof line, 8000);
    char child[4300];
    snprintf(child, sizeof child, "%s.child", pidfile);
    char cline[128];
    await(child, cline, sizeof cline, 100);
    long ppid = 0, cpid = 0;
    int groups = -1;
    sscanf(line, "%ld groups %d", &ppid, &groups);
    sscanf(cline, "%ld", &cpid);
    int64_t took = 0, from = now_ms();
    kill(p, SIGINT);
    int status = finish(p, 3000, &took, from);
    const char* w = NULL;
    if (groups != 0) {
        snprintf(why, sizeof why, "%d groups listed after the unreaped timeout (line '%s')", groups, line);
        w = why;
    } else if (status == -1 || !WIFSIGNALED(status) || WTERMSIG(status) != SIGINT) {
        snprintf(why, sizeof why, "the parent ended with status %d, not by SIGINT", status);
        w = why;
    } else if (took > 1000) {
        snprintf(why, sizeof why, "took %lld ms, over 1000", (long long)took);
        w = why;
    }
    fprintf(stderr, "timed out unreaped: %lld ms\n", (long long)took);
    report("timed out unreaped, empty list", w);
    if (cpid > 0) kill((pid_t)cpid, SIGKILL);
}

/* Runs this program as `depth` with BAYAN_INTERRUPT_DEPTH set to `value` (NULL: unset); its one output line. */
static void depth_of(const char* value, char* out, size_t n) {
    int count = 0;
    while (environ[count]) count++;
    char** envp = (char**)calloc((size_t)count + 2, sizeof(char*));
    int k = 0;
    for (int i = 0; i < count; i++)
        if (strncmp(environ[i], "BAYAN_INTERRUPT_DEPTH=", 22) != 0) envp[k++] = environ[i];
    char var[128];
    if (value) {
        snprintf(var, sizeof var, "BAYAN_INTERRUPT_DEPTH=%s", value);
        envp[k++] = var;
    }
    envp[k] = NULL;
    int fds[2];
    if (pipe(fds) != 0) _exit(91);
    pid_t p = fork();
    if (p == 0) {
        dup2(fds[1], 1);
        close(fds[0]);
        char* argv[] = {self, "depth", NULL};
        execve(self, argv, envp);
        _exit(127);
    }
    close(fds[1]);
    ssize_t got = read(fds[0], out, n - 1);
    out[got > 0 ? got : 0] = 0;
    out[strcspn(out, "\n")] = 0;
    close(fds[0]);
    waitpid(p, NULL, 0);
    free(envp);
}

static int depth_mode(void) {
    byn_arena* arena = byn_arena_new();
    byn_alloc* alloc = byn_arena_alloc(arena);
    byn_str args[2] = {S("-c"), S("printf %s \"${BAYAN_INTERRUPT_DEPTH-unset}\"")};
    byn_process out = {0};
    byn_io_run_with(S("sh"), args, 2, NULL, NULL, -1, NULL, NULL, NULL, 0, -1, &out, NULL, alloc);
    byn_process given = {0};
    byn_str keys[1] = {S("BAYAN_INTERRUPT_DEPTH")};
    byn_str vals[1] = {S("9")};
    byn_io_run_with(S("sh"), args, 2, NULL, NULL, -1, keys, vals, NULL, 1, 5000, &given, NULL, alloc);
    printf("%d %.*s %.*s\n", byn_rt_interrupt_depth(), (int)out.out.len, (const char*)out.out.ptr, (int)given.out.len,
           (const char*)given.out.ptr);
    byn_arena_free(arena);
    return 0;
}

int main(int argc, char** argv) {
    if (!realpath(argv[0], self)) return 2;
    if (argc == 4 && strcmp(argv[1], "sleeper") == 0) {
        snprintf(dir, sizeof dir, "%s", argv[2]);
        char* slash = strrchr(dir, '/');
        if (slash) *slash = 0;
        return sleeper(argv[2], argv[3]);
    }
    if (argc == 5 && strcmp(argv[1], "parent") == 0) return parent(argv[2], argv[3], argv[4]);
    if (argc == 2 && strcmp(argv[1], "depth") == 0) return depth_mode();
    unsetenv("BAYAN_INTERRUPT_DEPTH");
    const char* tmp = getenv("TMPDIR");
    if (!tmp || !tmp[0]) tmp = "/tmp";
    size_t tlen = strlen(tmp);
    while (tlen > 1 && tmp[tlen - 1] == '/') tlen--;
    char tmpl[4096];
    if (snprintf(tmpl, sizeof tmpl, "%.*s/byn-int-XXXXXX", (int)tlen, tmp) >= (int)sizeof tmpl) return 2;
    if (!mkdtemp(tmpl)) return 2;
    snprintf(dir, sizeof dir, "%s", tmpl);

    if (argc == 2 && strcmp(argv[1], "unreaped") == 0) {
        unreaped();
        return failures == 0 ? 0 : 1;
    }

    /* the depth table: the clamp, what a child receives, and that an explicit `env:` value does not win */
    static const char* table[][2] = {{NULL, "0"}, {"", "0"}, {"0", "0"}, {"00", "0"}, {"5", "5"}, {"6", "6"},
                                     {"1234567890123456789012345", "6"}, {"+1", "0"}, {" 1", "0"}, {"abc", "0"},
                                     {"007", "6"}, {"7", "6"}, {"3", "3"}};
    bool table_ok = true;
    for (size_t i = 0; i < sizeof table / sizeof table[0]; i++) {
        char got[128];
        depth_of(table[i][0], got, sizeof got);
        int d = atoi(table[i][1]);
        char want[64];
        snprintf(want, sizeof want, "%d %d %d", d, d + 1 > 6 ? 6 : d + 1, d + 1 > 6 ? 6 : d + 1);
        if (strcmp(got, want) != 0) {
            printf("FAIL depth table: '%s' gave '%s', want '%s'\n", table[i][0] ? table[i][0] : "(unset)", got, want);
            failures++;
            table_ok = false;
        }
        if (byn_rt_interrupt_depth_of(table[i][0]) != d) {
            printf("FAIL depth table: byn_rt_interrupt_depth_of('%s') is %d\n", table[i][0] ? table[i][0] : "(unset)",
                   byn_rt_interrupt_depth_of(table[i][0]));
            failures++;
            table_ok = false;
        }
    }
    if (table_ok) report("depth table", NULL);

    /* each forwarded signal ends the sleeping timed child, and the parent dies by it */
    forwarded(SIGINT);
    forwarded(SIGTERM);
    forwarded(SIGHUP);
    forwarded(SIGQUIT);

    /* the child sees depth 1 */
    run r = {0};
    if (begin(&r, "timed", "plain") && strcmp(r.depth, "1") == 0) report("child depth 1", NULL);
    else report("child depth 1", r.line);
    kill(r.parent, SIGKILL);
    waitpid(r.parent, NULL, 0);
    cleanup(&r);

    /* a child ignoring the signal is killed after the 1500 ms grace of depth 0, within 2 s */
    int64_t took = 0;
    r = (run){0};
    const char* w = begin(&r, "timed", "ignore") ? expect(&r, SIGTERM, SIGTERM, 1400, 2000, &took) : "the child never started";
    fprintf(stderr, "grace kill: %lld ms\n", (long long)took);
    report("ignored signal killed after the grace", w);
    cleanup(&r);

    /* the grace shrinks with depth (decision 2026-12-03-017 item 1): max(150 ms, 1500 ms - 250 ms x depth) for depths 0-5, and
     * none at depth 6 (SIGKILL at once); each parent's child sees min(depth + 1, 6) */
    static const int depths[][3] = {{3, 700, 1300}, {5, 200, 700}, {6, 0, 500}};
    for (size_t i = 0; i < sizeof depths / sizeof depths[0]; i++) {
        int d = depths[i][0];
        char name[64];
        snprintf(name, sizeof name, "grace at depth %d", d);
        char want[8];
        snprintf(want, sizeof want, "%d", d + 1 > 6 ? 6 : d + 1);
        r = (run){0};
        took = 0;
        bool sent = false;
        if (!begin_at(&r, "timed", "ignore", d)) w = "the child never started";
        else if (strcmp(r.depth, want) != 0) {
            snprintf(why, sizeof why, "the child saw depth '%s', not %s", r.depth, want);
            w = why;
        } else {
            w = expect(&r, SIGTERM, SIGTERM, depths[i][1], depths[i][2], &took);
            sent = true;
        }
        if (!sent && r.parent > 0) {
            kill(r.parent, SIGKILL);
            waitpid(r.parent, NULL, 0);
        }
        fprintf(stderr, "%s: %lld ms\n", name, (long long)took);
        report(name, w);
        cleanup(&r);
    }

    /* a second signal during the grace kills at once */
    r = (run){0};
    if (begin(&r, "timed", "ignore-ack")) {
        char got_term[4200];
        snprintf(got_term, sizeof got_term, "%s/got-term", dir);
        char ack[16];
        kill(r.parent, SIGTERM);
        await(got_term, ack, sizeof ack, 5000);
        int64_t from = now_ms();
        kill(r.parent, SIGINT);
        int status = finish(r.parent, 3000, &took, from);
        w = NULL;
        if (ack[0] == 0) {
            snprintf(why, sizeof why, "the child never received the first SIGTERM");
            w = why;
        } else if (status == -1 || !WIFSIGNALED(status) || WTERMSIG(status) != SIGTERM) {
            snprintf(why, sizeof why, "the parent ended with status %d, not by SIGTERM", status);
            w = why;
        } else if (took > 1000) {
            snprintf(why, sizeof why, "took %lld ms after the second signal, over 1000", (long long)took);
            w = why;
        } else if (wait_gone(r.child, 500)) {
            snprintf(why, sizeof why, "the child still runs");
            w = why;
        }
    } else w = "the child never started";
    fprintf(stderr, "second signal: %lld ms\n", (long long)took);
    report("second signal kills at once", w);
    cleanup(&r);

    /* a leader reaped elsewhere (SIGCHLD ignored: the kernel reaps, waitpid says ECHILD) does not hang the handler */
    r = (run){0};
    w = begin(&r, "chld-ign", "plain") ? expect(&r, SIGTERM, SIGTERM, 0, 1000, &took) : "the child never started";
    fprintf(stderr, "ECHILD: %lld ms\n", (long long)took);
    report("leader reaped elsewhere", w);
    cleanup(&r);

    /* a parent started with SIGINT ignored does not forward SIGINT */
    r = (run){0};
    if (begin(&r, "ignore-int", "plain")) {
        kill(r.parent, SIGINT);
        nap(300);
        if (!alive(r.parent) || !alive(r.child)) w = "SIGINT ended the parent or the child";
        else w = expect(&r, SIGTERM, SIGTERM, 0, 1000, &took);
    } else w = "the child never started";
    report("inherited SIGINT ignore stays", w);
    cleanup(&r);

    /* a parent whose timed child finished dies by the signal at once, with an empty list */
    char pidfile[4200];
    snprintf(pidfile, sizeof pidfile, "%s/pid", dir);
    pid_t p = start("finished", "plain", pidfile, NULL);
    char line[128];
    await(pidfile, line, sizeof line, 10000);
    long ppid = 0;
    int groups = -1;
    sscanf(line, "%ld groups %d", &ppid, &groups);
    int64_t from = now_ms();
    kill(p, SIGINT);
    int status = finish(p, 3000, &took, from);
    w = NULL;
    if (groups != 0) {
        snprintf(why, sizeof why, "%d groups listed after the child finished", groups);
        w = why;
    } else if (status == -1 || !WIFSIGNALED(status) || WTERMSIG(status) != SIGINT) {
        snprintf(why, sizeof why, "the parent ended with status %d, not by SIGINT", status);
        w = why;
    } else if (took > 1000) {
        snprintf(why, sizeof why, "took %lld ms", (long long)took);
        w = why;
    }
    report("finished child, empty list", w);

    /* Linux: a parent killed with SIGKILL takes its timed child, which ignores SIGTERM, with it (PR_SET_PDEATHSIG is SIGKILL) */
#ifdef __linux__
    r = (run){0};
    if (begin(&r, "timed", "ignore")) {
        kill(r.parent, SIGKILL);
        waitpid(r.parent, NULL, 0);
        int64_t end = now_ms() + 1000;
        while (alive(r.child) && now_ms() < end) nap(5);
        report("SIGKILL parent takes its timed child", alive(r.child) ? "the child still runs" : NULL);
    } else report("SIGKILL parent takes its timed child", "the child never started");
    cleanup(&r);
#endif

    /* T6: a runGroup child leads its own group, is listed, and gets SIGTERM (not SIGINT) when its parent gets SIGINT */
    r = (run){0};
    if (begin(&r, "group", "mark")) {
        char marker[4200];
        snprintf(marker, sizeof marker, "%s/marker", dir);
        w = r.child_group != r.child || r.child_group == getpgrp() ? "the runGroup child does not lead its own group"
                                                                    : expect(&r, SIGINT, SIGINT, 0, 1000, &took);
        char got[32];
        await(marker, got, sizeof got, 1000);
        if (!w && strcmp(got, "TERM") != 0) {
            snprintf(why, sizeof why, "the child got '%s', not SIGTERM", got);
            w = why;
        }
    } else w = "the child never started";
    report("runGroup child gets SIGTERM", w);
    cleanup(&r);

    char rm[4300];
    snprintf(rm, sizeof rm, "rm -rf '%s'", dir);
    if (system(rm) != 0) return 2;
    return failures == 0 ? 0 : 1;
}
