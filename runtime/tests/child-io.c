/* Streamed child I/O and drop (spec 027 T111, POSIX): line reads with the "\n"/"\r\n" rule, the cap (lineTooLong,
 * then the same line goes on) and invalidUtf8 (the bad line consumed); chunk reads of a taken reader; the combined
 * read of both streams with neither pipe able to deadlock it, and null once both are taken; a stdin write that parks
 * on back-pressure while another fiber runs; a write after the child closed its stdin fails `closed` with SIGPIPE
 * neither delivered nor left ignored; a child writing to a closed pipe dies of SIGPIPE although the parent ignores it;
 * wait closes an untaken stdin but not a taken one; a killed child is `signaled`; a drop kills the child at once and
 * leaves what it started (T166: no group kill); a drop whose child outlives the kill-wait waits the bound, shielded from a cancel, while another fiber
 * runs, and names the pid on stderr; a cancel during wait drops the child; max below 1 panics. Prints one line per
 * check, then "ok". An alarm ends a hung wait. Backs run/child-drop-kills and run/child-signaled (T117),
 * run/child-stdin-closed and run/child-sigpipe (T114), run/child-line-too-long and run/child-readline-invalid-utf8
 * (T113), run/child-combined-read (T122) and run/child-split-handles-after-wait (T118). */
#if defined(__linux__) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700 /* sigaction under -std=c11 */
#endif
#include "bayan-rt.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define TOO_LONG 98u
#define CLOSED 99u

static int failed;

static void fail(const char* what) {
    printf("FAIL %s\n", what);
    failed = 1;
}

static byn_str S(const char* s) {
    return (byn_str){(const uint8_t*)s, (int64_t)strlen(s)};
}

static int64_t ms_since(int64_t t0) {
    return (byn_io_monotonic_nanos() - t0) / 1000000;
}

static byn_child* sh(const char* script) {
    byn_str args[2] = {S("-c"), S(script)};
    byn_child* c = NULL;
    uint32_t st = byn_child_start(S("/bin/sh"), args, 2, NULL, NULL, NULL, NULL, 0, &c);
    if (st != 0) {
        printf("FAIL start %s: %u\n", script, st);
        failed = 1;
        exit(1);
    }
    return c;
}

static void run(byn_fiber_fn* fn) {
    byn_sched_spawn(fn, NULL);
    byn_sched_run();
}

/* ── line reads ── */

static void lines_with(const char* script, int64_t max) {
    byn_child* c = sh(script);
    byn_child_pipe* out = byn_child_take(c, BYN_CHILD_STDOUT);
    char trace[512];
    int n = snprintf(trace, sizeof trace, "lines max:%lld", (long long)max);
    for (int i = 0; i < 12; i++) {
        byn_str line;
        bool got;
        uint32_t st = byn_child_pipe_read_line(out, max, &line, &got, TOO_LONG, &byn_general);
        if (st == TOO_LONG) n += snprintf(trace + n, sizeof trace - n, " <long>");
        else if (st == BYN_IO_INVALID_UTF8) n += snprintf(trace + n, sizeof trace - n, " <utf8>");
        else if (st != 0) n += snprintf(trace + n, sizeof trace - n, " <%u>", st);
        else if (!got) {
            n += snprintf(trace + n, sizeof trace - n, " <null>");
            break;
        } else {
            n += snprintf(trace + n, sizeof trace - n, " [%.*s]", (int)line.len, (const char*)line.ptr);
            free((void*)line.ptr);
        }
    }
    int32_t code;
    int64_t detail;
    byn_child_wait(c, &code, &detail);
    byn_child_pipe_drop(out);
    printf("%s\n", trace);
}

static void lines(void* p) {
    (void)p;
    lines_with("printf 'one\\ntwo\\r\\n\\nthree'", 10);
    lines_with("printf 'abcdefghij\\nxy\\nabcd\\r\\nabcde\\r\\n'", 4);
    lines_with("printf '\\377\\376\\nok\\n'", 8);
    lines_with("printf 'ab'; sleep 0.05; printf 'c\\nd'; sleep 0.05; printf 'e\\n'", 8);
}

/* ── chunk reads of a taken reader ── */

