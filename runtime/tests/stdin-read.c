/* The suspending stdin reads (spec 027 T104, R11; POSIX): fd 0 and fd 1 are pipes.
 * (a) Scheduled: a line reader parks on fd 0 through poll, so a writer fiber runs meanwhile; a chunk reader and a
 *     second line read wait their turn in FIFO order (two chunk readers queue at once); a waiter whose scope is canceled leaves the queue; stdout's
 *     buffered prompt is in the pipe before the first read parks; the chunk read takes the line read's read-ahead
 *     first; fd 0's file status flags are the same afterwards (no O_NONBLOCK on fds 0-2).
 * (b) Blocking (no fiber): readLine, lineTooLong past max:, then read(to:) and readAllBytes drain the read-ahead
 *     first, so no byte is lost.
 * Prints the traces, then "ok", else one line per failed check. An alarm ends a hung wait.
 * Backs run/stdin-readline-cap (T106), run/stdin-two-readers and run/stdin-readline-then-readall (T107). */
#if defined(__linux__) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700
#endif
#include "bayan-rt.h"
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define TOO_LONG 99

static int failed;
static char trace[1024];
static size_t tlen;
static int in[2], out[2];

static void fail(const char* what) {
    fprintf(stderr, "%s\n", what);
    failed = 1;
}

static void note(const char* s) {
    tlen += (size_t)snprintf(trace + tlen, sizeof trace - tlen, " %s", s);
}

static void flush(const char* label) {
    printf("%s%s\n", label, trace);
    tlen = 0;
    trace[0] = 0;
}

static void line(const char* who, uint32_t st, byn_str s, bool got) {
    char at[64];
    if (st == BYN_STATUS_CANCELED) snprintf(at, sizeof at, "%s:canceled", who);
    else if (st) snprintf(at, sizeof at, "%s:err%u", who, st);
    else if (!got) snprintf(at, sizeof at, "%s:null", who);
    else snprintf(at, sizeof at, "%s:[%.*s]", who, (int)s.len, (const char*)s.ptr);
    note(at);
    if (!st && got) byn_release(&byn_general, (void*)s.ptr);
}

/* ── (a) ── */

static void line_reader(void* p) {
    (void)p;
    for (int i = 0; i < 4; i++) {
        byn_str s;
        bool got;
        note(i == 0 ? "L-read" : "L-again");
        uint32_t st = byn_io_stdin_read_line(16, &s, &got, TOO_LONG, &byn_general);
        line("L", st, s, got);
        if (st || !got) break;
    }
}

static void chunk_reader(void* p) {
    const char* who = p;
    uint8_t buf[4];
    int64_t got = -1;
    char at[32];
    snprintf(at, sizeof at, "%s-read", who);
    note(at);
    uint32_t st = byn_io_stdin_read(buf, sizeof buf, &got);
    for (int64_t i = 0; i < got; i++) buf[i] = buf[i] == '\n' ? '/' : buf[i];
    snprintf(at, sizeof at, "%s:%u:[%.*s]", who, st, (int)got, (const char*)buf);
    note(at);
}

static uint32_t queued_reader(void* p, void** payload) {
    (void)p, (void)payload;
    uint8_t buf[4];
    int64_t got;
    note("Q-read");
    uint32_t st = byn_io_stdin_read(buf, sizeof buf, &got);
    note(st == BYN_STATUS_CANCELED ? "Q:canceled" : "Q:read");
    return st;
}

static void canceler(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_spawn(&s, queued_reader, NULL);
    byn_sched_yield();
    byn_scope_cancel(&s);
    byn_scope_exit(&s, false);
    note("K-done");
}

static void writer(void* p) {
    (void)p;
    char got[16] = {0};
    struct pollfd pf = {out[0], POLLIN, 0};
    ssize_t r = poll(&pf, 1, 0) == 1 ? read(out[0], got, sizeof got - 1) : 0;
    char at[32];
    snprintf(at, sizeof at, "W-stdout:[%.*s]", (int)(r > 0 ? r : 0), got);
    note(at);
    const char* data = "one\ntwo\nthree\nfour";
    if (write(in[1], data, strlen(data)) != (ssize_t)strlen(data)) fail("write to stdin failed");
    close(in[1]);
    note("W-wrote");
}

static void nb_reader(void* p) {
    (void)p;
    byn_str s;
    bool got;
    uint32_t st = byn_io_stdin_read_line(16, &s, &got, TOO_LONG, &byn_general);
    if (st || !got) failed = 1;
    line("nb-sched", st, s, got);
}

static void nb_writer(void* p) {
    (void)p;
    byn_sched_sleep(40000000);
    const char* data = "async\n";
    if (write(in[1], data, strlen(data)) != (ssize_t)strlen(data)) fail("nb write failed");
    close(in[1]);
}

/* Parks on dup(0) ahead of nb_eagain_reader (a distinct fd avoids macOS poll coalescing duplicate fds while sharing
 * the same open file description), then consumes the first byte so nb_eagain_reader wakes from poll and observes
 * EAGAIN on its non-blocking read(0), forcing the scheduled re-park path. */
static void nb_thief(void* p) {
    int fd = *(const int*)p;
    int ready = 0;
    byn_sched_wait_fd(fd, BYN_WAIT_READ, &ready);
    char ch = 0;
    if (read(fd, &ch, 1) != 1) fail("nb thief read failed");
    close(fd);
}

