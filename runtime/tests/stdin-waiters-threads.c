/* Stdin waiters on several workers (spec 027 T214, plan P7; POSIX). fd 0 is a pipe this test writes. (a) A reader on
 * worker 0 takes stdin and parks on fd 0; readers on workers 1 and 2 and a second one on worker 0 queue behind it in
 * that order; four lines written at once go one to each, in the order they queued (FIFO across workers, each woken on
 * its own worker). (b) Of three queued readers, the one on worker 1 is canceled by id while it waits: it leaves the
 * queue, and the next lines go to the others in order. (c) Eight fibers on four workers print 200 lines each, of 1-300
 * bytes, while the buffer flushes: no line of stdout is split by another's (read back through a pipe on fd 1).
 * stdout is that pipe, so the scenes' lines go to a copy of the original stdout; one line per scene, then "ok". */
#define _POSIX_C_SOURCE 200809L
#include "bayan-rt.h"
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static int failed;
static FILE* out; /* the results, on a dup of the original stdout */

static void fail(const char* what) {
    fprintf(out, "FAIL %s\n", what);
    failed = 1;
}

static int64_t load(int64_t* p) {
    return __atomic_load_n(p, __ATOMIC_SEQ_CST);
}

static void bump(int64_t* p) {
    __atomic_add_fetch(p, 1, __ATOMIC_SEQ_CST);
}

static void wait_count(int64_t* p, int64_t n) {
    for (int i = 0; i < 10000 && load(p) < n; i++) byn_sched_sleep(1000000);
    if (load(p) < n) fail("a wait timed out");
}

static int stdin_write;

typedef struct reader {
    const char* name;
    char got[32];
    uint32_t status;
    int64_t* started;
    int64_t* done;
} reader;

static void reader_main(void* p) {
    reader* r = p;
    bump(r->started);
    byn_arena* arena = byn_arena_new();
    byn_str line = {0};
    bool got = false;
    r->status = byn_io_stdin_read_line(64, &line, &got, 77, byn_arena_alloc(arena));
    if (r->status == 0 && got) snprintf(r->got, sizeof r->got, "[%.*s]", (int)line.len, (const char*)line.ptr);
    else if (r->status == BYN_STATUS_CANCELED) snprintf(r->got, sizeof r->got, "canceled");
    else snprintf(r->got, sizeof r->got, "st%u", r->status);
    byn_arena_free(arena);
    bump(r->done);
}

/* Places r on worker k (0: this worker) and waits until it has queued (started, then 20 ms to park). */
static uint64_t place(reader* r, int k) {
    uint64_t id = 0;
    int64_t before = load(r->started);
    if (k == 0) byn_sched_spawn(reader_main, r);
    else id = byn_worker_spawn(byn_worker_io(k), reader_main, r);
    wait_count(r->started, before + 1);
    byn_sched_sleep(20000000);
    return id;
}

static void scene_a(void) {
    static int64_t started, done;
    static reader rs[4] = {{"R0"}, {"R1"}, {"R2"}, {"R0b"}};
    int on[4] = {0, 1, 2, 0};
    for (int i = 0; i < 4; i++) {
        rs[i].started = &started;
        rs[i].done = &done;
        place(&rs[i], on[i]);
    }
    const char* text = "one\ntwo\nthree\nfour\n";
    (void)!write(stdin_write, text, strlen(text));
    wait_count(&done, 4);
    fprintf(out, "fifo %s:%s %s:%s %s:%s %s:%s\n", rs[0].name, rs[0].got, rs[1].name, rs[1].got, rs[2].name, rs[2].got,
            rs[3].name, rs[3].got);
}