static void chunks(void* p) {
    (void)p;
    byn_child* c = sh("printf hello");
    byn_child_pipe* out = byn_child_take(c, BYN_CHILD_STDOUT);
    int32_t code;
    int64_t detail;
    uint32_t st = byn_child_wait(c, &code, &detail); /* the taken reader still reads what the pipe holds */
    char trace[128];
    int n = snprintf(trace, sizeof trace, "chunks wait:%u:%d", st, code);
    for (int i = 0; i < 5; i++) {
        uint8_t* ptr;
        int64_t len;
        bool got;
        st = byn_child_pipe_read(out, 3, &ptr, &len, &got, &byn_general);
        if (st != 0 || !got) {
            n += snprintf(trace + n, sizeof trace - n, " <%s>", st ? "err" : "null");
            break;
        }
        n += snprintf(trace + n, sizeof trace - n, " [%.*s]", (int)len, (const char*)ptr);
        free(ptr);
    }
    byn_child_pipe_drop(out);
    printf("%s\n", trace);
}

/* ── the combined read ── */

static void combined(void* p) {
    (void)p;
    /* 200,000 bytes to stderr before any to stdout: a reader of stdout alone would deadlock on the full stderr pipe. */
    byn_child* c = sh("head -c 200000 /dev/zero >&2; head -c 150000 /dev/zero; printf x >&2");
    int64_t total[2] = {0, 0};
    int chunks = 0;
    for (;;) {
        int32_t from;
        uint8_t* ptr;
        int64_t len;
        bool got;
        uint32_t st = byn_child_read(c, 65536, &from, &ptr, &len, &got, &byn_general);
        if (st != 0) {
            fail("combined read failed");
            break;
        }
        if (!got) break;
        total[from] += len;
        chunks++;
        free(ptr);
    }
    int32_t code;
    int64_t detail;
    uint32_t st = byn_child_wait(c, &code, &detail);
    printf("combined stdout:%lld stderr:%lld several:%s wait:%u:%d\n", (long long)total[0], (long long)total[1],
           chunks > 2 ? "yes" : "no", st, code);
    c = sh("printf a; printf b >&2");
    byn_child_pipe* o = byn_child_take(c, BYN_CHILD_STDOUT);
    byn_child_pipe* e = byn_child_take(c, BYN_CHILD_STDERR);
    int32_t from;
    uint8_t* ptr;
    int64_t len;
    bool got = true;
    st = byn_child_read(c, 10, &from, &ptr, &len, &got, &byn_general);
    byn_child_wait(c, &code, &detail);
    byn_child_pipe_drop(o);
    byn_child_pipe_drop(e);
    printf("combined both-taken:%u:%s\n", st, got ? "got" : "null");
}

/* ── stdin writes ── */

static int ticks;
static bool ticking;

static void ticker(void* p) {
    (void)p;
    while (ticking) {
        ticks++;
        byn_sched_sleep(5000000);
    }
}

static void writes(void* p) {
    (void)p;
    struct sigaction dfl, now;
    memset(&dfl, 0, sizeof dfl);
    dfl.sa_handler = SIG_DFL;
    sigemptyset(&dfl.sa_mask);
    sigaction(SIGPIPE, &dfl, NULL); /* a SIGPIPE reaching us now would kill the driver */
    /* back-pressure: 1 MiB into a child that starts reading after 100 ms */
    byn_child* c = sh("sleep 0.1; cat >/dev/null");
    byn_child_pipe* in = byn_child_take(c, BYN_CHILD_STDIN);
    size_t big = 1 << 20;
    uint8_t* bytes = calloc(1, big);
    ticks = 0;
    ticking = true;
    byn_sched_spawn(ticker, NULL);
    uint32_t st = byn_child_pipe_write(in, bytes, (int64_t)big, CLOSED);
    ticking = false;
    int during = ticks;
    byn_child_pipe_drop(in);
    int32_t code;
    int64_t detail;
    uint32_t w = byn_child_wait(c, &code, &detail);
    printf("write 1MiB:%u ticks-during:%s wait:%u:%d\n", st, during >= 5 ? "yes" : "no", w, code);
    /* closed: the child closes its stdin, then we write */
    c = sh("exec 0<&-; sleep 0.3");
    in = byn_child_take(c, BYN_CHILD_STDIN);
    byn_sched_sleep(100000000);
    st = byn_child_pipe_write(in, (const uint8_t*)"x", 1, CLOSED);
    sigaction(SIGPIPE, NULL, &now);
    sigset_t pending;
    sigpending(&pending);
    printf("write after close:%u sigpipe:%s pending:%s\n", st, now.sa_handler == SIG_DFL ? "default" : "changed",
           sigismember(&pending, SIGPIPE) == 1 ? "yes" : "no");
    byn_child_pipe_drop(in);
    byn_child_wait(c, &code, &detail);
    free(bytes);
}

/* ── the child's own SIGPIPE ── */

