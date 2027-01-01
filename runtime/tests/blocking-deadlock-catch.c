/* W2-RT-H1: Io.Blocking deadlock panics caught by Test.assertPanics (byn_panic_catch / longjmp) must not leave
 * dangling stack waiter nodes (&w) or receiver pointers on channels, AsyncMutex, or stdin.
 * Also verifies (POSIX) that concurrent scheduled read_line and unscheduled read_stdin_some safely share
 * byn_stdin_ahead under its lock (MED 2).
 * Runs cleanly under ASan/UBSan. Prints one line per scene, then "ok". */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "bayan-rt.h"
#include <stdio.h>
#include <string.h>
#ifndef _WIN32
#include <pthread.h>
#include <time.h>
#include <unistd.h>

static void sleep_ms(long ms) {
    struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };
    nanosleep(&ts, NULL);
}
#endif

static int failed;

static void fail(const char* what) {
    printf("FAIL %s\n", what);
    failed = 1;
}

static byn_str lit(const char* s) {
    return (byn_str){(const uint8_t*)s, (int64_t)strlen(s)};
}

/* ── (a) Channel send on full channel under Io.Blocking ── */

static void send_full_fn(void* env) {
    byn_channel* ch = (byn_channel*)env;
    int64_t v = 77;
    (void)byn_channel_send(ch, &v, 9);
}

static void recv_empty_fn(void* env) {
    byn_channel* ch = (byn_channel*)env;
    int64_t out = 0;
    bool got = false;
    (void)byn_channel_receive(ch, &out, &got);
}

static void scene_channel_main(void* p) {
    (void)p;
    byn_channel* ch = byn_channel_open(1, sizeof(int64_t), __FILE__, __LINE__);
    int64_t v = 42;
    if (byn_channel_send(ch, &v, 9) != 0) fail("initial send failed");

    /* Full channel send deadlocks under Io.Blocking and is caught by longjmp. */
    byn_panic_catch(send_full_fn, ch, true, lit("waits on `send`"), __FILE__, __LINE__);

    /* Draining and dropping must not dereference a dangling &w stack node from send_full_fn. */
    int64_t out = 0;
    bool got = false;
    if (byn_channel_receive(ch, &out, &got) != 0 || !got || out != 42) fail("receive after caught send failed");

    /* Empty channel receive deadlocks under Io.Blocking and is caught by longjmp. */
    byn_panic_catch(recv_empty_fn, ch, true, lit("waits on `receive`"), __FILE__, __LINE__);

    /* A subsequent send + receive must succeed (ch->receiver must not have been left set). */
    v = 99;
    if (byn_channel_send(ch, &v, 9) != 0) fail("send after caught receive failed");
    out = 0;
    got = false;
    if (byn_channel_receive(ch, &out, &got) != 0 || !got || out != 99) fail("receive after caught receive failed");

    byn_channel_sender_drop(ch);
    byn_channel_receiver_drop(ch, NULL);
}

/* ── (b) AsyncMutex lock while held by parent fiber under Io.Blocking ── */

static void lock_held_fn(void* env) {
    byn_async_mutex* m = (byn_async_mutex*)env;
    (void)byn_async_mutex_lock(m, __FILE__, __LINE__);
}

static uint32_t mutex_child(void* arg, void** payload) {
    (void)payload;
    byn_async_mutex* m = (byn_async_mutex*)arg;
    byn_panic_catch(lock_held_fn, m, true, lit("waits on `AsyncMutex.lock`"), __FILE__, __LINE__);
    return 0;
}

static void scene_mutex_main(void* p) {
    (void)p;
    byn_async_mutex* m = byn_async_mutex_new(sizeof(int64_t), __FILE__, __LINE__);
    if (byn_async_mutex_lock(m, __FILE__, __LINE__) != 0) fail("parent lock failed");
    *(int64_t*)byn_async_mutex_value(m) = 123;

    byn_scope s;
    byn_scope_open(&s, 0);
    if (byn_scope_spawn(&s, mutex_child, m) != 0) fail("mutex child spawn failed");
    if (byn_scope_exit(&s, false) != 0) fail("mutex scope exit failed");

    if (byn_async_mutex_waiting(m) != 0) fail("dangling waiter left on AsyncMutex");
    byn_async_mutex_unlock(m);
    if (byn_async_mutex_held(m)) fail("AsyncMutex still held after unlock");
    byn_async_mutex_free(m);
}

