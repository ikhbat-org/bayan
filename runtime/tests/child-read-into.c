/* Chunk reads into a caller buffer (spec 027 T162, shape (c); POSIX): `Child.read(to:)` returns each chunk with its
 * stream from both pipes, a buffer smaller than the output takes it in pieces, and null once both ended;
 * `ChildReader.read(to:)` returns what a readLine read ahead first, then reads the pipe straight into the buffer;
 * `Io.stdin.read(to:)` (byn_io_stdin_read) streams a pipe on fd 0; 4 MiB through 64 KiB buffers grows the C heap by
 * nothing (glibc mallinfo2; "heap unmeasured" elsewhere); a buffer of 0 bytes traps. Prints one line per check, then
 * "ok". An alarm ends a hung wait. Backs the T162 run/ cases. */
#if defined(__linux__) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700
#endif
#include "bayan-rt.h"
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#if defined(__GLIBC__)
#include <malloc.h>
#endif

static int failed;

static byn_str S(const char* s) {
    return (byn_str){(const uint8_t*)s, (int64_t)strlen(s)};
}

static byn_child* sh(const char* script) {
    byn_str args[2] = {S("-c"), S(script)};
    byn_child* c = NULL;
    if (byn_child_start(S("/bin/sh"), args, 2, NULL, NULL, NULL, NULL, 0, &c) != 0) {
        printf("FAIL start\n");
        exit(1);
    }
    return c;
}

static long heap(void) {
#if defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 33))
    return (long)mallinfo2().uordblks;
#else
    return -1;
#endif
}

static void combined(void* p) {
    (void)p;
    /* stderr's part waits for stdout's, so the order is fixed: out, err, out. */
    byn_child* c = sh("printf abcde; sleep 0.1; printf XY >&2; sleep 0.1; printf fg");
    char line[128] = "combined";
    size_t n = strlen(line);
    uint8_t buf[3];
    for (;;) {
        int32_t from;
        int64_t got;
        uint32_t st = byn_child_read_into(c, buf, sizeof buf, &from, &got);
        if (st) {
            n += (size_t)snprintf(line + n, sizeof line - n, " err%u", st);
            break;
        }
        if (got == 0) {
            n += (size_t)snprintf(line + n, sizeof line - n, " <null>");
            break;
        }
        n += (size_t)snprintf(line + n, sizeof line - n, " %s:%.*s", from ? "err" : "out", (int)got, (const char*)buf);
    }
    int32_t code;
    int64_t detail;
    byn_child_wait(c, &code, &detail);
    printf("%s\n", line);
}

static void reader(void* p) {
    (void)p;
    byn_child* c = sh("printf 'one\\ntwo-three\\nfour'");
    byn_child_pipe* out = byn_child_take(c, BYN_CHILD_STDOUT);
    byn_str s;
    bool got;
    uint32_t st = byn_child_pipe_read_line(out, 16, &s, &got, 98, &byn_general);
    char line[128];
    size_t n = (size_t)snprintf(line, sizeof line, "reader line:%u:[%.*s]", st, (int)s.len, (const char*)s.ptr);
    if (!st && got) byn_release(&byn_general, (void*)s.ptr);
    uint8_t buf[4];
    for (;;) {
        int64_t k;
        st = byn_child_pipe_read_into(out, buf, sizeof buf, &k);
        if (st || k == 0) {
            n += (size_t)snprintf(line + n, sizeof line - n, st ? " err%u" : " <null>", st);
            break;
        }
        for (int64_t i = 0; i < k; i++) buf[i] = buf[i] == '\n' ? '/' : buf[i];
        n += (size_t)snprintf(line + n, sizeof line - n, " [%.*s]", (int)k, (const char*)buf);
    }
    byn_child_pipe_drop(out);
    int32_t code;
    int64_t detail;
    byn_child_wait(c, &code, &detail);
    printf("%s\n", line);
}

/* 4 MiB from a child through one 64 KiB buffer: the heap is the same after as after the first chunk. */
static void stream(void* p) {
    (void)p;
    byn_child* c = sh("head -c 4194304 /dev/zero");
    byn_child_pipe* out = byn_child_take(c, BYN_CHILD_STDOUT);
    static uint8_t buf[65536];
    int64_t total = 0, k = 0;
    long first = -1;
    uint32_t st;
    while ((st = byn_child_pipe_read_into(out, buf, sizeof buf, &k)) == 0 && k > 0) {
        total += k;
        if (first < 0) first = heap();
    }
    long last = heap();
    byn_child_pipe_drop(out);
    int32_t code;
    int64_t detail;
    byn_child_wait(c, &code, &detail);
    if (first < 0 || last < 0) printf("stream %lld bytes, heap unmeasured\n", (long long)total);
    else printf("stream %lld bytes, heap grew %ld\n", (long long)total, last - first);
    if (total != 4194304 || st) failed = 1;
}

static void run(byn_fiber_fn* fn) {
    byn_sched_spawn(fn, NULL);
    byn_sched_run();
}

int main(void) {
    alarm(30);
    run(combined);
    run(reader);
    run(stream);

    /* Io.stdin.read(to:) from a pipe on fd 0, outside a fiber. */
    int in[2];
    if (pipe(in) != 0 || dup2(in[0], 0) < 0) return 2;
    close(in[0]);
    if (write(in[1], "hello", 5) != 5) return 2;
    close(in[1]);
    uint8_t b[2];
    int64_t k;
    char line[64] = "stdin";
    size_t n = strlen(line);
    for (;;) {
        uint32_t st = byn_io_stdin_read(b, sizeof b, &k);
        if (st || k == 0) {
            n += (size_t)snprintf(line + n, sizeof line - n, st ? " err%u" : " <null>", st);
            break;
        }
        n += (size_t)snprintf(line + n, sizeof line - n, " [%.*s]", (int)k, (const char*)b);
    }
    printf("%s\n", line);

    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        int dn = open("/dev/null", O_WRONLY);
        dup2(dn, 2);
        byn_io_stdin_read(b, 0, &k);
        _exit(0);
    }
    int status;
    waitpid(pid, &status, 0);
    printf("empty-buffer traps:%s\n", WIFSIGNALED(status) ? "yes" : "no");
    if (!WIFSIGNALED(status)) failed = 1;
    if (!failed) printf("ok\n");
    return failed;
}