static void sigpipe(void* p) {
    (void)p;
    struct sigaction ign, old;
    memset(&ign, 0, sizeof ign);
    ign.sa_handler = SIG_IGN;
    sigemptyset(&ign.sa_mask);
    sigaction(SIGPIPE, &ign, &old);
    byn_child* c = sh("sleep 0.05; exec yes");
    sigaction(SIGPIPE, &old, NULL);
    byn_child_pipe_drop(byn_child_take(c, BYN_CHILD_STDOUT)); /* nobody reads: `yes` gets SIGPIPE */
    int32_t code = -1;
    int64_t detail = 0;
    uint32_t st = byn_child_wait(c, &code, &detail);
    printf("child sigpipe:%u:%lld\n", st, (long long)detail);
}

/* ── wait and a taken stdin; signaled ── */

static byn_child_pipe* held;

static void closer(void* p) {
    (void)p;
    byn_sched_sleep(50000000);
    printf("closer closes ");
    byn_child_pipe_drop(held);
}

static void waits(void* p) {
    (void)p;
    byn_child* c = sh("cat; exit 6");
    held = byn_child_take(c, BYN_CHILD_STDIN);
    byn_sched_spawn(closer, NULL);
    int32_t code = -1;
    int64_t detail = 0;
    uint32_t st = byn_child_wait(c, &code, &detail); /* cat ends only once the taken stdin is closed */
    printf("then wait:%u:%d\n", st, code);
    c = sh("kill -KILL $$");
    st = byn_child_wait(c, &code, &detail);
    printf("signaled:%u:%lld\n", st, (long long)detail);
}

/* ── drop ── */

static void drops(void* p) {
    (void)p;
    /* a child holding stdout */
    byn_child* c = sh("exec sleep 30");
    byn_child_pipe* out = byn_child_take(c, BYN_CHILD_STDOUT);
    byn_sched_sleep(50000000);
    int64_t t0 = byn_io_monotonic_nanos();
    byn_child_drop(c);
    int64_t took = ms_since(t0);
    /* EOF comes once the pipe's one holder, the child, is dead */
    t0 = byn_io_monotonic_nanos();
    uint8_t* ptr = NULL;
    int64_t len;
    bool got = true;
    uint32_t st = byn_child_pipe_read(out, 16, &ptr, &len, &got, &byn_general);
    if (got) free(ptr);
    byn_child_pipe_drop(out);
    printf("drop fast:%s child-gone:%s live:%lld\n", took < 500 ? "yes" : "no",
           st == 0 && !got && ms_since(t0) < 1000 ? "yes" : "no", (long long)byn_child_live_count());
    /* a child that started a grandchild: the drop kills the child only (T166), the grandchild runs on */
    c = sh("sleep 30 & echo $!; exec sleep 30");
    out = byn_child_take(c, BYN_CHILD_STDOUT);
    byn_str line = {0};
    got = false;
    st = byn_child_pipe_read_line(out, 32, &line, &got, TOO_LONG, &byn_general);
    int grandchild = 0;
    for (int64_t i = 0; got && i < line.len; i++) grandchild = grandchild * 10 + (line.ptr[i] - '0');
    if (got) free((void*)line.ptr);
    int child = (int)byn_child_pid(c);
    byn_child_drop(c);
    bool child_gone = kill(child, 0) != 0;
    bool grandchild_runs = grandchild > 0 && kill(grandchild, 0) == 0;
    if (grandchild > 0) kill(grandchild, SIGKILL);
    byn_child_pipe_drop(out);
    printf("drop child-only:%s grandchild-runs:%s\n", child_gone ? "yes" : "no", grandchild_runs ? "yes" : "no");
}

static byn_scope* drop_scope;
static int64_t expiry_took;
static int expiry_ticks;
static int expiry_pid;

static uint32_t expiry_owner(void* arg, void** payload) {
    (void)arg, (void)payload;
    byn_child* c = sh("sleep 30");
    expiry_pid = (int)byn_child_pid(c);
    byn_child_set_kill(SIGCONT, 200); /* a signal that does not end it: the wait runs out */
    int64_t t0 = byn_io_monotonic_nanos();
    byn_child_drop(c);
    expiry_took = ms_since(t0);
    ticking = false;
    expiry_ticks = ticks;
    byn_child_set_kill(0, -1);
    return byn_fiber_check_canceled();
}

static uint32_t canceler(void* arg, void** payload) {
    (void)arg, (void)payload;
    byn_sched_sleep(50000000);
    byn_scope_cancel(drop_scope);
    return 0;
}