#ifndef _WIN32
/* ── (c) Stdin acquire while held by another fiber on another thread ── */

static int64_t stdin_holder_entered;
static uint8_t stdin_holder_byte;
static int64_t stdin_holder_got;

static void stdin_holder_fiber(void* p) {
    (void)p;
    __atomic_store_n(&stdin_holder_entered, 1, __ATOMIC_SEQ_CST);
    uint8_t b = 0;
    int64_t got = 0;
    if (byn_io_stdin_read(&b, 1, &got) != 0) fail("holder stdin read failed");
    stdin_holder_byte = b;
    stdin_holder_got = got;
}

static void* stdin_holder_thread(void* p) {
    (void)p;
    byn_sched_spawn(stdin_holder_fiber, NULL);
    byn_sched_run();
    return NULL;
}

static void stdin_blocked_fn(void* env) {
    (void)env;
    uint8_t b = 0;
    int64_t got = 0;
    (void)byn_io_stdin_read(&b, 1, &got);
}

static void scene_stdin_blocking_main(void* p) {
    (void)p;
    byn_panic_catch(stdin_blocked_fn, NULL, true, lit("waits on `Io.stdin`"), __FILE__, __LINE__);
}

static void scene_stdin_acquire(void) {
    int pfd[2];
    if (pipe(pfd) != 0) {
        fail("pipe failed");
        return;
    }
    int saved0 = dup(0);
    dup2(pfd[0], 0);
    close(pfd[0]);

    __atomic_store_n(&stdin_holder_entered, 0, __ATOMIC_SEQ_CST);
    pthread_t t;
    pthread_create(&t, NULL, stdin_holder_thread, NULL);
    while (!__atomic_load_n(&stdin_holder_entered, __ATOMIC_SEQ_CST)) sleep_ms(1);
    /* Give the holder fiber a brief moment to acquire byn_stdin_owner and park on fd 0. */
    sleep_ms(20);

    byn_sched_spawn(scene_stdin_blocking_main, NULL);
    byn_sched_run_io(BYN_IO_BLOCKING);

    /* Unblock the holder so byn_stdin_release() runs; a dangling &w in byn_stdin_head would UAF here. */
    if (write(pfd[1], "x", 1) != 1) fail("pipe write failed");
    pthread_join(t, NULL);
    if (stdin_holder_got != 1 || stdin_holder_byte != 'x') fail("holder got wrong byte");

    /* Also verify concurrent byn_io_stdin_read_line + byn_io_read_stdin_some on byn_stdin_ahead. */
    const char* msg = "hello\nworld";
    if (write(pfd[1], msg, strlen(msg)) != (ssize_t)strlen(msg)) fail("pipe write 2 failed");
    close(pfd[1]);
    byn_str line = {0};
    bool got_line = false;
    uint32_t st = byn_io_stdin_read_line(64, &line, &got_line, 99, &byn_general);
    if (st != 0 || !got_line || line.len != 5 || memcmp(line.ptr, "hello", 5) != 0) fail("read_line mismatch");
    byn_release(&byn_general, (void*)line.ptr);
    uint8_t rest[16];
    int64_t ngot = 0;
    if (byn_io_read_stdin_some(rest, sizeof rest, &ngot) != 0 || ngot != 5 || memcmp(rest, "world", 5) != 0)
        fail("read_stdin_some mismatch");

    dup2(saved0, 0);
    close(saved0);
}
#endif

int main(void) {
    byn_sched_spawn(scene_channel_main, NULL);
    byn_sched_run_io(BYN_IO_BLOCKING);
    printf("channel-blocking-catch ok\n");

    byn_sched_spawn(scene_mutex_main, NULL);
    byn_sched_run_io(BYN_IO_BLOCKING);
    printf("mutex-blocking-catch ok\n");

#ifndef _WIN32
    scene_stdin_acquire();
#endif
    printf("stdin-blocking-catch ok\n");

    if (!failed) printf("ok\n");
    return failed ? 1 : 0;
}