static void nb_eagain_reader(void* p) {
    (void)p;
    byn_str s;
    bool got;
    uint32_t st = byn_io_stdin_read_line(16, &s, &got, TOO_LONG, &byn_general);
    if (st || !got) failed = 1;
    line("nb-eagain", st, s, got);
}

static void nb_eagain_writer(void* p) {
    (void)p;
    if (write(in[1], "x", 1) != 1) fail("nb eagain first write failed");
    byn_sched_sleep(20000000);
    const char* data = "retry\n";
    if (write(in[1], data, strlen(data)) != (ssize_t)strlen(data)) fail("nb eagain second write failed");
    close(in[1]);
}

int main(void) {
    alarm(20);
    if (pipe(in) != 0 || pipe(out) != 0) return 2;
    int saved = dup(1);
    if (dup2(in[0], 0) < 0 || dup2(out[1], 1) < 0) return 2;
    close(in[0]);
    close(out[1]);
    int before = fcntl(0, F_GETFL);
    byn_io_write(1, (byn_str){(const uint8_t*)"prompt", 6});
    byn_sched_spawn(line_reader, NULL);
    byn_sched_spawn(chunk_reader, "C");
    byn_sched_spawn(chunk_reader, "D");
    byn_sched_spawn(canceler, NULL);
    byn_sched_spawn(writer, NULL);
    byn_sched_run();
    bool kept = fcntl(0, F_GETFL) == before && !(before & O_NONBLOCK);
    char sched[1024];
    snprintf(sched, sizeof sched, "%s", trace);
    tlen = 0;
    trace[0] = 0;

    /* ── (b) ── */
    if (pipe(in) != 0 || dup2(in[0], 0) < 0) return 2;
    close(in[0]);
    const char* data = "a\nbcdefgh\nrest";
    if (write(in[1], data, strlen(data)) != (ssize_t)strlen(data)) return 2;
    close(in[1]);
    byn_str s;
    bool got;
    uint32_t st = byn_io_stdin_read_line(3, &s, &got, TOO_LONG, &byn_general);
    line("b1", st, s, got);
    st = byn_io_stdin_read_line(3, &s, &got, TOO_LONG, &byn_general);
    line("b2", st, s, got);
    uint8_t one[1];
    int64_t n = 0;
    st = byn_io_read_stdin_some(one, 1, &n);
    char at[48];
    snprintf(at, sizeof at, "some:%u:[%.*s]", st, (int)n, (const char*)one);
    note(at);
    uint8_t* all = NULL;
    int64_t len = 0;
    st = byn_io_read_stdin_bytes(&all, &len, &byn_general);
    for (int64_t i = 0; i < len; i++) all[i] = all[i] == '\n' ? '/' : all[i];
    snprintf(at, sizeof at, "all:%u:[%.*s]", st, (int)len, (const char*)all);
    note(at);
    byn_release(&byn_general, all);

    /* ── (c) O_NONBLOCK on fd 0: EAGAIN retries via poll (blocking) or loop (scheduled), never clears O_NONBLOCK ── */
    char block_trace[1024];
    snprintf(block_trace, sizeof block_trace, "%s", trace);
    tlen = 0;
    trace[0] = 0;

    if (pipe(in) != 0 || dup2(in[0], 0) < 0) return 2;
    close(in[0]);
    fcntl(0, F_SETFL, fcntl(0, F_GETFL) | O_NONBLOCK);
    pid_t wp = fork();
    if (wp == 0) {
        (void)poll(NULL, 0, 40);
        const char* delayed = "delayed\n";
        (void)!write(in[1], delayed, strlen(delayed));
        close(in[1]);
        _exit(0);
    }
    close(in[1]);
    st = byn_io_stdin_read_line(16, &s, &got, TOO_LONG, &byn_general);
    if (st || !got) failed = 1;
    line("nb-block", st, s, got);
    waitpid(wp, NULL, 0);
    bool nb_kept_block = (fcntl(0, F_GETFL) & O_NONBLOCK) != 0;

    if (pipe(in) != 0 || dup2(in[0], 0) < 0) return 2;
    close(in[0]);
    fcntl(0, F_SETFL, fcntl(0, F_GETFL) | O_NONBLOCK);
    byn_sched_spawn(nb_reader, NULL);
    byn_sched_spawn(nb_writer, NULL);
    byn_sched_run();
    bool nb_kept_sched = (fcntl(0, F_GETFL) & O_NONBLOCK) != 0;

    if (pipe(in) != 0 || dup2(in[0], 0) < 0) return 2;
    close(in[0]);
    fcntl(0, F_SETFL, fcntl(0, F_GETFL) | O_NONBLOCK);
    int thief_fd = dup(0);
    if (thief_fd < 0) return 2;
    byn_sched_spawn(nb_thief, &thief_fd);
    byn_sched_spawn(nb_eagain_reader, NULL);
    byn_sched_spawn(nb_eagain_writer, NULL);
    byn_sched_run();
    bool nb_kept_eagain = (fcntl(0, F_GETFL) & O_NONBLOCK) != 0;

    dup2(saved, 1);
    close(saved);
    printf("sched%s\n", sched);
    printf("blocking%s\n", block_trace);
    flush("nonblock");
    printf("flags kept %d nb-kept %d\n", kept, nb_kept_block && nb_kept_sched && nb_kept_eagain);
    if (!kept || !nb_kept_block || !nb_kept_sched || !nb_kept_eagain) failed = 1;
    if (!failed) printf("ok\n");
    return failed;
}