static void expiry(void* p) {
    (void)p;
    fflush(stdout);
    FILE* errs = tmpfile();
    int saved = dup(2);
    dup2(fileno(errs), 2);
    ticks = 0;
    ticking = true;
    byn_sched_spawn(ticker, NULL); /* outside the scope, so the cancel does not stop it */
    byn_scope s;
    drop_scope = &s;
    byn_scope_open(&s, 0);
    byn_scope_spawn(&s, expiry_owner, NULL);
    byn_scope_spawn(&s, canceler, NULL);
    uint32_t st = byn_scope_exit(&s, false);
    dup2(saved, 2);
    close(saved);
    char line[256] = {0};
    rewind(errs);
    if (!fgets(line, sizeof line, errs)) line[0] = 0;
    fclose(errs);
    char want[64];
    snprintf(want, sizeof want, "child process %d ", expiry_pid);
    printf("expiry bounded:%s shielded:%s others-ran:%s stderr-names-pid:%s scope:%u live:%lld\n",
           expiry_took >= 200 && expiry_took < 900 ? "yes" : "no", expiry_took >= 190 ? "yes" : "no",
           expiry_ticks >= 10 ? "yes" : "no", strncmp(line, want, strlen(want)) == 0 ? "yes" : "no",
           st == BYN_STATUS_CANCELED ? 0 : st, (long long)byn_child_live_count());
    kill(-expiry_pid, SIGKILL); /* the orphan; the loop reaps it once it runs again */
    kill(expiry_pid, SIGKILL);
    /* The orphan path (byn_sched_child_forget): the drop gave the child up, so the loop's sweep reaps it with no fiber
     * waiting and takes it off the loop's list (loop-children:0). Without forget the reaped entry stays on that list,
     * since no wait will ever take it off. */
    byn_sched_sleep(100000000);
    bool reaped = kill(expiry_pid, 0) != 0;
    byn_child* next = sh("exit 7");
    int32_t code = -1;
    int64_t detail = 0;
    uint32_t wst = byn_child_wait(next, &code, &detail);
    printf("orphan reaped:%s next-wait:%u:%d loop-children:%lld\n", reaped ? "yes" : "no", wst, code,
           (long long)byn_sched_child_count());
}

/* ── a cancel during wait drops the child ── */

static byn_scope* wait_scope;
static uint32_t wait_status;
static int64_t wait_took;
static int wait_pid;

static uint32_t wait_owner(void* arg, void** payload) {
    (void)arg, (void)payload;
    byn_child* c = sh("sleep 30");
    wait_pid = (int)byn_child_pid(c);
    int64_t t0 = byn_io_monotonic_nanos();
    int32_t code;
    int64_t detail;
    wait_status = byn_child_wait(c, &code, &detail);
    wait_took = ms_since(t0);
    return wait_status;
}

static uint32_t wait_canceler(void* arg, void** payload) {
    (void)arg, (void)payload;
    byn_sched_sleep(50000000);
    byn_scope_cancel(wait_scope);
    return 0;
}

static void wait_cancel(void* p) {
    (void)p;
    byn_scope s;
    wait_scope = &s;
    byn_scope_open(&s, 0);
    byn_scope_spawn(&s, wait_owner, NULL);
    byn_scope_spawn(&s, wait_canceler, NULL);
    byn_scope_exit(&s, false);
    printf("wait canceled:%s fast:%s gone:%s live:%lld\n", wait_status == BYN_STATUS_CANCELED ? "yes" : "no",
           wait_took < 500 ? "yes" : "no", kill(wait_pid, 0) != 0 && errno == ESRCH ? "yes" : "no",
           (long long)byn_child_live_count());
}

/* ── max below 1 ── */

static void limit_panics(void) {
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        int devnull = open("/dev/null", O_WRONLY);
        dup2(devnull, 2);
        byn_child_pipe* p = NULL;
        uint8_t* ptr;
        int64_t len;
        bool got;
        byn_child* c = sh("true");
        p = byn_child_take(c, BYN_CHILD_STDOUT);
        byn_child_pipe_read(p, 0, &ptr, &len, &got, &byn_general);
        _exit(0);
    }
    int status;
    waitpid(pid, &status, 0);
    printf("max-zero panics:%s\n", WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT ? "yes" : "no");
}

int main(void) {
    alarm(30);
    run(lines);
    run(chunks);
    run(combined);
    run(writes);
    run(sigpipe);
    run(waits);
    run(drops);
    run(expiry);
    run(wait_cancel);
    limit_panics();
    if (!failed) printf("ok\n");
    return failed;
}