static void scene_b(void) {
    static int64_t started, done;
    static reader rs[4] = {{"O"}, {"W1"}, {"W2"}, {"W0"}};
    int on[4] = {0, 1, 2, 0};
    uint64_t ids[4];
    for (int i = 0; i < 4; i++) {
        rs[i].started = &started;
        rs[i].done = &done;
        ids[i] = place(&rs[i], on[i]);
    }
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_cancel_child(&s, byn_worker_io(1), ids[1]);
    wait_count(&done, 1);
    const char* text = "five\nsix\nseven\n";
    (void)!write(stdin_write, text, strlen(text));
    wait_count(&done, 4);
    byn_scope_exit(&s, false);
    fprintf(out, "cancel %s:%s %s:%s %s:%s %s:%s\n", rs[0].name, rs[0].got, rs[1].name, rs[1].got, rs[2].name, rs[2].got,
            rs[3].name, rs[3].got);
}

/* ── (c) whole lines ── */

static int64_t c_done;

static void printer(void* p) {
    int who = (int)(intptr_t)p;
    char line[400];
    for (int i = 0; i < 200; i++) {
        int len = 1 + (who * 37 + i * 101) % 300;
        int n = snprintf(line, sizeof line, "%d:%d:", who, len);
        for (int k = 0; k < len; k++) line[n + k] = (char)('a' + who);
        byn_print(0, (byn_str){(const uint8_t*)line, n + len});
        if (i % 50 == 0) byn_sched_yield();
    }
    bump(&c_done);
}

static int stdout_read;

static void scene_c(void) {
    for (int k = 0; k < 8; k++) {
        int w = k % 4;
        if (w == 0) byn_sched_spawn(printer, (void*)(intptr_t)k);
        else byn_worker_spawn(byn_worker_io(w), printer, (void*)(intptr_t)k);
    }
    wait_count(&c_done, 8);
}

static void driver(void* p) {
    (void)p;
    scene_a();
    scene_b();
    scene_c();
}

int main(void) {
    int dup_out = dup(1);
    out = fdopen(dup_out, "w");
    setvbuf(out, NULL, _IONBF, 0);
    int in[2], so[2];
    if (pipe(in) != 0 || pipe(so) != 0) return 2;
    dup2(in[0], 0);
    close(in[0]);
    stdin_write = in[1];
    dup2(so[1], 1);
    close(so[1]);
    stdout_read = so[0];
    fcntl(stdout_read, F_SETFL, fcntl(stdout_read, F_GETFL) | O_NONBLOCK);
    byn_worker_start(4, 0, 64);
    byn_sched_spawn(driver, NULL);
    /* (c) writes 8 x 200 lines of up to 310 bytes, more than the pipe holds: a forked reader reads it meanwhile (forked
     * before any worker thread starts) */
    static char text[1 << 20];
    pid_t reader = fork();
    if (reader == 0) {
        close(stdin_write);
        close(1); /* this process's copy of the pipe's write end */
        size_t n = 0;
        ssize_t r;
        fcntl(stdout_read, F_SETFL, fcntl(stdout_read, F_GETFL) & ~O_NONBLOCK);
        while (n < sizeof text - 1 && (r = read(stdout_read, text + n, sizeof text - 1 - n)) > 0) n += (size_t)r;
        text[n] = 0;
        /* every line is "<who>:<len>:" then len copies of 'a' + who */
        int lines = 0, whole = 1;
        for (char* line = strtok(text, "\n"); line; line = strtok(NULL, "\n")) {
            int who, len, at;
            if (sscanf(line, "%d:%d:%n", &who, &len, &at) != 2 || (int)strlen(line + at) != len) whole = 0;
            else
                for (int k = 0; k < len; k++) whole &= line[at + k] == 'a' + who;
            lines++;
        }
        fprintf(out, "lines %d whole:%d\n", lines, whole);
        _exit(lines == 1600 && whole ? 0 : 1);
    }
    close(stdout_read);
    byn_sched_run();
    byn_worker_stop();
    byn_stdout_flush();
    fflush(stdout);
    close(1);
    int status = 0;
    waitpid(reader, &status, 0);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) failed = 1;
    if (!failed) fprintf(out, "ok\n");
    return failed;
}
