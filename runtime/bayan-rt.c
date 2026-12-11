/* Bayan runtime implementation. See bayan-rt.h. */
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE /* strtod_l, strtof_l */
#endif
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L /* clock_gettime under -std=c11 */
#endif
/* The ownership checker is compiled unless the build says otherwise: the toolchain passes -DBYN_NDEBUG for safe and
 * fast builds, so they carry no checker, while a debug program's C still links against a runtime compiled by hand
 * without flags. */
#if !defined(BYN_DEBUG) && !defined(BYN_NDEBUG)
#define BYN_DEBUG
#endif
#include "bayan-rt.h"

#include <errno.h>
#include <limits.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#include <mach/mach_time.h>
#include <xlocale.h>
#endif
#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#include <shellapi.h>
#include <fcntl.h>
#include <io.h>
#else
#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <spawn.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/prctl.h>
#include <sys/random.h>
#include <sys/vfs.h>
#else
/* In <stdlib.h>, but hidden by _POSIX_C_SOURCE on macOS. */
void arc4random_buf(void* buf, size_t n);
/* In <sys/fcntl.h> and <unistd.h>, hidden by _POSIX_C_SOURCE on macOS; the values are the macOS headers'. */
int flock(int fd, int op);
#ifndef LOCK_EX
#define LOCK_EX 0x02
#define LOCK_NB 0x04
#endif
#ifndef _SC_NPROCESSORS_ONLN
#define _SC_NPROCESSORS_ONLN 58
#endif
#endif
extern char** environ;
#endif

/* Windows text mode would turn each \n written to stdout or stderr into \r\n. Every path that writes either stream
 * calls this first (byn_stdout_flush precedes all the others), so the switch happens once, before the first byte. */
static void byn_stdio_binary(void) {
#ifdef _WIN32
    static bool done;
    if (done) return;
    done = true;
    _setmode(_fileno(stdout), _O_BINARY);
    _setmode(_fileno(stderr), _O_BINARY);
#endif
}

/* ── Atomics and runtime locks (spec 027 phase 2) ────────────────────────── */

/* Sequentially consistent unless named otherwise. A runtime lock is never held across a fiber switch. */
#if defined(_MSC_VER) && !defined(__clang__)
static inline int64_t byn_atomic_load(int64_t* p) { return InterlockedCompareExchange64((volatile LONG64*)p, 0, 0); }
static inline void byn_atomic_store(int64_t* p, int64_t v) { InterlockedExchange64((volatile LONG64*)p, v); }
static inline int64_t byn_atomic_add(int64_t* p, int64_t v) { return InterlockedExchangeAdd64((volatile LONG64*)p, v) + v; }
static inline int64_t byn_atomic_exchange(int64_t* p, int64_t v) { return InterlockedExchange64((volatile LONG64*)p, v); }
#ifdef BYN_ALLOC_STATS
static inline int64_t byn_atomic_add_relaxed(int64_t* p, int64_t v) { return byn_atomic_add(p, v); }
#endif
#else
static inline int64_t byn_atomic_load(int64_t* p) { return __atomic_load_n(p, __ATOMIC_SEQ_CST); }
static inline void byn_atomic_store(int64_t* p, int64_t v) { __atomic_store_n(p, v, __ATOMIC_SEQ_CST); }
static inline int64_t byn_atomic_add(int64_t* p, int64_t v) { return __atomic_add_fetch(p, v, __ATOMIC_SEQ_CST); }
static inline int64_t byn_atomic_exchange(int64_t* p, int64_t v) { return __atomic_exchange_n(p, v, __ATOMIC_SEQ_CST); }
#ifdef BYN_ALLOC_STATS
static inline int64_t byn_atomic_add_relaxed(int64_t* p, int64_t v) { return __atomic_add_fetch(p, v, __ATOMIC_RELAXED); }
#endif
#endif

#ifdef _WIN32
typedef SRWLOCK byn_lock;
#define BYN_LOCK_INIT SRWLOCK_INIT
static void byn_lock_take(byn_lock* l) { AcquireSRWLockExclusive(l); }
static void byn_lock_give(byn_lock* l) { ReleaseSRWLockExclusive(l); }
static void byn_lock_init(byn_lock* l) { InitializeSRWLock(l); }
static void byn_lock_fini(byn_lock* l) { (void)l; }
#else
typedef pthread_mutex_t byn_lock;
#define BYN_LOCK_INIT PTHREAD_MUTEX_INITIALIZER
static void byn_lock_take(byn_lock* l) {
    if (pthread_mutex_lock(l) != 0) abort();
}
static void byn_lock_give(byn_lock* l) {
    if (pthread_mutex_unlock(l) != 0) abort();
}
static void byn_lock_init(byn_lock* l) {
    if (pthread_mutex_init(l, NULL) != 0) byn_panic("cannot create a lock", NULL, 0);
}
static void byn_lock_fini(byn_lock* l) {
    pthread_mutex_destroy(l);
}
#endif

/* ── Panics ──────────────────────────────────────────────────────────────── */

/* The panic in progress: its message (copied, since it may live in the panicking frame the handlers jump over) and
 * location. A second panic while it is set comes from a handler or `Panic.handler`, and aborts at once with both. */
static _Thread_local bool byn_panicking;
static _Thread_local char byn_panic_text[1024];
static _Thread_local byn_panic_info byn_panic_now;
static _Thread_local const char* byn_panic_file;
static _Thread_local int byn_panic_line;
_Thread_local byn_panic_handler* byn_panic_handlers;
void (*byn_on_panic)(byn_panic_info);
void (*byn_cov_flush)(void);

static void byn_cov_flush_once(void) {
    void (*flush)(void) = byn_cov_flush;
    byn_cov_flush = NULL;
    if (flush) flush();
}

static void byn_panic_print(const char* prefix, const uint8_t* msg, size_t len, const char* file, int line) {
    byn_stdio_binary();
    fputs(prefix, stderr);
    fwrite(msg, 1, len, stderr);
    if (file) fprintf(stderr, "\n  at %s:%d\n", file, line);
    else fputc('\n', stderr);
}

static void byn_shield_drop_all(void);

/* The last message kept whole past byn_panic_text (byn_panic_with_diff): malloc'd, never freed (byn_panic_raise_as);
 * held here so it stays reachable. */
static _Thread_local uint8_t* byn_panic_long;

static BYN_NORETURN void byn_panic_raise_as(const uint8_t* msg, size_t len, const char* file, int line, uint8_t* owned);
/* Set by the first panic of the process, on whichever worker (spec 027 P7). */
static int64_t byn_aborting;
/* Set on the thread whose panic set byn_aborting: its other fibers' panics run as before instead of waiting. */
static _Thread_local bool byn_aborting_here;

/* A second worker's panic: parks this thread until the first one's abort ends the process. */
static BYN_NORETURN void byn_abort_wait(void) {
    for (;;) {
#ifdef _WIN32
        Sleep(INFINITE);
#else
        pause();
#endif
    }
}

int64_t byn_panic_aborting(void) {
    return byn_atomic_load(&byn_aborting);
}

static BYN_NORETURN void byn_panic_raise(const uint8_t* msg, size_t len, const char* file, int line) {
    byn_panic_raise_as(msg, len, file, line, NULL);
}

/* With `owned` (malloc'd `msg`), the message is kept whole instead of copied and cut. */
static BYN_NORETURN void byn_panic_raise_as(const uint8_t* msg, size_t len, const char* file, int line, uint8_t* owned) {
    if (byn_panicking) {
        byn_kill_all_children(); /* R12c: no streamed child outlives the abort, even if a flush below never returns */
        byn_stdout_flush();
        byn_panic_print("panic: ", byn_panic_now.message.ptr, (size_t)byn_panic_now.message.len, byn_panic_file, byn_panic_line);
        byn_panic_print("panic in a panic handler: ", msg, len, file, line);
        fflush(stderr);
        byn_cov_flush_once();
        abort();
    }
    /* One abort for the process (spec 027 P7, R12c): the first worker to panic sets the flag and goes on; a worker
     * that panics meanwhile runs none of its handlers and waits for that abort. Another fiber of the first worker
     * (its `defer` handler may suspend) goes on as in phase 1. */
    if (byn_atomic_exchange(&byn_aborting, 1)) {
        if (!byn_aborting_here) byn_abort_wait();
    } else {
        byn_aborting_here = true;
    }
    byn_stdout_flush();
    byn_panicking = true;
    byn_shield_drop_all();
    if (owned) {
        /* Not freed: another fiber's panic may still show the previous one (byn_fiber_swap_state keeps its pointer),
         * and a panic is not recovered, so at most one per panicking fiber is kept. */
        byn_panic_long = owned;
        byn_panic_now.message = (byn_str){owned, (int64_t)len};
        byn_panic_file = file;
        byn_panic_line = line;
        byn_panic_resume();
    }
    if (len > sizeof byn_panic_text) {
        // Cut at a code-point boundary: while the first byte dropped is a continuation byte, drop one more.
        len = sizeof byn_panic_text;
        while (len > 0 && (msg[len] & 0xC0) == 0x80) len--;
    }
    memcpy(byn_panic_text, msg, len);
    byn_panic_now.message = (byn_str){(const uint8_t*)byn_panic_text, (int64_t)len};
    byn_panic_file = file;
    byn_panic_line = line;
    byn_panic_resume();
}

byn_panic_info byn_panic_current(void) { return byn_panic_now; }

void byn_panic_resume(void) {
    byn_cb_close_at_exit(); /* rule 20: on abort the registry closes before any handler, the hook or a flush runs */
#ifndef __wasi__
    byn_panic_handler* h = byn_panic_handlers;
    if (h) {
        byn_panic_handlers = h->prev;
        longjmp(h->jump, 1);
    }
#endif
    byn_kill_all_children(); /* R12c: no streamed child outlives the abort, even if the hook or a flush never returns */
    void (*hook)(byn_panic_info) = byn_on_panic;
    byn_on_panic = NULL;
    if (hook) hook(byn_panic_now);
    byn_stdout_flush();
    byn_panic_print("panic: ", byn_panic_now.message.ptr, (size_t)byn_panic_now.message.len, byn_panic_file, byn_panic_line);
    fflush(stderr);
    byn_cov_flush_once();
    abort();
}

void byn_panic(const char* msg, const char* file, int line) {
    byn_panic_raise((const uint8_t*)msg, strlen(msg), file, line);
}

void byn_panic_str(byn_str msg, const char* file, int line) {
    byn_panic_raise(msg.ptr, (size_t)msg.len, file, line);
}

void byn_todo_str(byn_str msg, const char* file, int line) {
    byn_stdout_flush();
    fputs("pending: ", stderr);
    fwrite(msg.ptr, 1, (size_t)msg.len, stderr);
    if (file) fprintf(stderr, "\n  at %s:%d\n", file, line);
    else fputc('\n', stderr);
    fflush(stderr);
    exit(4);
}

void byn_unreachable(const char* file, int line) {
    byn_panic("reached code the compiler proved unreachable", file, line);
}

/* ── Ownership checker ───────────────────────────────────────────────────── */

#ifdef BYN_DEBUG
/* Owned storage by address: an open-addressed table with linear probing; a free slot has NULL storage. */
typedef struct byn_own_rec {
    const void* storage;
    const void* place;
    const char* type;
    const char* file;
    int line;
} byn_own_rec;

static byn_own_rec* byn_own_table;
static size_t byn_own_cap;
static size_t byn_own_count;

static size_t byn_own_home(const void* storage) {
    return (size_t)(((uint64_t)(uintptr_t)storage * UINT64_C(0x9E3779B97F4A7C15)) >> 20) & (byn_own_cap - 1);
}

static byn_own_rec* byn_own_find(const void* storage) {
    if (byn_own_cap == 0) return NULL;
    for (size_t s = byn_own_home(storage);; s = (s + 1) & (byn_own_cap - 1)) {
        if (byn_own_table[s].storage == storage) return &byn_own_table[s];
        if (!byn_own_table[s].storage) return NULL;
    }
}

static byn_own_rec* byn_own_insert(const void* storage) {
    byn_own_rec* r = byn_own_find(storage);
    if (r) return r;
    if ((byn_own_count + 1) * 2 > byn_own_cap) {
        byn_own_rec* old = byn_own_table;
        size_t n = byn_own_cap;
        byn_own_cap = n ? n * 2 : 1024;
        byn_own_table = (byn_own_rec*)calloc(byn_own_cap, sizeof *byn_own_table);
        if (!byn_own_table) byn_panic("out of memory", NULL, 0);
        for (size_t i = 0; i < n; i++) {
            if (!old[i].storage) continue;
            size_t s = byn_own_home(old[i].storage);
            while (byn_own_table[s].storage) s = (s + 1) & (byn_own_cap - 1);
            byn_own_table[s] = old[i];
        }
        free(old);
    }
    size_t s = byn_own_home(storage);
    while (byn_own_table[s].storage) s = (s + 1) & (byn_own_cap - 1);
    byn_own_table[s].storage = storage;
    byn_own_table[s].place = NULL;
    byn_own_count++;
    return &byn_own_table[s];
}

/* Backward-shift deletion: later entries of the probe run move into the hole. */
static void byn_own_remove(byn_own_rec* r) {
    size_t mask = byn_own_cap - 1;
    size_t i = (size_t)(r - byn_own_table);
    for (size_t j = (i + 1) & mask; byn_own_table[j].storage; j = (j + 1) & mask) {
        size_t home = byn_own_home(byn_own_table[j].storage);
        if (((j - home) & mask) >= ((j - i) & mask)) {
            byn_own_table[i] = byn_own_table[j];
            i = j;
        }
    }
    memset(&byn_own_table[i], 0, sizeof byn_own_table[i]);
    byn_own_count--;
}

void byn_own_claim(const void* storage, const void* place, const char* type, const char* file, int line) {
    if (!storage) return;
    byn_own_rec* r = byn_own_insert(storage);
    if (r->place == place) return;
    if (r->place) {
        char msg[512];
        int n = snprintf(msg, sizeof msg, "second owner of %s: owned since %s:%d", type, r->file, r->line);
        byn_panic_raise((const uint8_t*)msg, n < 0 ? 0 : (size_t)n < sizeof msg ? (size_t)n : sizeof msg - 1, file, line);
    }
    r->place = place;
    r->type = type;
    r->file = file;
    r->line = line;
}

void byn_own_release(const void* storage) {
    byn_own_rec* r = storage ? byn_own_find(storage) : NULL;
    if (r) byn_own_remove(r);
}

void byn_own_drop(const void* storage, const void* place) {
    byn_own_rec* r = storage ? byn_own_find(storage) : NULL;
    if (r && r->place == place) byn_own_remove(r);
}

void byn_own_read(const byn_own_slot* slot, const char* type, const char* file, int line) {
    if (BYN_UNLIKELY(slot->line != 0)) {
        char msg[512];
        int n = snprintf(msg, sizeof msg, "use of moved %s: moved at %s:%d", type, slot->file, slot->line);
        byn_panic_raise((const uint8_t*)msg, n < 0 ? 0 : (size_t)n < sizeof msg ? (size_t)n : sizeof msg - 1, file, line);
    }
}

void byn_own_rekey(const void* from, const void* to) {
    if (from == to) return;
    /* Nothing stale may stay at the new address; released first, as its backward shift can move `from`. */
    byn_own_release(to);
    byn_own_rec* r = from ? byn_own_find(from) : NULL;
    if (!r) return;
    byn_own_rec moved = *r;
    byn_own_remove(r);
    moved.storage = to;
    *byn_own_insert(to) = moved;
}

void byn_own_forget(const void* lo, const void* hi) {
    for (size_t i = 0; i < byn_own_cap; i++)
        while (byn_own_table[i].storage && (const uint8_t*)byn_own_table[i].storage >= (const uint8_t*)lo
               && (const uint8_t*)byn_own_table[i].storage < (const uint8_t*)hi)
            byn_own_remove(&byn_own_table[i]);
}
#endif

/* ── Output ──────────────────────────────────────────────────────────────── */

/* The stdout buffer, the process's: every worker writes it under byn_out_lock, held for one `print` (its text and its
 * newline) or one flush, so no call's bytes are split by another worker's (spec 027 P7). Never held across a switch. */
static uint8_t byn_out_buf[1 << 14];
static int64_t byn_out_len;
static byn_lock byn_out_lock = BYN_LOCK_INIT;

static void byn_stdout_flush_locked(void) {
    byn_stdio_binary();
    if (byn_out_len > 0) fwrite(byn_out_buf, 1, (size_t)byn_out_len, stdout);
    byn_out_len = 0;
    fflush(stdout);
}

static void byn_out_locked(const uint8_t* p, int64_t n) {
    if (n <= 0) return; /* an empty string has a null pointer; memcpy(NULL, 0) is undefined */
    if (byn_out_len + n > (int64_t)sizeof byn_out_buf) {
        byn_stdout_flush_locked();
        if (n > (int64_t)sizeof byn_out_buf) {
            fwrite(p, 1, (size_t)n, stdout);
            return;
        }
    }
    memcpy(byn_out_buf + byn_out_len, p, (size_t)n);
    byn_out_len += n;
}

static void byn_out(const uint8_t* p, int64_t n) {
    byn_lock_take(&byn_out_lock);
    byn_out_locked(p, n);
    byn_lock_give(&byn_out_lock);
}

/* p then a newline, as one write to the buffer. */
static void byn_out_line(const uint8_t* p, int64_t n) {
    byn_lock_take(&byn_out_lock);
    byn_out_locked(p, n);
    byn_out_locked((const uint8_t*)"\n", 1);
    byn_lock_give(&byn_out_lock);
}

void byn_stdout_flush(void) {
    byn_lock_take(&byn_out_lock);
    byn_stdout_flush_locked();
    byn_lock_give(&byn_out_lock);
}

static void byn_err(const uint8_t* p, int64_t n) {
    byn_stdout_flush();
    fwrite(p, 1, (size_t)n, stderr);
}

void byn_print(byn_builtin_Stream stream, byn_str s) {
    if (stream == 1) {
        byn_err(s.ptr, s.len);
        byn_err((const uint8_t*)"\n", 1);
        fflush(stderr);
        return;
    }
    byn_out_line(s.ptr, s.len);
}

void byn_report_error(byn_str summary) {
    byn_stdout_flush();
    fputs("error: ", stderr);
    fwrite(summary.ptr, 1, (size_t)summary.len, stderr);
    fputc('\n', stderr);
    fflush(stderr);
}

void byn_log(byn_builtin_LogLevel level, byn_str text) {
    static const char* const names[] = {"debug: ", "info: ", "warn: ", "error: "};
    byn_stdout_flush();
    fputs(names[level & 3], stderr);
    for (int64_t i = 0; i < text.len; i++) {
        uint8_t b = text.ptr[i];
        if (b == '\n') fputs("\\n", stderr);
        else if (b == '\\') fputs("\\\\", stderr);
        else if (b == '\r') fputs("\\r", stderr);
        else if (b == '\t') fputs("\\t", stderr);
        else if (b < 0x20 || b == 0x7F) fprintf(stderr, "\\u{%X}", b);
        else fputc(b, stderr);
    }
    fputc('\n', stderr);
    fflush(stderr);
}

void byn_w_bytes(byn_writer* w, const uint8_t* p, int64_t n) {
    while (n > 0) {
        int64_t room = w->cap - w->len;
        if (room >= n) {
            memcpy(w->buf + w->len, p, (size_t)n);
            w->len += n;
            return;
        }
        switch (w->mode) {
        case BYN_WRITE_STDOUT:
            byn_out(w->buf, w->len);
            w->len = 0;
            if (n > w->cap) {
                byn_out(p, n);
                return;
            }
            break;
        case BYN_WRITE_STDERR:
            byn_err(w->buf, w->len);
            w->len = 0;
            if (n > w->cap) {
                byn_err(p, n);
                return;
            }
            break;
        case BYN_WRITE_TRUNCATE:
            memcpy(w->buf + w->len, p, (size_t)room);
            w->len = w->cap;
            return;
        case BYN_WRITE_STRICT:
            byn_panic("StrBuf is full", w->file, w->line);
        case BYN_WRITE_OVER:
        case BYN_WRITE_GROW: {
            int64_t grown = w->cap < 16 ? 16 : w->cap * 2;
            if (grown < w->len + n) grown = w->len + n;
            /* A fresh block, not a resize: text already taken with asString() keeps pointing at the old one.
             * The checker relies on this (Q745): append after finish() or view is allowed (runtime/tests/strbuf-grow.c). */
            uint8_t* p = (uint8_t*)w->alloc->resize(w->alloc, NULL, 0, grown);
            if (w->len > 0) memcpy(p, w->buf, (size_t)w->len);
#ifdef BYN_DEBUG
            /* Borrowed bytes belong to their owner, which keeps its claim. */
            if (w->mode == BYN_WRITE_GROW) byn_own_rekey(w->buf, p);
#endif
            w->mode = BYN_WRITE_GROW;
            w->buf = p;
            w->cap = grown;
            break;
        }
        }
    }
}

void byn_w_println(byn_writer* w) {
    if (w->mode == BYN_WRITE_STDERR) {
        byn_err(w->buf, w->len);
        byn_err((const uint8_t*)"\n", 1);
        fflush(stderr);
    } else {
        byn_out_line(w->buf, w->len);
    }
    w->len = 0;
}

void byn_w_str(byn_writer* w, byn_str s) { byn_w_bytes(w, s.ptr, s.len); }

void byn_w_u64(byn_writer* w, uint64_t v) {
    uint8_t digits[20];
    int n = 0;
    do {
        digits[19 - n++] = (uint8_t)('0' + v % 10);
        v /= 10;
    } while (v != 0);
    byn_w_bytes(w, digits + 20 - n, n);
}

void byn_w_i64(byn_writer* w, int64_t v) {
    if (v < 0) {
        byn_w_bytes(w, (const uint8_t*)"-", 1);
        byn_w_u64(w, (uint64_t)0 - (uint64_t)v);
    } else {
        byn_w_u64(w, (uint64_t)v);
    }
}

/* Shortest text that reads back as the same value: fixed notation for 1e-5 <= |v| < 1e15
 * (.NET's thresholds), otherwise d.ddde<exp> with a lowercase `e`, no `+` and no leading
 * zeros, so the text is a valid Bayan literal and valid JSON. nan, inf, -inf, -0. */
static void byn_w_float(byn_writer* w, double v, int max_digits, bool single) {
    char sci[40], out[64];
    if (v != v) {
        byn_w_bytes(w, (const uint8_t*)"nan", 3);
        return;
    }
    if (v == 1.0 / 0.0 || v == -1.0 / 0.0) {
        if (v < 0) byn_w_bytes(w, (const uint8_t*)"-", 1);
        byn_w_bytes(w, (const uint8_t*)"inf", 3);
        return;
    }
    if (v == 0) {
        if (1.0 / v < 0) byn_w_bytes(w, (const uint8_t*)"-", 1);
        byn_w_bytes(w, (const uint8_t*)"0", 1);
        return;
    }
    for (int p = 1; p <= max_digits; p++) {
        snprintf(sci, sizeof sci, "%.*e", p - 1, v);
        double back = strtod(sci, NULL);
        if (single ? (float)back == (float)v : back == v) break;
    }
    /* sci is [-]d[.ddd]e[+-]xx: collect the digits and the exponent. */
    char digits[24];
    int n = 0, i = 0, len = 0;
    bool negative = sci[0] == '-';
    if (negative) i++;
    for (; sci[i] && sci[i] != 'e'; i++)
        if (sci[i] != '.') digits[n++] = sci[i];
    int exp = atoi(sci + i + 1);
    while (n > 1 && digits[n - 1] == '0') n--;
    if (negative) out[len++] = '-';
    if (exp >= 15 || exp < -5) {
        out[len++] = digits[0];
        if (n > 1) {
            out[len++] = '.';
            for (int k = 1; k < n; k++) out[len++] = digits[k];
        }
        len += snprintf(out + len, sizeof out - (size_t)len, "e%d", exp);
    } else if (exp < 0) {
        out[len++] = '0';
        out[len++] = '.';
        for (int k = 0; k < -exp - 1; k++) out[len++] = '0';
        for (int k = 0; k < n; k++) out[len++] = digits[k];
    } else {
        for (int k = 0; k <= exp || k < n; k++) {
            if (k == exp + 1) out[len++] = '.';
            out[len++] = k < n ? digits[k] : '0';
        }
    }
    byn_w_bytes(w, (const uint8_t*)out, len);
}

void byn_w_f64(byn_writer* w, double v) { byn_w_float(w, v, 17, false); }
void byn_w_f32(byn_writer* w, float v) { byn_w_float(w, v, 9, true); }

void byn_w_bool(byn_writer* w, bool v) {
    if (v) byn_w_bytes(w, (const uint8_t*)"true", 4);
    else byn_w_bytes(w, (const uint8_t*)"false", 5);
}

void byn_w_char(byn_writer* w, uint32_t c) {
    uint8_t b[4];
    int n;
    if (c < 0x80) { b[0] = (uint8_t)c; n = 1; }
    else if (c < 0x800) { b[0] = (uint8_t)(0xC0 | c >> 6); b[1] = (uint8_t)(0x80 | (c & 0x3F)); n = 2; }
    else if (c < 0x10000) {
        b[0] = (uint8_t)(0xE0 | c >> 12); b[1] = (uint8_t)(0x80 | (c >> 6 & 0x3F)); b[2] = (uint8_t)(0x80 | (c & 0x3F)); n = 3;
    } else {
        b[0] = (uint8_t)(0xF0 | c >> 18); b[1] = (uint8_t)(0x80 | (c >> 12 & 0x3F));
        b[2] = (uint8_t)(0x80 | (c >> 6 & 0x3F)); b[3] = (uint8_t)(0x80 | (c & 0x3F)); n = 4;
    }
    byn_w_bytes(w, b, n);
}

/* ── Strings ─────────────────────────────────────────────────────────────── */

bool byn_str_eq(byn_str a, byn_str b) {
    return a.len == b.len && (a.len == 0 || memcmp(a.ptr, b.ptr, (size_t)a.len) == 0);
}

int byn_str_cmp(byn_str a, byn_str b) {
    int64_t n = a.len < b.len ? a.len : b.len;
    int c = n == 0 ? 0 : memcmp(a.ptr, b.ptr, (size_t)n);
    if (c != 0) return c < 0 ? -1 : 1;
    return a.len < b.len ? -1 : a.len > b.len ? 1 : 0;
}

bool byn_str_starts_with(byn_str s, byn_str prefix) {
    return prefix.len <= s.len && (prefix.len == 0 || memcmp(s.ptr, prefix.ptr, (size_t)prefix.len) == 0);
}

bool byn_str_ends_with(byn_str s, byn_str suffix) {
    return suffix.len <= s.len && (suffix.len == 0 || memcmp(s.ptr + s.len - suffix.len, suffix.ptr, (size_t)suffix.len) == 0);
}

bool byn_str_contains(byn_str s, byn_str text) {
    if (text.len == 0) return true;
    for (int64_t i = 0; i + text.len <= s.len; i++)
        if (memcmp(s.ptr + i, text.ptr, (size_t)text.len) == 0) return true;
    return false;
}

int64_t byn_str_rune_count(byn_str s) {
    int64_t n = 0;
    for (int64_t i = 0; i < s.len; i++)
        if ((s.ptr[i] & 0xC0) != 0x80) n++;
    return n;
}

bool byn_str_is_ascii(byn_str s) {
    for (int64_t i = 0; i < s.len; i++)
        if (s.ptr[i] >= 0x80) return false;
    return true;
}

uint32_t byn_str_next(byn_str s, int64_t* pos) {
    const uint8_t* p = s.ptr + *pos;
    uint32_t c = p[0];
    int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
    if (n == 2) c = (c & 0x1F) << 6 | (p[1] & 0x3F);
    else if (n == 3) c = (c & 0x0F) << 12 | (uint32_t)(p[1] & 0x3F) << 6 | (p[2] & 0x3F);
    else if (n == 4) c = (c & 0x07) << 18 | (uint32_t)(p[1] & 0x3F) << 12 | (uint32_t)(p[2] & 0x3F) << 6 | (p[3] & 0x3F);
    *pos += n;
    return c;
}

static bool byn_is_boundary(byn_str s, int64_t i) {
    return i == 0 || i == s.len || (s.ptr[i] & 0xC0) != 0x80;
}

byn_str byn_str_slice(byn_str s, int64_t start, int64_t end, const char* file, int line) {
    byn_slice_check(start, end, s.len, file, line);
    if (!byn_is_boundary(s, start) || !byn_is_boundary(s, end)) byn_panic("string slice splits a code point", file, line);
    return (byn_str){s.ptr + start, end - start};
}

static int64_t byn_find(byn_str s, byn_str x, int64_t from) {
    for (int64_t i = from; i + x.len <= s.len; i++)
        if (x.len == 0 || memcmp(s.ptr + i, x.ptr, (size_t)x.len) == 0) return i;
    return -1;
}

int64_t byn_str_position(byn_str s, byn_str x, int64_t from, const char* file, int line) {
    byn_slice_check(from, s.len, s.len, file, line);
    return byn_find(s, x, from);
}

int64_t byn_str_last_position(byn_str s, byn_str x) {
    for (int64_t i = s.len - x.len; i >= 0; i--)
        if (x.len == 0 || memcmp(s.ptr + i, x.ptr, (size_t)x.len) == 0) return i;
    return -1;
}

int64_t byn_str_count(byn_str s, byn_str x) {
    if (x.len == 0) return 0;
    int64_t n = 0;
    for (int64_t i = byn_find(s, x, 0); i >= 0; i = byn_find(s, x, i + x.len)) n++;
    return n;
}

static bool byn_is_space(uint8_t c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f';
}

byn_str byn_str_trimmed(byn_str s, int32_t edge) {
    int64_t a = 0, b = s.len;
    if (edge != 1) while (a < b && byn_is_space(s.ptr[a])) a++;
    if (edge != 0) while (b > a && byn_is_space(s.ptr[b - 1])) b--;
    return (byn_str){s.ptr + a, b - a};
}

static bool byn_rune_in(uint32_t c, const uint32_t* runes, int64_t n) {
    for (int64_t i = 0; i < n; i++)
        if (runes[i] == c) return true;
    return false;
}

byn_str byn_str_trimmed_by(byn_str s, const uint32_t* runes, int64_t n) {
    int64_t a = 0, b = s.len;
    while (a < b) {
        int64_t next = a;
        if (!byn_rune_in(byn_str_next(s, &next), runes, n)) break;
        a = next;
    }
    while (b > a) {
        int64_t start = b - 1;
        while (start > a && (s.ptr[start] & 0xC0) == 0x80) start--;
        int64_t p = start;
        if (!byn_rune_in(byn_str_next(s, &p), runes, n)) break;
        b = start;
    }
    return (byn_str){s.ptr + a, b - a};
}

bool byn_str_eq_caseless(byn_str a, byn_str b) {
    if (a.len != b.len) return false;
    for (int64_t i = 0; i < a.len; i++) {
        uint8_t x = a.ptr[i], y = b.ptr[i];
        if (x >= 'A' && x <= 'Z') x += 32;
        if (y >= 'A' && y <= 'Z') y += 32;
        if (x != y) return false;
    }
    return true;
}

byn_str byn_str_replaced(byn_str s, byn_str x, byn_str y, byn_alloc* to, const char* file, int line) {
    if (x.len == 0) byn_panic("replaced with an empty string to find", file, line);
    int64_t len;
    if (__builtin_mul_overflow(byn_str_count(s, x), y.len - x.len, &len) || __builtin_add_overflow(s.len, len, &len))
        byn_panic("replaced text is too long", file, line);
    if (len == 0) return (byn_str){NULL, 0};
    uint8_t* out = to->resize(to, NULL, 0, len);
    int64_t o = 0, i = 0;
    for (int64_t at = byn_find(s, x, 0); at >= 0; i = at + x.len, at = byn_find(s, x, i)) {
        memcpy(out + o, s.ptr + i, (size_t)(at - i));
        o += at - i;
        if (y.len > 0) memcpy(out + o, y.ptr, (size_t)y.len);
        o += y.len;
    }
    if (s.len > i) memcpy(out + o, s.ptr + i, (size_t)(s.len - i));
    return (byn_str){out, len};
}

byn_str byn_str_repeated(byn_str s, int64_t n, byn_alloc* to, const char* file, int line) {
    if (n < 0) byn_panic("repeated a negative number of times", file, line);
    if (n == 0 || s.len == 0) return (byn_str){NULL, 0};
    if (s.len > INT64_MAX / n) byn_panic("repeated text is too long", file, line);
    uint8_t* out = to->resize(to, NULL, 0, s.len * n);
    for (int64_t i = 0; i < n; i++) memcpy(out + i * s.len, s.ptr, (size_t)s.len);
    return (byn_str){out, s.len * n};
}

byn_str byn_str_joined(const byn_str* xs, int64_t n, byn_str sep, byn_alloc* to) {
    int64_t len = 0;
    if (n > 0 && __builtin_mul_overflow(n - 1, sep.len, &len)) byn_panic("joined text is too long", NULL, 0);
    for (int64_t i = 0; i < n; i++)
        if (__builtin_add_overflow(len, xs[i].len, &len)) byn_panic("joined text is too long", NULL, 0);
    if (len == 0) return (byn_str){NULL, 0};
    uint8_t* out = to->resize(to, NULL, 0, len);
    int64_t o = 0;
    for (int64_t i = 0; i < n; i++) {
        if (i > 0 && sep.len > 0) memcpy(out + o, sep.ptr, (size_t)sep.len), o += sep.len;
        if (xs[i].len > 0) memcpy(out + o, xs[i].ptr, (size_t)xs[i].len), o += xs[i].len;
    }
    return (byn_str){out, len};
}

byn_str byn_str_take_runes(byn_str s, int64_t n, const char* file, int line) {
    if (n < 0) byn_panic("take with a negative count", file, line);
    int64_t pos = 0;
    while (n-- > 0 && pos < s.len) byn_str_next(s, &pos);
    return (byn_str){s.ptr, pos};
}

byn_str byn_str_skip_runes(byn_str s, int64_t n, const char* file, int line) {
    byn_str head = byn_str_take_runes(s, n, file, line);
    return (byn_str){s.ptr + head.len, s.len - head.len};
}

byn_str byn_str_take_last_runes(byn_str s, int64_t n, const char* file, int line) {
    if (n < 0) byn_panic("takeLast with a negative count", file, line);
    int64_t pos = s.len;
    while (n-- > 0 && pos > 0) {
        pos--;
        while (pos > 0 && (s.ptr[pos] & 0xC0) == 0x80) pos--;
    }
    return (byn_str){s.ptr + pos, s.len - pos};
}

/* c as UTF-8 into b; the byte count. */
static int byn_utf8_put(uint8_t b[4], uint32_t c) {
    if (c < 0x80) { b[0] = (uint8_t)c; return 1; }
    if (c < 0x800) { b[0] = (uint8_t)(0xC0 | c >> 6); b[1] = (uint8_t)(0x80 | (c & 0x3F)); return 2; }
    if (c < 0x10000) {
        b[0] = (uint8_t)(0xE0 | c >> 12); b[1] = (uint8_t)(0x80 | (c >> 6 & 0x3F)); b[2] = (uint8_t)(0x80 | (c & 0x3F));
        return 3;
    }
    b[0] = (uint8_t)(0xF0 | c >> 18); b[1] = (uint8_t)(0x80 | (c >> 12 & 0x3F));
    b[2] = (uint8_t)(0x80 | (c >> 6 & 0x3F)); b[3] = (uint8_t)(0x80 | (c & 0x3F));
    return 4;
}

/* BEGIN generated by scripts/unicode/gen-lowercase.py from UnicodeData.txt 16.0.0; do not edit. */
/* Simple lowercase (field 13) and uppercase (field 12) mappings, sorted by code point; U+0130 and U+0131 map to
 * themselves, as in .NET's invariant casing. */
static const uint32_t byn_lower_map[][2] = {
    {0x41, 0x61}, {0x42, 0x62}, {0x43, 0x63}, {0x44, 0x64}, {0x45, 0x65}, {0x46, 0x66},
    {0x47, 0x67}, {0x48, 0x68}, {0x49, 0x69}, {0x4A, 0x6A}, {0x4B, 0x6B}, {0x4C, 0x6C},
    {0x4D, 0x6D}, {0x4E, 0x6E}, {0x4F, 0x6F}, {0x50, 0x70}, {0x51, 0x71}, {0x52, 0x72},
    {0x53, 0x73}, {0x54, 0x74}, {0x55, 0x75}, {0x56, 0x76}, {0x57, 0x77}, {0x58, 0x78},
    {0x59, 0x79}, {0x5A, 0x7A}, {0xC0, 0xE0}, {0xC1, 0xE1}, {0xC2, 0xE2}, {0xC3, 0xE3},
    {0xC4, 0xE4}, {0xC5, 0xE5}, {0xC6, 0xE6}, {0xC7, 0xE7}, {0xC8, 0xE8}, {0xC9, 0xE9},
    {0xCA, 0xEA}, {0xCB, 0xEB}, {0xCC, 0xEC}, {0xCD, 0xED}, {0xCE, 0xEE}, {0xCF, 0xEF},
    {0xD0, 0xF0}, {0xD1, 0xF1}, {0xD2, 0xF2}, {0xD3, 0xF3}, {0xD4, 0xF4}, {0xD5, 0xF5},
    {0xD6, 0xF6}, {0xD8, 0xF8}, {0xD9, 0xF9}, {0xDA, 0xFA}, {0xDB, 0xFB}, {0xDC, 0xFC},
    {0xDD, 0xFD}, {0xDE, 0xFE}, {0x100, 0x101}, {0x102, 0x103}, {0x104, 0x105}, {0x106, 0x107},
    {0x108, 0x109}, {0x10A, 0x10B}, {0x10C, 0x10D}, {0x10E, 0x10F}, {0x110, 0x111}, {0x112, 0x113},
    {0x114, 0x115}, {0x116, 0x117}, {0x118, 0x119}, {0x11A, 0x11B}, {0x11C, 0x11D}, {0x11E, 0x11F},
    {0x120, 0x121}, {0x122, 0x123}, {0x124, 0x125}, {0x126, 0x127}, {0x128, 0x129}, {0x12A, 0x12B},
    {0x12C, 0x12D}, {0x12E, 0x12F}, {0x132, 0x133}, {0x134, 0x135}, {0x136, 0x137}, {0x139, 0x13A},
    {0x13B, 0x13C}, {0x13D, 0x13E}, {0x13F, 0x140}, {0x141, 0x142}, {0x143, 0x144}, {0x145, 0x146},
    {0x147, 0x148}, {0x14A, 0x14B}, {0x14C, 0x14D}, {0x14E, 0x14F}, {0x150, 0x151}, {0x152, 0x153},
    {0x154, 0x155}, {0x156, 0x157}, {0x158, 0x159}, {0x15A, 0x15B}, {0x15C, 0x15D}, {0x15E, 0x15F},
    {0x160, 0x161}, {0x162, 0x163}, {0x164, 0x165}, {0x166, 0x167}, {0x168, 0x169}, {0x16A, 0x16B},
    {0x16C, 0x16D}, {0x16E, 0x16F}, {0x170, 0x171}, {0x172, 0x173}, {0x174, 0x175}, {0x176, 0x177},
    {0x178, 0xFF}, {0x179, 0x17A}, {0x17B, 0x17C}, {0x17D, 0x17E}, {0x181, 0x253}, {0x182, 0x183},
    {0x184, 0x185}, {0x186, 0x254}, {0x187, 0x188}, {0x189, 0x256}, {0x18A, 0x257}, {0x18B, 0x18C},
    {0x18E, 0x1DD}, {0x18F, 0x259}, {0x190, 0x25B}, {0x191, 0x192}, {0x193, 0x260}, {0x194, 0x263},
    {0x196, 0x269}, {0x197, 0x268}, {0x198, 0x199}, {0x19C, 0x26F}, {0x19D, 0x272}, {0x19F, 0x275},
    {0x1A0, 0x1A1}, {0x1A2, 0x1A3}, {0x1A4, 0x1A5}, {0x1A6, 0x280}, {0x1A7, 0x1A8}, {0x1A9, 0x283},
    {0x1AC, 0x1AD}, {0x1AE, 0x288}, {0x1AF, 0x1B0}, {0x1B1, 0x28A}, {0x1B2, 0x28B}, {0x1B3, 0x1B4},
    {0x1B5, 0x1B6}, {0x1B7, 0x292}, {0x1B8, 0x1B9}, {0x1BC, 0x1BD}, {0x1C4, 0x1C6}, {0x1C5, 0x1C6},
    {0x1C7, 0x1C9}, {0x1C8, 0x1C9}, {0x1CA, 0x1CC}, {0x1CB, 0x1CC}, {0x1CD, 0x1CE}, {0x1CF, 0x1D0},
    {0x1D1, 0x1D2}, {0x1D3, 0x1D4}, {0x1D5, 0x1D6}, {0x1D7, 0x1D8}, {0x1D9, 0x1DA}, {0x1DB, 0x1DC},
    {0x1DE, 0x1DF}, {0x1E0, 0x1E1}, {0x1E2, 0x1E3}, {0x1E4, 0x1E5}, {0x1E6, 0x1E7}, {0x1E8, 0x1E9},
    {0x1EA, 0x1EB}, {0x1EC, 0x1ED}, {0x1EE, 0x1EF}, {0x1F1, 0x1F3}, {0x1F2, 0x1F3}, {0x1F4, 0x1F5},
    {0x1F6, 0x195}, {0x1F7, 0x1BF}, {0x1F8, 0x1F9}, {0x1FA, 0x1FB}, {0x1FC, 0x1FD}, {0x1FE, 0x1FF},
    {0x200, 0x201}, {0x202, 0x203}, {0x204, 0x205}, {0x206, 0x207}, {0x208, 0x209}, {0x20A, 0x20B},
    {0x20C, 0x20D}, {0x20E, 0x20F}, {0x210, 0x211}, {0x212, 0x213}, {0x214, 0x215}, {0x216, 0x217},
    {0x218, 0x219}, {0x21A, 0x21B}, {0x21C, 0x21D}, {0x21E, 0x21F}, {0x220, 0x19E}, {0x222, 0x223},
    {0x224, 0x225}, {0x226, 0x227}, {0x228, 0x229}, {0x22A, 0x22B}, {0x22C, 0x22D}, {0x22E, 0x22F},
    {0x230, 0x231}, {0x232, 0x233}, {0x23A, 0x2C65}, {0x23B, 0x23C}, {0x23D, 0x19A}, {0x23E, 0x2C66},
    {0x241, 0x242}, {0x243, 0x180}, {0x244, 0x289}, {0x245, 0x28C}, {0x246, 0x247}, {0x248, 0x249},
    {0x24A, 0x24B}, {0x24C, 0x24D}, {0x24E, 0x24F}, {0x370, 0x371}, {0x372, 0x373}, {0x376, 0x377},
    {0x37F, 0x3F3}, {0x386, 0x3AC}, {0x388, 0x3AD}, {0x389, 0x3AE}, {0x38A, 0x3AF}, {0x38C, 0x3CC},
    {0x38E, 0x3CD}, {0x38F, 0x3CE}, {0x391, 0x3B1}, {0x392, 0x3B2}, {0x393, 0x3B3}, {0x394, 0x3B4},
    {0x395, 0x3B5}, {0x396, 0x3B6}, {0x397, 0x3B7}, {0x398, 0x3B8}, {0x399, 0x3B9}, {0x39A, 0x3BA},
    {0x39B, 0x3BB}, {0x39C, 0x3BC}, {0x39D, 0x3BD}, {0x39E, 0x3BE}, {0x39F, 0x3BF}, {0x3A0, 0x3C0},
    {0x3A1, 0x3C1}, {0x3A3, 0x3C3}, {0x3A4, 0x3C4}, {0x3A5, 0x3C5}, {0x3A6, 0x3C6}, {0x3A7, 0x3C7},
    {0x3A8, 0x3C8}, {0x3A9, 0x3C9}, {0x3AA, 0x3CA}, {0x3AB, 0x3CB}, {0x3CF, 0x3D7}, {0x3D8, 0x3D9},
    {0x3DA, 0x3DB}, {0x3DC, 0x3DD}, {0x3DE, 0x3DF}, {0x3E0, 0x3E1}, {0x3E2, 0x3E3}, {0x3E4, 0x3E5},
    {0x3E6, 0x3E7}, {0x3E8, 0x3E9}, {0x3EA, 0x3EB}, {0x3EC, 0x3ED}, {0x3EE, 0x3EF}, {0x3F4, 0x3B8},
    {0x3F7, 0x3F8}, {0x3F9, 0x3F2}, {0x3FA, 0x3FB}, {0x3FD, 0x37B}, {0x3FE, 0x37C}, {0x3FF, 0x37D},
    {0x400, 0x450}, {0x401, 0x451}, {0x402, 0x452}, {0x403, 0x453}, {0x404, 0x454}, {0x405, 0x455},
    {0x406, 0x456}, {0x407, 0x457}, {0x408, 0x458}, {0x409, 0x459}, {0x40A, 0x45A}, {0x40B, 0x45B},
    {0x40C, 0x45C}, {0x40D, 0x45D}, {0x40E, 0x45E}, {0x40F, 0x45F}, {0x410, 0x430}, {0x411, 0x431},
    {0x412, 0x432}, {0x413, 0x433}, {0x414, 0x434}, {0x415, 0x435}, {0x416, 0x436}, {0x417, 0x437},
    {0x418, 0x438}, {0x419, 0x439}, {0x41A, 0x43A}, {0x41B, 0x43B}, {0x41C, 0x43C}, {0x41D, 0x43D},
    {0x41E, 0x43E}, {0x41F, 0x43F}, {0x420, 0x440}, {0x421, 0x441}, {0x422, 0x442}, {0x423, 0x443},
    {0x424, 0x444}, {0x425, 0x445}, {0x426, 0x446}, {0x427, 0x447}, {0x428, 0x448}, {0x429, 0x449},
    {0x42A, 0x44A}, {0x42B, 0x44B}, {0x42C, 0x44C}, {0x42D, 0x44D}, {0x42E, 0x44E}, {0x42F, 0x44F},
    {0x460, 0x461}, {0x462, 0x463}, {0x464, 0x465}, {0x466, 0x467}, {0x468, 0x469}, {0x46A, 0x46B},
    {0x46C, 0x46D}, {0x46E, 0x46F}, {0x470, 0x471}, {0x472, 0x473}, {0x474, 0x475}, {0x476, 0x477},
    {0x478, 0x479}, {0x47A, 0x47B}, {0x47C, 0x47D}, {0x47E, 0x47F}, {0x480, 0x481}, {0x48A, 0x48B},
    {0x48C, 0x48D}, {0x48E, 0x48F}, {0x490, 0x491}, {0x492, 0x493}, {0x494, 0x495}, {0x496, 0x497},
    {0x498, 0x499}, {0x49A, 0x49B}, {0x49C, 0x49D}, {0x49E, 0x49F}, {0x4A0, 0x4A1}, {0x4A2, 0x4A3},
    {0x4A4, 0x4A5}, {0x4A6, 0x4A7}, {0x4A8, 0x4A9}, {0x4AA, 0x4AB}, {0x4AC, 0x4AD}, {0x4AE, 0x4AF},
    {0x4B0, 0x4B1}, {0x4B2, 0x4B3}, {0x4B4, 0x4B5}, {0x4B6, 0x4B7}, {0x4B8, 0x4B9}, {0x4BA, 0x4BB},
    {0x4BC, 0x4BD}, {0x4BE, 0x4BF}, {0x4C0, 0x4CF}, {0x4C1, 0x4C2}, {0x4C3, 0x4C4}, {0x4C5, 0x4C6},
    {0x4C7, 0x4C8}, {0x4C9, 0x4CA}, {0x4CB, 0x4CC}, {0x4CD, 0x4CE}, {0x4D0, 0x4D1}, {0x4D2, 0x4D3},
    {0x4D4, 0x4D5}, {0x4D6, 0x4D7}, {0x4D8, 0x4D9}, {0x4DA, 0x4DB}, {0x4DC, 0x4DD}, {0x4DE, 0x4DF},
    {0x4E0, 0x4E1}, {0x4E2, 0x4E3}, {0x4E4, 0x4E5}, {0x4E6, 0x4E7}, {0x4E8, 0x4E9}, {0x4EA, 0x4EB},
    {0x4EC, 0x4ED}, {0x4EE, 0x4EF}, {0x4F0, 0x4F1}, {0x4F2, 0x4F3}, {0x4F4, 0x4F5}, {0x4F6, 0x4F7},
    {0x4F8, 0x4F9}, {0x4FA, 0x4FB}, {0x4FC, 0x4FD}, {0x4FE, 0x4FF}, {0x500, 0x501}, {0x502, 0x503},
    {0x504, 0x505}, {0x506, 0x507}, {0x508, 0x509}, {0x50A, 0x50B}, {0x50C, 0x50D}, {0x50E, 0x50F},
    {0x510, 0x511}, {0x512, 0x513}, {0x514, 0x515}, {0x516, 0x517}, {0x518, 0x519}, {0x51A, 0x51B},
    {0x51C, 0x51D}, {0x51E, 0x51F}, {0x520, 0x521}, {0x522, 0x523}, {0x524, 0x525}, {0x526, 0x527},
    {0x528, 0x529}, {0x52A, 0x52B}, {0x52C, 0x52D}, {0x52E, 0x52F}, {0x531, 0x561}, {0x532, 0x562},
    {0x533, 0x563}, {0x534, 0x564}, {0x535, 0x565}, {0x536, 0x566}, {0x537, 0x567}, {0x538, 0x568},
    {0x539, 0x569}, {0x53A, 0x56A}, {0x53B, 0x56B}, {0x53C, 0x56C}, {0x53D, 0x56D}, {0x53E, 0x56E},
    {0x53F, 0x56F}, {0x540, 0x570}, {0x541, 0x571}, {0x542, 0x572}, {0x543, 0x573}, {0x544, 0x574},
    {0x545, 0x575}, {0x546, 0x576}, {0x547, 0x577}, {0x548, 0x578}, {0x549, 0x579}, {0x54A, 0x57A},
    {0x54B, 0x57B}, {0x54C, 0x57C}, {0x54D, 0x57D}, {0x54E, 0x57E}, {0x54F, 0x57F}, {0x550, 0x580},
    {0x551, 0x581}, {0x552, 0x582}, {0x553, 0x583}, {0x554, 0x584}, {0x555, 0x585}, {0x556, 0x586},
    {0x10A0, 0x2D00}, {0x10A1, 0x2D01}, {0x10A2, 0x2D02}, {0x10A3, 0x2D03}, {0x10A4, 0x2D04}, {0x10A5, 0x2D05},
    {0x10A6, 0x2D06}, {0x10A7, 0x2D07}, {0x10A8, 0x2D08}, {0x10A9, 0x2D09}, {0x10AA, 0x2D0A}, {0x10AB, 0x2D0B},
    {0x10AC, 0x2D0C}, {0x10AD, 0x2D0D}, {0x10AE, 0x2D0E}, {0x10AF, 0x2D0F}, {0x10B0, 0x2D10}, {0x10B1, 0x2D11},
    {0x10B2, 0x2D12}, {0x10B3, 0x2D13}, {0x10B4, 0x2D14}, {0x10B5, 0x2D15}, {0x10B6, 0x2D16}, {0x10B7, 0x2D17},
    {0x10B8, 0x2D18}, {0x10B9, 0x2D19}, {0x10BA, 0x2D1A}, {0x10BB, 0x2D1B}, {0x10BC, 0x2D1C}, {0x10BD, 0x2D1D},
    {0x10BE, 0x2D1E}, {0x10BF, 0x2D1F}, {0x10C0, 0x2D20}, {0x10C1, 0x2D21}, {0x10C2, 0x2D22}, {0x10C3, 0x2D23},
    {0x10C4, 0x2D24}, {0x10C5, 0x2D25}, {0x10C7, 0x2D27}, {0x10CD, 0x2D2D}, {0x13A0, 0xAB70}, {0x13A1, 0xAB71},
    {0x13A2, 0xAB72}, {0x13A3, 0xAB73}, {0x13A4, 0xAB74}, {0x13A5, 0xAB75}, {0x13A6, 0xAB76}, {0x13A7, 0xAB77},
    {0x13A8, 0xAB78}, {0x13A9, 0xAB79}, {0x13AA, 0xAB7A}, {0x13AB, 0xAB7B}, {0x13AC, 0xAB7C}, {0x13AD, 0xAB7D},
    {0x13AE, 0xAB7E}, {0x13AF, 0xAB7F}, {0x13B0, 0xAB80}, {0x13B1, 0xAB81}, {0x13B2, 0xAB82}, {0x13B3, 0xAB83},
    {0x13B4, 0xAB84}, {0x13B5, 0xAB85}, {0x13B6, 0xAB86}, {0x13B7, 0xAB87}, {0x13B8, 0xAB88}, {0x13B9, 0xAB89},
    {0x13BA, 0xAB8A}, {0x13BB, 0xAB8B}, {0x13BC, 0xAB8C}, {0x13BD, 0xAB8D}, {0x13BE, 0xAB8E}, {0x13BF, 0xAB8F},
    {0x13C0, 0xAB90}, {0x13C1, 0xAB91}, {0x13C2, 0xAB92}, {0x13C3, 0xAB93}, {0x13C4, 0xAB94}, {0x13C5, 0xAB95},
    {0x13C6, 0xAB96}, {0x13C7, 0xAB97}, {0x13C8, 0xAB98}, {0x13C9, 0xAB99}, {0x13CA, 0xAB9A}, {0x13CB, 0xAB9B},
    {0x13CC, 0xAB9C}, {0x13CD, 0xAB9D}, {0x13CE, 0xAB9E}, {0x13CF, 0xAB9F}, {0x13D0, 0xABA0}, {0x13D1, 0xABA1},
    {0x13D2, 0xABA2}, {0x13D3, 0xABA3}, {0x13D4, 0xABA4}, {0x13D5, 0xABA5}, {0x13D6, 0xABA6}, {0x13D7, 0xABA7},
    {0x13D8, 0xABA8}, {0x13D9, 0xABA9}, {0x13DA, 0xABAA}, {0x13DB, 0xABAB}, {0x13DC, 0xABAC}, {0x13DD, 0xABAD},
    {0x13DE, 0xABAE}, {0x13DF, 0xABAF}, {0x13E0, 0xABB0}, {0x13E1, 0xABB1}, {0x13E2, 0xABB2}, {0x13E3, 0xABB3},
    {0x13E4, 0xABB4}, {0x13E5, 0xABB5}, {0x13E6, 0xABB6}, {0x13E7, 0xABB7}, {0x13E8, 0xABB8}, {0x13E9, 0xABB9},
    {0x13EA, 0xABBA}, {0x13EB, 0xABBB}, {0x13EC, 0xABBC}, {0x13ED, 0xABBD}, {0x13EE, 0xABBE}, {0x13EF, 0xABBF},
    {0x13F0, 0x13F8}, {0x13F1, 0x13F9}, {0x13F2, 0x13FA}, {0x13F3, 0x13FB}, {0x13F4, 0x13FC}, {0x13F5, 0x13FD},
    {0x1C89, 0x1C8A}, {0x1C90, 0x10D0}, {0x1C91, 0x10D1}, {0x1C92, 0x10D2}, {0x1C93, 0x10D3}, {0x1C94, 0x10D4},
    {0x1C95, 0x10D5}, {0x1C96, 0x10D6}, {0x1C97, 0x10D7}, {0x1C98, 0x10D8}, {0x1C99, 0x10D9}, {0x1C9A, 0x10DA},
    {0x1C9B, 0x10DB}, {0x1C9C, 0x10DC}, {0x1C9D, 0x10DD}, {0x1C9E, 0x10DE}, {0x1C9F, 0x10DF}, {0x1CA0, 0x10E0},
    {0x1CA1, 0x10E1}, {0x1CA2, 0x10E2}, {0x1CA3, 0x10E3}, {0x1CA4, 0x10E4}, {0x1CA5, 0x10E5}, {0x1CA6, 0x10E6},
    {0x1CA7, 0x10E7}, {0x1CA8, 0x10E8}, {0x1CA9, 0x10E9}, {0x1CAA, 0x10EA}, {0x1CAB, 0x10EB}, {0x1CAC, 0x10EC},
    {0x1CAD, 0x10ED}, {0x1CAE, 0x10EE}, {0x1CAF, 0x10EF}, {0x1CB0, 0x10F0}, {0x1CB1, 0x10F1}, {0x1CB2, 0x10F2},
    {0x1CB3, 0x10F3}, {0x1CB4, 0x10F4}, {0x1CB5, 0x10F5}, {0x1CB6, 0x10F6}, {0x1CB7, 0x10F7}, {0x1CB8, 0x10F8},
    {0x1CB9, 0x10F9}, {0x1CBA, 0x10FA}, {0x1CBD, 0x10FD}, {0x1CBE, 0x10FE}, {0x1CBF, 0x10FF}, {0x1E00, 0x1E01},
    {0x1E02, 0x1E03}, {0x1E04, 0x1E05}, {0x1E06, 0x1E07}, {0x1E08, 0x1E09}, {0x1E0A, 0x1E0B}, {0x1E0C, 0x1E0D},
    {0x1E0E, 0x1E0F}, {0x1E10, 0x1E11}, {0x1E12, 0x1E13}, {0x1E14, 0x1E15}, {0x1E16, 0x1E17}, {0x1E18, 0x1E19},
    {0x1E1A, 0x1E1B}, {0x1E1C, 0x1E1D}, {0x1E1E, 0x1E1F}, {0x1E20, 0x1E21}, {0x1E22, 0x1E23}, {0x1E24, 0x1E25},
    {0x1E26, 0x1E27}, {0x1E28, 0x1E29}, {0x1E2A, 0x1E2B}, {0x1E2C, 0x1E2D}, {0x1E2E, 0x1E2F}, {0x1E30, 0x1E31},
    {0x1E32, 0x1E33}, {0x1E34, 0x1E35}, {0x1E36, 0x1E37}, {0x1E38, 0x1E39}, {0x1E3A, 0x1E3B}, {0x1E3C, 0x1E3D},
    {0x1E3E, 0x1E3F}, {0x1E40, 0x1E41}, {0x1E42, 0x1E43}, {0x1E44, 0x1E45}, {0x1E46, 0x1E47}, {0x1E48, 0x1E49},
    {0x1E4A, 0x1E4B}, {0x1E4C, 0x1E4D}, {0x1E4E, 0x1E4F}, {0x1E50, 0x1E51}, {0x1E52, 0x1E53}, {0x1E54, 0x1E55},
    {0x1E56, 0x1E57}, {0x1E58, 0x1E59}, {0x1E5A, 0x1E5B}, {0x1E5C, 0x1E5D}, {0x1E5E, 0x1E5F}, {0x1E60, 0x1E61},
    {0x1E62, 0x1E63}, {0x1E64, 0x1E65}, {0x1E66, 0x1E67}, {0x1E68, 0x1E69}, {0x1E6A, 0x1E6B}, {0x1E6C, 0x1E6D},
    {0x1E6E, 0x1E6F}, {0x1E70, 0x1E71}, {0x1E72, 0x1E73}, {0x1E74, 0x1E75}, {0x1E76, 0x1E77}, {0x1E78, 0x1E79},
    {0x1E7A, 0x1E7B}, {0x1E7C, 0x1E7D}, {0x1E7E, 0x1E7F}, {0x1E80, 0x1E81}, {0x1E82, 0x1E83}, {0x1E84, 0x1E85},
    {0x1E86, 0x1E87}, {0x1E88, 0x1E89}, {0x1E8A, 0x1E8B}, {0x1E8C, 0x1E8D}, {0x1E8E, 0x1E8F}, {0x1E90, 0x1E91},
    {0x1E92, 0x1E93}, {0x1E94, 0x1E95}, {0x1E9E, 0xDF}, {0x1EA0, 0x1EA1}, {0x1EA2, 0x1EA3}, {0x1EA4, 0x1EA5},
    {0x1EA6, 0x1EA7}, {0x1EA8, 0x1EA9}, {0x1EAA, 0x1EAB}, {0x1EAC, 0x1EAD}, {0x1EAE, 0x1EAF}, {0x1EB0, 0x1EB1},
    {0x1EB2, 0x1EB3}, {0x1EB4, 0x1EB5}, {0x1EB6, 0x1EB7}, {0x1EB8, 0x1EB9}, {0x1EBA, 0x1EBB}, {0x1EBC, 0x1EBD},
    {0x1EBE, 0x1EBF}, {0x1EC0, 0x1EC1}, {0x1EC2, 0x1EC3}, {0x1EC4, 0x1EC5}, {0x1EC6, 0x1EC7}, {0x1EC8, 0x1EC9},
    {0x1ECA, 0x1ECB}, {0x1ECC, 0x1ECD}, {0x1ECE, 0x1ECF}, {0x1ED0, 0x1ED1}, {0x1ED2, 0x1ED3}, {0x1ED4, 0x1ED5},
    {0x1ED6, 0x1ED7}, {0x1ED8, 0x1ED9}, {0x1EDA, 0x1EDB}, {0x1EDC, 0x1EDD}, {0x1EDE, 0x1EDF}, {0x1EE0, 0x1EE1},
    {0x1EE2, 0x1EE3}, {0x1EE4, 0x1EE5}, {0x1EE6, 0x1EE7}, {0x1EE8, 0x1EE9}, {0x1EEA, 0x1EEB}, {0x1EEC, 0x1EED},
    {0x1EEE, 0x1EEF}, {0x1EF0, 0x1EF1}, {0x1EF2, 0x1EF3}, {0x1EF4, 0x1EF5}, {0x1EF6, 0x1EF7}, {0x1EF8, 0x1EF9},
    {0x1EFA, 0x1EFB}, {0x1EFC, 0x1EFD}, {0x1EFE, 0x1EFF}, {0x1F08, 0x1F00}, {0x1F09, 0x1F01}, {0x1F0A, 0x1F02},
    {0x1F0B, 0x1F03}, {0x1F0C, 0x1F04}, {0x1F0D, 0x1F05}, {0x1F0E, 0x1F06}, {0x1F0F, 0x1F07}, {0x1F18, 0x1F10},
    {0x1F19, 0x1F11}, {0x1F1A, 0x1F12}, {0x1F1B, 0x1F13}, {0x1F1C, 0x1F14}, {0x1F1D, 0x1F15}, {0x1F28, 0x1F20},
    {0x1F29, 0x1F21}, {0x1F2A, 0x1F22}, {0x1F2B, 0x1F23}, {0x1F2C, 0x1F24}, {0x1F2D, 0x1F25}, {0x1F2E, 0x1F26},
    {0x1F2F, 0x1F27}, {0x1F38, 0x1F30}, {0x1F39, 0x1F31}, {0x1F3A, 0x1F32}, {0x1F3B, 0x1F33}, {0x1F3C, 0x1F34},
    {0x1F3D, 0x1F35}, {0x1F3E, 0x1F36}, {0x1F3F, 0x1F37}, {0x1F48, 0x1F40}, {0x1F49, 0x1F41}, {0x1F4A, 0x1F42},
    {0x1F4B, 0x1F43}, {0x1F4C, 0x1F44}, {0x1F4D, 0x1F45}, {0x1F59, 0x1F51}, {0x1F5B, 0x1F53}, {0x1F5D, 0x1F55},
    {0x1F5F, 0x1F57}, {0x1F68, 0x1F60}, {0x1F69, 0x1F61}, {0x1F6A, 0x1F62}, {0x1F6B, 0x1F63}, {0x1F6C, 0x1F64},
    {0x1F6D, 0x1F65}, {0x1F6E, 0x1F66}, {0x1F6F, 0x1F67}, {0x1F88, 0x1F80}, {0x1F89, 0x1F81}, {0x1F8A, 0x1F82},
    {0x1F8B, 0x1F83}, {0x1F8C, 0x1F84}, {0x1F8D, 0x1F85}, {0x1F8E, 0x1F86}, {0x1F8F, 0x1F87}, {0x1F98, 0x1F90},
    {0x1F99, 0x1F91}, {0x1F9A, 0x1F92}, {0x1F9B, 0x1F93}, {0x1F9C, 0x1F94}, {0x1F9D, 0x1F95}, {0x1F9E, 0x1F96},
    {0x1F9F, 0x1F97}, {0x1FA8, 0x1FA0}, {0x1FA9, 0x1FA1}, {0x1FAA, 0x1FA2}, {0x1FAB, 0x1FA3}, {0x1FAC, 0x1FA4},
    {0x1FAD, 0x1FA5}, {0x1FAE, 0x1FA6}, {0x1FAF, 0x1FA7}, {0x1FB8, 0x1FB0}, {0x1FB9, 0x1FB1}, {0x1FBA, 0x1F70},
    {0x1FBB, 0x1F71}, {0x1FBC, 0x1FB3}, {0x1FC8, 0x1F72}, {0x1FC9, 0x1F73}, {0x1FCA, 0x1F74}, {0x1FCB, 0x1F75},
    {0x1FCC, 0x1FC3}, {0x1FD8, 0x1FD0}, {0x1FD9, 0x1FD1}, {0x1FDA, 0x1F76}, {0x1FDB, 0x1F77}, {0x1FE8, 0x1FE0},
    {0x1FE9, 0x1FE1}, {0x1FEA, 0x1F7A}, {0x1FEB, 0x1F7B}, {0x1FEC, 0x1FE5}, {0x1FF8, 0x1F78}, {0x1FF9, 0x1F79},
    {0x1FFA, 0x1F7C}, {0x1FFB, 0x1F7D}, {0x1FFC, 0x1FF3}, {0x2126, 0x3C9}, {0x212A, 0x6B}, {0x212B, 0xE5},
    {0x2132, 0x214E}, {0x2160, 0x2170}, {0x2161, 0x2171}, {0x2162, 0x2172}, {0x2163, 0x2173}, {0x2164, 0x2174},
    {0x2165, 0x2175}, {0x2166, 0x2176}, {0x2167, 0x2177}, {0x2168, 0x2178}, {0x2169, 0x2179}, {0x216A, 0x217A},
    {0x216B, 0x217B}, {0x216C, 0x217C}, {0x216D, 0x217D}, {0x216E, 0x217E}, {0x216F, 0x217F}, {0x2183, 0x2184},
    {0x24B6, 0x24D0}, {0x24B7, 0x24D1}, {0x24B8, 0x24D2}, {0x24B9, 0x24D3}, {0x24BA, 0x24D4}, {0x24BB, 0x24D5},
    {0x24BC, 0x24D6}, {0x24BD, 0x24D7}, {0x24BE, 0x24D8}, {0x24BF, 0x24D9}, {0x24C0, 0x24DA}, {0x24C1, 0x24DB},
    {0x24C2, 0x24DC}, {0x24C3, 0x24DD}, {0x24C4, 0x24DE}, {0x24C5, 0x24DF}, {0x24C6, 0x24E0}, {0x24C7, 0x24E1},
    {0x24C8, 0x24E2}, {0x24C9, 0x24E3}, {0x24CA, 0x24E4}, {0x24CB, 0x24E5}, {0x24CC, 0x24E6}, {0x24CD, 0x24E7},
    {0x24CE, 0x24E8}, {0x24CF, 0x24E9}, {0x2C00, 0x2C30}, {0x2C01, 0x2C31}, {0x2C02, 0x2C32}, {0x2C03, 0x2C33},
    {0x2C04, 0x2C34}, {0x2C05, 0x2C35}, {0x2C06, 0x2C36}, {0x2C07, 0x2C37}, {0x2C08, 0x2C38}, {0x2C09, 0x2C39},
    {0x2C0A, 0x2C3A}, {0x2C0B, 0x2C3B}, {0x2C0C, 0x2C3C}, {0x2C0D, 0x2C3D}, {0x2C0E, 0x2C3E}, {0x2C0F, 0x2C3F},
    {0x2C10, 0x2C40}, {0x2C11, 0x2C41}, {0x2C12, 0x2C42}, {0x2C13, 0x2C43}, {0x2C14, 0x2C44}, {0x2C15, 0x2C45},
    {0x2C16, 0x2C46}, {0x2C17, 0x2C47}, {0x2C18, 0x2C48}, {0x2C19, 0x2C49}, {0x2C1A, 0x2C4A}, {0x2C1B, 0x2C4B},
    {0x2C1C, 0x2C4C}, {0x2C1D, 0x2C4D}, {0x2C1E, 0x2C4E}, {0x2C1F, 0x2C4F}, {0x2C20, 0x2C50}, {0x2C21, 0x2C51},
    {0x2C22, 0x2C52}, {0x2C23, 0x2C53}, {0x2C24, 0x2C54}, {0x2C25, 0x2C55}, {0x2C26, 0x2C56}, {0x2C27, 0x2C57},
    {0x2C28, 0x2C58}, {0x2C29, 0x2C59}, {0x2C2A, 0x2C5A}, {0x2C2B, 0x2C5B}, {0x2C2C, 0x2C5C}, {0x2C2D, 0x2C5D},
    {0x2C2E, 0x2C5E}, {0x2C2F, 0x2C5F}, {0x2C60, 0x2C61}, {0x2C62, 0x26B}, {0x2C63, 0x1D7D}, {0x2C64, 0x27D},
    {0x2C67, 0x2C68}, {0x2C69, 0x2C6A}, {0x2C6B, 0x2C6C}, {0x2C6D, 0x251}, {0x2C6E, 0x271}, {0x2C6F, 0x250},
    {0x2C70, 0x252}, {0x2C72, 0x2C73}, {0x2C75, 0x2C76}, {0x2C7E, 0x23F}, {0x2C7F, 0x240}, {0x2C80, 0x2C81},
    {0x2C82, 0x2C83}, {0x2C84, 0x2C85}, {0x2C86, 0x2C87}, {0x2C88, 0x2C89}, {0x2C8A, 0x2C8B}, {0x2C8C, 0x2C8D},
    {0x2C8E, 0x2C8F}, {0x2C90, 0x2C91}, {0x2C92, 0x2C93}, {0x2C94, 0x2C95}, {0x2C96, 0x2C97}, {0x2C98, 0x2C99},
    {0x2C9A, 0x2C9B}, {0x2C9C, 0x2C9D}, {0x2C9E, 0x2C9F}, {0x2CA0, 0x2CA1}, {0x2CA2, 0x2CA3}, {0x2CA4, 0x2CA5},
    {0x2CA6, 0x2CA7}, {0x2CA8, 0x2CA9}, {0x2CAA, 0x2CAB}, {0x2CAC, 0x2CAD}, {0x2CAE, 0x2CAF}, {0x2CB0, 0x2CB1},
    {0x2CB2, 0x2CB3}, {0x2CB4, 0x2CB5}, {0x2CB6, 0x2CB7}, {0x2CB8, 0x2CB9}, {0x2CBA, 0x2CBB}, {0x2CBC, 0x2CBD},
    {0x2CBE, 0x2CBF}, {0x2CC0, 0x2CC1}, {0x2CC2, 0x2CC3}, {0x2CC4, 0x2CC5}, {0x2CC6, 0x2CC7}, {0x2CC8, 0x2CC9},
    {0x2CCA, 0x2CCB}, {0x2CCC, 0x2CCD}, {0x2CCE, 0x2CCF}, {0x2CD0, 0x2CD1}, {0x2CD2, 0x2CD3}, {0x2CD4, 0x2CD5},
    {0x2CD6, 0x2CD7}, {0x2CD8, 0x2CD9}, {0x2CDA, 0x2CDB}, {0x2CDC, 0x2CDD}, {0x2CDE, 0x2CDF}, {0x2CE0, 0x2CE1},
    {0x2CE2, 0x2CE3}, {0x2CEB, 0x2CEC}, {0x2CED, 0x2CEE}, {0x2CF2, 0x2CF3}, {0xA640, 0xA641}, {0xA642, 0xA643},
    {0xA644, 0xA645}, {0xA646, 0xA647}, {0xA648, 0xA649}, {0xA64A, 0xA64B}, {0xA64C, 0xA64D}, {0xA64E, 0xA64F},
    {0xA650, 0xA651}, {0xA652, 0xA653}, {0xA654, 0xA655}, {0xA656, 0xA657}, {0xA658, 0xA659}, {0xA65A, 0xA65B},
    {0xA65C, 0xA65D}, {0xA65E, 0xA65F}, {0xA660, 0xA661}, {0xA662, 0xA663}, {0xA664, 0xA665}, {0xA666, 0xA667},
    {0xA668, 0xA669}, {0xA66A, 0xA66B}, {0xA66C, 0xA66D}, {0xA680, 0xA681}, {0xA682, 0xA683}, {0xA684, 0xA685},
    {0xA686, 0xA687}, {0xA688, 0xA689}, {0xA68A, 0xA68B}, {0xA68C, 0xA68D}, {0xA68E, 0xA68F}, {0xA690, 0xA691},
    {0xA692, 0xA693}, {0xA694, 0xA695}, {0xA696, 0xA697}, {0xA698, 0xA699}, {0xA69A, 0xA69B}, {0xA722, 0xA723},
    {0xA724, 0xA725}, {0xA726, 0xA727}, {0xA728, 0xA729}, {0xA72A, 0xA72B}, {0xA72C, 0xA72D}, {0xA72E, 0xA72F},
    {0xA732, 0xA733}, {0xA734, 0xA735}, {0xA736, 0xA737}, {0xA738, 0xA739}, {0xA73A, 0xA73B}, {0xA73C, 0xA73D},
    {0xA73E, 0xA73F}, {0xA740, 0xA741}, {0xA742, 0xA743}, {0xA744, 0xA745}, {0xA746, 0xA747}, {0xA748, 0xA749},
    {0xA74A, 0xA74B}, {0xA74C, 0xA74D}, {0xA74E, 0xA74F}, {0xA750, 0xA751}, {0xA752, 0xA753}, {0xA754, 0xA755},
    {0xA756, 0xA757}, {0xA758, 0xA759}, {0xA75A, 0xA75B}, {0xA75C, 0xA75D}, {0xA75E, 0xA75F}, {0xA760, 0xA761},
    {0xA762, 0xA763}, {0xA764, 0xA765}, {0xA766, 0xA767}, {0xA768, 0xA769}, {0xA76A, 0xA76B}, {0xA76C, 0xA76D},
    {0xA76E, 0xA76F}, {0xA779, 0xA77A}, {0xA77B, 0xA77C}, {0xA77D, 0x1D79}, {0xA77E, 0xA77F}, {0xA780, 0xA781},
    {0xA782, 0xA783}, {0xA784, 0xA785}, {0xA786, 0xA787}, {0xA78B, 0xA78C}, {0xA78D, 0x265}, {0xA790, 0xA791},
    {0xA792, 0xA793}, {0xA796, 0xA797}, {0xA798, 0xA799}, {0xA79A, 0xA79B}, {0xA79C, 0xA79D}, {0xA79E, 0xA79F},
    {0xA7A0, 0xA7A1}, {0xA7A2, 0xA7A3}, {0xA7A4, 0xA7A5}, {0xA7A6, 0xA7A7}, {0xA7A8, 0xA7A9}, {0xA7AA, 0x266},
    {0xA7AB, 0x25C}, {0xA7AC, 0x261}, {0xA7AD, 0x26C}, {0xA7AE, 0x26A}, {0xA7B0, 0x29E}, {0xA7B1, 0x287},
    {0xA7B2, 0x29D}, {0xA7B3, 0xAB53}, {0xA7B4, 0xA7B5}, {0xA7B6, 0xA7B7}, {0xA7B8, 0xA7B9}, {0xA7BA, 0xA7BB},
    {0xA7BC, 0xA7BD}, {0xA7BE, 0xA7BF}, {0xA7C0, 0xA7C1}, {0xA7C2, 0xA7C3}, {0xA7C4, 0xA794}, {0xA7C5, 0x282},
    {0xA7C6, 0x1D8E}, {0xA7C7, 0xA7C8}, {0xA7C9, 0xA7CA}, {0xA7CB, 0x264}, {0xA7CC, 0xA7CD}, {0xA7D0, 0xA7D1},
    {0xA7D6, 0xA7D7}, {0xA7D8, 0xA7D9}, {0xA7DA, 0xA7DB}, {0xA7DC, 0x19B}, {0xA7F5, 0xA7F6}, {0xFF21, 0xFF41},
    {0xFF22, 0xFF42}, {0xFF23, 0xFF43}, {0xFF24, 0xFF44}, {0xFF25, 0xFF45}, {0xFF26, 0xFF46}, {0xFF27, 0xFF47},
    {0xFF28, 0xFF48}, {0xFF29, 0xFF49}, {0xFF2A, 0xFF4A}, {0xFF2B, 0xFF4B}, {0xFF2C, 0xFF4C}, {0xFF2D, 0xFF4D},
    {0xFF2E, 0xFF4E}, {0xFF2F, 0xFF4F}, {0xFF30, 0xFF50}, {0xFF31, 0xFF51}, {0xFF32, 0xFF52}, {0xFF33, 0xFF53},
    {0xFF34, 0xFF54}, {0xFF35, 0xFF55}, {0xFF36, 0xFF56}, {0xFF37, 0xFF57}, {0xFF38, 0xFF58}, {0xFF39, 0xFF59},
    {0xFF3A, 0xFF5A}, {0x10400, 0x10428}, {0x10401, 0x10429}, {0x10402, 0x1042A}, {0x10403, 0x1042B}, {0x10404, 0x1042C},
    {0x10405, 0x1042D}, {0x10406, 0x1042E}, {0x10407, 0x1042F}, {0x10408, 0x10430}, {0x10409, 0x10431}, {0x1040A, 0x10432},
    {0x1040B, 0x10433}, {0x1040C, 0x10434}, {0x1040D, 0x10435}, {0x1040E, 0x10436}, {0x1040F, 0x10437}, {0x10410, 0x10438},
    {0x10411, 0x10439}, {0x10412, 0x1043A}, {0x10413, 0x1043B}, {0x10414, 0x1043C}, {0x10415, 0x1043D}, {0x10416, 0x1043E},
    {0x10417, 0x1043F}, {0x10418, 0x10440}, {0x10419, 0x10441}, {0x1041A, 0x10442}, {0x1041B, 0x10443}, {0x1041C, 0x10444},
    {0x1041D, 0x10445}, {0x1041E, 0x10446}, {0x1041F, 0x10447}, {0x10420, 0x10448}, {0x10421, 0x10449}, {0x10422, 0x1044A},
    {0x10423, 0x1044B}, {0x10424, 0x1044C}, {0x10425, 0x1044D}, {0x10426, 0x1044E}, {0x10427, 0x1044F}, {0x104B0, 0x104D8},
    {0x104B1, 0x104D9}, {0x104B2, 0x104DA}, {0x104B3, 0x104DB}, {0x104B4, 0x104DC}, {0x104B5, 0x104DD}, {0x104B6, 0x104DE},
    {0x104B7, 0x104DF}, {0x104B8, 0x104E0}, {0x104B9, 0x104E1}, {0x104BA, 0x104E2}, {0x104BB, 0x104E3}, {0x104BC, 0x104E4},
    {0x104BD, 0x104E5}, {0x104BE, 0x104E6}, {0x104BF, 0x104E7}, {0x104C0, 0x104E8}, {0x104C1, 0x104E9}, {0x104C2, 0x104EA},
    {0x104C3, 0x104EB}, {0x104C4, 0x104EC}, {0x104C5, 0x104ED}, {0x104C6, 0x104EE}, {0x104C7, 0x104EF}, {0x104C8, 0x104F0},
    {0x104C9, 0x104F1}, {0x104CA, 0x104F2}, {0x104CB, 0x104F3}, {0x104CC, 0x104F4}, {0x104CD, 0x104F5}, {0x104CE, 0x104F6},
    {0x104CF, 0x104F7}, {0x104D0, 0x104F8}, {0x104D1, 0x104F9}, {0x104D2, 0x104FA}, {0x104D3, 0x104FB}, {0x10570, 0x10597},
    {0x10571, 0x10598}, {0x10572, 0x10599}, {0x10573, 0x1059A}, {0x10574, 0x1059B}, {0x10575, 0x1059C}, {0x10576, 0x1059D},
    {0x10577, 0x1059E}, {0x10578, 0x1059F}, {0x10579, 0x105A0}, {0x1057A, 0x105A1}, {0x1057C, 0x105A3}, {0x1057D, 0x105A4},
    {0x1057E, 0x105A5}, {0x1057F, 0x105A6}, {0x10580, 0x105A7}, {0x10581, 0x105A8}, {0x10582, 0x105A9}, {0x10583, 0x105AA},
    {0x10584, 0x105AB}, {0x10585, 0x105AC}, {0x10586, 0x105AD}, {0x10587, 0x105AE}, {0x10588, 0x105AF}, {0x10589, 0x105B0},
    {0x1058A, 0x105B1}, {0x1058C, 0x105B3}, {0x1058D, 0x105B4}, {0x1058E, 0x105B5}, {0x1058F, 0x105B6}, {0x10590, 0x105B7},
    {0x10591, 0x105B8}, {0x10592, 0x105B9}, {0x10594, 0x105BB}, {0x10595, 0x105BC}, {0x10C80, 0x10CC0}, {0x10C81, 0x10CC1},
    {0x10C82, 0x10CC2}, {0x10C83, 0x10CC3}, {0x10C84, 0x10CC4}, {0x10C85, 0x10CC5}, {0x10C86, 0x10CC6}, {0x10C87, 0x10CC7},
    {0x10C88, 0x10CC8}, {0x10C89, 0x10CC9}, {0x10C8A, 0x10CCA}, {0x10C8B, 0x10CCB}, {0x10C8C, 0x10CCC}, {0x10C8D, 0x10CCD},
    {0x10C8E, 0x10CCE}, {0x10C8F, 0x10CCF}, {0x10C90, 0x10CD0}, {0x10C91, 0x10CD1}, {0x10C92, 0x10CD2}, {0x10C93, 0x10CD3},
    {0x10C94, 0x10CD4}, {0x10C95, 0x10CD5}, {0x10C96, 0x10CD6}, {0x10C97, 0x10CD7}, {0x10C98, 0x10CD8}, {0x10C99, 0x10CD9},
    {0x10C9A, 0x10CDA}, {0x10C9B, 0x10CDB}, {0x10C9C, 0x10CDC}, {0x10C9D, 0x10CDD}, {0x10C9E, 0x10CDE}, {0x10C9F, 0x10CDF},
    {0x10CA0, 0x10CE0}, {0x10CA1, 0x10CE1}, {0x10CA2, 0x10CE2}, {0x10CA3, 0x10CE3}, {0x10CA4, 0x10CE4}, {0x10CA5, 0x10CE5},
    {0x10CA6, 0x10CE6}, {0x10CA7, 0x10CE7}, {0x10CA8, 0x10CE8}, {0x10CA9, 0x10CE9}, {0x10CAA, 0x10CEA}, {0x10CAB, 0x10CEB},
    {0x10CAC, 0x10CEC}, {0x10CAD, 0x10CED}, {0x10CAE, 0x10CEE}, {0x10CAF, 0x10CEF}, {0x10CB0, 0x10CF0}, {0x10CB1, 0x10CF1},
    {0x10CB2, 0x10CF2}, {0x10D50, 0x10D70}, {0x10D51, 0x10D71}, {0x10D52, 0x10D72}, {0x10D53, 0x10D73}, {0x10D54, 0x10D74},
    {0x10D55, 0x10D75}, {0x10D56, 0x10D76}, {0x10D57, 0x10D77}, {0x10D58, 0x10D78}, {0x10D59, 0x10D79}, {0x10D5A, 0x10D7A},
    {0x10D5B, 0x10D7B}, {0x10D5C, 0x10D7C}, {0x10D5D, 0x10D7D}, {0x10D5E, 0x10D7E}, {0x10D5F, 0x10D7F}, {0x10D60, 0x10D80},
    {0x10D61, 0x10D81}, {0x10D62, 0x10D82}, {0x10D63, 0x10D83}, {0x10D64, 0x10D84}, {0x10D65, 0x10D85}, {0x118A0, 0x118C0},
    {0x118A1, 0x118C1}, {0x118A2, 0x118C2}, {0x118A3, 0x118C3}, {0x118A4, 0x118C4}, {0x118A5, 0x118C5}, {0x118A6, 0x118C6},
    {0x118A7, 0x118C7}, {0x118A8, 0x118C8}, {0x118A9, 0x118C9}, {0x118AA, 0x118CA}, {0x118AB, 0x118CB}, {0x118AC, 0x118CC},
    {0x118AD, 0x118CD}, {0x118AE, 0x118CE}, {0x118AF, 0x118CF}, {0x118B0, 0x118D0}, {0x118B1, 0x118D1}, {0x118B2, 0x118D2},
    {0x118B3, 0x118D3}, {0x118B4, 0x118D4}, {0x118B5, 0x118D5}, {0x118B6, 0x118D6}, {0x118B7, 0x118D7}, {0x118B8, 0x118D8},
    {0x118B9, 0x118D9}, {0x118BA, 0x118DA}, {0x118BB, 0x118DB}, {0x118BC, 0x118DC}, {0x118BD, 0x118DD}, {0x118BE, 0x118DE},
    {0x118BF, 0x118DF}, {0x16E40, 0x16E60}, {0x16E41, 0x16E61}, {0x16E42, 0x16E62}, {0x16E43, 0x16E63}, {0x16E44, 0x16E64},
    {0x16E45, 0x16E65}, {0x16E46, 0x16E66}, {0x16E47, 0x16E67}, {0x16E48, 0x16E68}, {0x16E49, 0x16E69}, {0x16E4A, 0x16E6A},
    {0x16E4B, 0x16E6B}, {0x16E4C, 0x16E6C}, {0x16E4D, 0x16E6D}, {0x16E4E, 0x16E6E}, {0x16E4F, 0x16E6F}, {0x16E50, 0x16E70},
    {0x16E51, 0x16E71}, {0x16E52, 0x16E72}, {0x16E53, 0x16E73}, {0x16E54, 0x16E74}, {0x16E55, 0x16E75}, {0x16E56, 0x16E76},
    {0x16E57, 0x16E77}, {0x16E58, 0x16E78}, {0x16E59, 0x16E79}, {0x16E5A, 0x16E7A}, {0x16E5B, 0x16E7B}, {0x16E5C, 0x16E7C},
    {0x16E5D, 0x16E7D}, {0x16E5E, 0x16E7E}, {0x16E5F, 0x16E7F}, {0x1E900, 0x1E922}, {0x1E901, 0x1E923}, {0x1E902, 0x1E924},
    {0x1E903, 0x1E925}, {0x1E904, 0x1E926}, {0x1E905, 0x1E927}, {0x1E906, 0x1E928}, {0x1E907, 0x1E929}, {0x1E908, 0x1E92A},
    {0x1E909, 0x1E92B}, {0x1E90A, 0x1E92C}, {0x1E90B, 0x1E92D}, {0x1E90C, 0x1E92E}, {0x1E90D, 0x1E92F}, {0x1E90E, 0x1E930},
    {0x1E90F, 0x1E931}, {0x1E910, 0x1E932}, {0x1E911, 0x1E933}, {0x1E912, 0x1E934}, {0x1E913, 0x1E935}, {0x1E914, 0x1E936},
    {0x1E915, 0x1E937}, {0x1E916, 0x1E938}, {0x1E917, 0x1E939}, {0x1E918, 0x1E93A}, {0x1E919, 0x1E93B}, {0x1E91A, 0x1E93C},
    {0x1E91B, 0x1E93D}, {0x1E91C, 0x1E93E}, {0x1E91D, 0x1E93F}, {0x1E91E, 0x1E940}, {0x1E91F, 0x1E941}, {0x1E920, 0x1E942},
    {0x1E921, 0x1E943},
};
static const uint32_t byn_upper_map[][2] = {
    {0x61, 0x41}, {0x62, 0x42}, {0x63, 0x43}, {0x64, 0x44}, {0x65, 0x45}, {0x66, 0x46},
    {0x67, 0x47}, {0x68, 0x48}, {0x69, 0x49}, {0x6A, 0x4A}, {0x6B, 0x4B}, {0x6C, 0x4C},
    {0x6D, 0x4D}, {0x6E, 0x4E}, {0x6F, 0x4F}, {0x70, 0x50}, {0x71, 0x51}, {0x72, 0x52},
    {0x73, 0x53}, {0x74, 0x54}, {0x75, 0x55}, {0x76, 0x56}, {0x77, 0x57}, {0x78, 0x58},
    {0x79, 0x59}, {0x7A, 0x5A}, {0xB5, 0x39C}, {0xE0, 0xC0}, {0xE1, 0xC1}, {0xE2, 0xC2},
    {0xE3, 0xC3}, {0xE4, 0xC4}, {0xE5, 0xC5}, {0xE6, 0xC6}, {0xE7, 0xC7}, {0xE8, 0xC8},
    {0xE9, 0xC9}, {0xEA, 0xCA}, {0xEB, 0xCB}, {0xEC, 0xCC}, {0xED, 0xCD}, {0xEE, 0xCE},
    {0xEF, 0xCF}, {0xF0, 0xD0}, {0xF1, 0xD1}, {0xF2, 0xD2}, {0xF3, 0xD3}, {0xF4, 0xD4},
    {0xF5, 0xD5}, {0xF6, 0xD6}, {0xF8, 0xD8}, {0xF9, 0xD9}, {0xFA, 0xDA}, {0xFB, 0xDB},
    {0xFC, 0xDC}, {0xFD, 0xDD}, {0xFE, 0xDE}, {0xFF, 0x178}, {0x101, 0x100}, {0x103, 0x102},
    {0x105, 0x104}, {0x107, 0x106}, {0x109, 0x108}, {0x10B, 0x10A}, {0x10D, 0x10C}, {0x10F, 0x10E},
    {0x111, 0x110}, {0x113, 0x112}, {0x115, 0x114}, {0x117, 0x116}, {0x119, 0x118}, {0x11B, 0x11A},
    {0x11D, 0x11C}, {0x11F, 0x11E}, {0x121, 0x120}, {0x123, 0x122}, {0x125, 0x124}, {0x127, 0x126},
    {0x129, 0x128}, {0x12B, 0x12A}, {0x12D, 0x12C}, {0x12F, 0x12E}, {0x133, 0x132}, {0x135, 0x134},
    {0x137, 0x136}, {0x13A, 0x139}, {0x13C, 0x13B}, {0x13E, 0x13D}, {0x140, 0x13F}, {0x142, 0x141},
    {0x144, 0x143}, {0x146, 0x145}, {0x148, 0x147}, {0x14B, 0x14A}, {0x14D, 0x14C}, {0x14F, 0x14E},
    {0x151, 0x150}, {0x153, 0x152}, {0x155, 0x154}, {0x157, 0x156}, {0x159, 0x158}, {0x15B, 0x15A},
    {0x15D, 0x15C}, {0x15F, 0x15E}, {0x161, 0x160}, {0x163, 0x162}, {0x165, 0x164}, {0x167, 0x166},
    {0x169, 0x168}, {0x16B, 0x16A}, {0x16D, 0x16C}, {0x16F, 0x16E}, {0x171, 0x170}, {0x173, 0x172},
    {0x175, 0x174}, {0x177, 0x176}, {0x17A, 0x179}, {0x17C, 0x17B}, {0x17E, 0x17D}, {0x17F, 0x53},
    {0x180, 0x243}, {0x183, 0x182}, {0x185, 0x184}, {0x188, 0x187}, {0x18C, 0x18B}, {0x192, 0x191},
    {0x195, 0x1F6}, {0x199, 0x198}, {0x19A, 0x23D}, {0x19B, 0xA7DC}, {0x19E, 0x220}, {0x1A1, 0x1A0},
    {0x1A3, 0x1A2}, {0x1A5, 0x1A4}, {0x1A8, 0x1A7}, {0x1AD, 0x1AC}, {0x1B0, 0x1AF}, {0x1B4, 0x1B3},
    {0x1B6, 0x1B5}, {0x1B9, 0x1B8}, {0x1BD, 0x1BC}, {0x1BF, 0x1F7}, {0x1C5, 0x1C4}, {0x1C6, 0x1C4},
    {0x1C8, 0x1C7}, {0x1C9, 0x1C7}, {0x1CB, 0x1CA}, {0x1CC, 0x1CA}, {0x1CE, 0x1CD}, {0x1D0, 0x1CF},
    {0x1D2, 0x1D1}, {0x1D4, 0x1D3}, {0x1D6, 0x1D5}, {0x1D8, 0x1D7}, {0x1DA, 0x1D9}, {0x1DC, 0x1DB},
    {0x1DD, 0x18E}, {0x1DF, 0x1DE}, {0x1E1, 0x1E0}, {0x1E3, 0x1E2}, {0x1E5, 0x1E4}, {0x1E7, 0x1E6},
    {0x1E9, 0x1E8}, {0x1EB, 0x1EA}, {0x1ED, 0x1EC}, {0x1EF, 0x1EE}, {0x1F2, 0x1F1}, {0x1F3, 0x1F1},
    {0x1F5, 0x1F4}, {0x1F9, 0x1F8}, {0x1FB, 0x1FA}, {0x1FD, 0x1FC}, {0x1FF, 0x1FE}, {0x201, 0x200},
    {0x203, 0x202}, {0x205, 0x204}, {0x207, 0x206}, {0x209, 0x208}, {0x20B, 0x20A}, {0x20D, 0x20C},
    {0x20F, 0x20E}, {0x211, 0x210}, {0x213, 0x212}, {0x215, 0x214}, {0x217, 0x216}, {0x219, 0x218},
    {0x21B, 0x21A}, {0x21D, 0x21C}, {0x21F, 0x21E}, {0x223, 0x222}, {0x225, 0x224}, {0x227, 0x226},
    {0x229, 0x228}, {0x22B, 0x22A}, {0x22D, 0x22C}, {0x22F, 0x22E}, {0x231, 0x230}, {0x233, 0x232},
    {0x23C, 0x23B}, {0x23F, 0x2C7E}, {0x240, 0x2C7F}, {0x242, 0x241}, {0x247, 0x246}, {0x249, 0x248},
    {0x24B, 0x24A}, {0x24D, 0x24C}, {0x24F, 0x24E}, {0x250, 0x2C6F}, {0x251, 0x2C6D}, {0x252, 0x2C70},
    {0x253, 0x181}, {0x254, 0x186}, {0x256, 0x189}, {0x257, 0x18A}, {0x259, 0x18F}, {0x25B, 0x190},
    {0x25C, 0xA7AB}, {0x260, 0x193}, {0x261, 0xA7AC}, {0x263, 0x194}, {0x264, 0xA7CB}, {0x265, 0xA78D},
    {0x266, 0xA7AA}, {0x268, 0x197}, {0x269, 0x196}, {0x26A, 0xA7AE}, {0x26B, 0x2C62}, {0x26C, 0xA7AD},
    {0x26F, 0x19C}, {0x271, 0x2C6E}, {0x272, 0x19D}, {0x275, 0x19F}, {0x27D, 0x2C64}, {0x280, 0x1A6},
    {0x282, 0xA7C5}, {0x283, 0x1A9}, {0x287, 0xA7B1}, {0x288, 0x1AE}, {0x289, 0x244}, {0x28A, 0x1B1},
    {0x28B, 0x1B2}, {0x28C, 0x245}, {0x292, 0x1B7}, {0x29D, 0xA7B2}, {0x29E, 0xA7B0}, {0x345, 0x399},
    {0x371, 0x370}, {0x373, 0x372}, {0x377, 0x376}, {0x37B, 0x3FD}, {0x37C, 0x3FE}, {0x37D, 0x3FF},
    {0x3AC, 0x386}, {0x3AD, 0x388}, {0x3AE, 0x389}, {0x3AF, 0x38A}, {0x3B1, 0x391}, {0x3B2, 0x392},
    {0x3B3, 0x393}, {0x3B4, 0x394}, {0x3B5, 0x395}, {0x3B6, 0x396}, {0x3B7, 0x397}, {0x3B8, 0x398},
    {0x3B9, 0x399}, {0x3BA, 0x39A}, {0x3BB, 0x39B}, {0x3BC, 0x39C}, {0x3BD, 0x39D}, {0x3BE, 0x39E},
    {0x3BF, 0x39F}, {0x3C0, 0x3A0}, {0x3C1, 0x3A1}, {0x3C2, 0x3A3}, {0x3C3, 0x3A3}, {0x3C4, 0x3A4},
    {0x3C5, 0x3A5}, {0x3C6, 0x3A6}, {0x3C7, 0x3A7}, {0x3C8, 0x3A8}, {0x3C9, 0x3A9}, {0x3CA, 0x3AA},
    {0x3CB, 0x3AB}, {0x3CC, 0x38C}, {0x3CD, 0x38E}, {0x3CE, 0x38F}, {0x3D0, 0x392}, {0x3D1, 0x398},
    {0x3D5, 0x3A6}, {0x3D6, 0x3A0}, {0x3D7, 0x3CF}, {0x3D9, 0x3D8}, {0x3DB, 0x3DA}, {0x3DD, 0x3DC},
    {0x3DF, 0x3DE}, {0x3E1, 0x3E0}, {0x3E3, 0x3E2}, {0x3E5, 0x3E4}, {0x3E7, 0x3E6}, {0x3E9, 0x3E8},
    {0x3EB, 0x3EA}, {0x3ED, 0x3EC}, {0x3EF, 0x3EE}, {0x3F0, 0x39A}, {0x3F1, 0x3A1}, {0x3F2, 0x3F9},
    {0x3F3, 0x37F}, {0x3F5, 0x395}, {0x3F8, 0x3F7}, {0x3FB, 0x3FA}, {0x430, 0x410}, {0x431, 0x411},
    {0x432, 0x412}, {0x433, 0x413}, {0x434, 0x414}, {0x435, 0x415}, {0x436, 0x416}, {0x437, 0x417},
    {0x438, 0x418}, {0x439, 0x419}, {0x43A, 0x41A}, {0x43B, 0x41B}, {0x43C, 0x41C}, {0x43D, 0x41D},
    {0x43E, 0x41E}, {0x43F, 0x41F}, {0x440, 0x420}, {0x441, 0x421}, {0x442, 0x422}, {0x443, 0x423},
    {0x444, 0x424}, {0x445, 0x425}, {0x446, 0x426}, {0x447, 0x427}, {0x448, 0x428}, {0x449, 0x429},
    {0x44A, 0x42A}, {0x44B, 0x42B}, {0x44C, 0x42C}, {0x44D, 0x42D}, {0x44E, 0x42E}, {0x44F, 0x42F},
    {0x450, 0x400}, {0x451, 0x401}, {0x452, 0x402}, {0x453, 0x403}, {0x454, 0x404}, {0x455, 0x405},
    {0x456, 0x406}, {0x457, 0x407}, {0x458, 0x408}, {0x459, 0x409}, {0x45A, 0x40A}, {0x45B, 0x40B},
    {0x45C, 0x40C}, {0x45D, 0x40D}, {0x45E, 0x40E}, {0x45F, 0x40F}, {0x461, 0x460}, {0x463, 0x462},
    {0x465, 0x464}, {0x467, 0x466}, {0x469, 0x468}, {0x46B, 0x46A}, {0x46D, 0x46C}, {0x46F, 0x46E},
    {0x471, 0x470}, {0x473, 0x472}, {0x475, 0x474}, {0x477, 0x476}, {0x479, 0x478}, {0x47B, 0x47A},
    {0x47D, 0x47C}, {0x47F, 0x47E}, {0x481, 0x480}, {0x48B, 0x48A}, {0x48D, 0x48C}, {0x48F, 0x48E},
    {0x491, 0x490}, {0x493, 0x492}, {0x495, 0x494}, {0x497, 0x496}, {0x499, 0x498}, {0x49B, 0x49A},
    {0x49D, 0x49C}, {0x49F, 0x49E}, {0x4A1, 0x4A0}, {0x4A3, 0x4A2}, {0x4A5, 0x4A4}, {0x4A7, 0x4A6},
    {0x4A9, 0x4A8}, {0x4AB, 0x4AA}, {0x4AD, 0x4AC}, {0x4AF, 0x4AE}, {0x4B1, 0x4B0}, {0x4B3, 0x4B2},
    {0x4B5, 0x4B4}, {0x4B7, 0x4B6}, {0x4B9, 0x4B8}, {0x4BB, 0x4BA}, {0x4BD, 0x4BC}, {0x4BF, 0x4BE},
    {0x4C2, 0x4C1}, {0x4C4, 0x4C3}, {0x4C6, 0x4C5}, {0x4C8, 0x4C7}, {0x4CA, 0x4C9}, {0x4CC, 0x4CB},
    {0x4CE, 0x4CD}, {0x4CF, 0x4C0}, {0x4D1, 0x4D0}, {0x4D3, 0x4D2}, {0x4D5, 0x4D4}, {0x4D7, 0x4D6},
    {0x4D9, 0x4D8}, {0x4DB, 0x4DA}, {0x4DD, 0x4DC}, {0x4DF, 0x4DE}, {0x4E1, 0x4E0}, {0x4E3, 0x4E2},
    {0x4E5, 0x4E4}, {0x4E7, 0x4E6}, {0x4E9, 0x4E8}, {0x4EB, 0x4EA}, {0x4ED, 0x4EC}, {0x4EF, 0x4EE},
    {0x4F1, 0x4F0}, {0x4F3, 0x4F2}, {0x4F5, 0x4F4}, {0x4F7, 0x4F6}, {0x4F9, 0x4F8}, {0x4FB, 0x4FA},
    {0x4FD, 0x4FC}, {0x4FF, 0x4FE}, {0x501, 0x500}, {0x503, 0x502}, {0x505, 0x504}, {0x507, 0x506},
    {0x509, 0x508}, {0x50B, 0x50A}, {0x50D, 0x50C}, {0x50F, 0x50E}, {0x511, 0x510}, {0x513, 0x512},
    {0x515, 0x514}, {0x517, 0x516}, {0x519, 0x518}, {0x51B, 0x51A}, {0x51D, 0x51C}, {0x51F, 0x51E},
    {0x521, 0x520}, {0x523, 0x522}, {0x525, 0x524}, {0x527, 0x526}, {0x529, 0x528}, {0x52B, 0x52A},
    {0x52D, 0x52C}, {0x52F, 0x52E}, {0x561, 0x531}, {0x562, 0x532}, {0x563, 0x533}, {0x564, 0x534},
    {0x565, 0x535}, {0x566, 0x536}, {0x567, 0x537}, {0x568, 0x538}, {0x569, 0x539}, {0x56A, 0x53A},
    {0x56B, 0x53B}, {0x56C, 0x53C}, {0x56D, 0x53D}, {0x56E, 0x53E}, {0x56F, 0x53F}, {0x570, 0x540},
    {0x571, 0x541}, {0x572, 0x542}, {0x573, 0x543}, {0x574, 0x544}, {0x575, 0x545}, {0x576, 0x546},
    {0x577, 0x547}, {0x578, 0x548}, {0x579, 0x549}, {0x57A, 0x54A}, {0x57B, 0x54B}, {0x57C, 0x54C},
    {0x57D, 0x54D}, {0x57E, 0x54E}, {0x57F, 0x54F}, {0x580, 0x550}, {0x581, 0x551}, {0x582, 0x552},
    {0x583, 0x553}, {0x584, 0x554}, {0x585, 0x555}, {0x586, 0x556}, {0x10D0, 0x1C90}, {0x10D1, 0x1C91},
    {0x10D2, 0x1C92}, {0x10D3, 0x1C93}, {0x10D4, 0x1C94}, {0x10D5, 0x1C95}, {0x10D6, 0x1C96}, {0x10D7, 0x1C97},
    {0x10D8, 0x1C98}, {0x10D9, 0x1C99}, {0x10DA, 0x1C9A}, {0x10DB, 0x1C9B}, {0x10DC, 0x1C9C}, {0x10DD, 0x1C9D},
    {0x10DE, 0x1C9E}, {0x10DF, 0x1C9F}, {0x10E0, 0x1CA0}, {0x10E1, 0x1CA1}, {0x10E2, 0x1CA2}, {0x10E3, 0x1CA3},
    {0x10E4, 0x1CA4}, {0x10E5, 0x1CA5}, {0x10E6, 0x1CA6}, {0x10E7, 0x1CA7}, {0x10E8, 0x1CA8}, {0x10E9, 0x1CA9},
    {0x10EA, 0x1CAA}, {0x10EB, 0x1CAB}, {0x10EC, 0x1CAC}, {0x10ED, 0x1CAD}, {0x10EE, 0x1CAE}, {0x10EF, 0x1CAF},
    {0x10F0, 0x1CB0}, {0x10F1, 0x1CB1}, {0x10F2, 0x1CB2}, {0x10F3, 0x1CB3}, {0x10F4, 0x1CB4}, {0x10F5, 0x1CB5},
    {0x10F6, 0x1CB6}, {0x10F7, 0x1CB7}, {0x10F8, 0x1CB8}, {0x10F9, 0x1CB9}, {0x10FA, 0x1CBA}, {0x10FD, 0x1CBD},
    {0x10FE, 0x1CBE}, {0x10FF, 0x1CBF}, {0x13F8, 0x13F0}, {0x13F9, 0x13F1}, {0x13FA, 0x13F2}, {0x13FB, 0x13F3},
    {0x13FC, 0x13F4}, {0x13FD, 0x13F5}, {0x1C80, 0x412}, {0x1C81, 0x414}, {0x1C82, 0x41E}, {0x1C83, 0x421},
    {0x1C84, 0x422}, {0x1C85, 0x422}, {0x1C86, 0x42A}, {0x1C87, 0x462}, {0x1C88, 0xA64A}, {0x1C8A, 0x1C89},
    {0x1D79, 0xA77D}, {0x1D7D, 0x2C63}, {0x1D8E, 0xA7C6}, {0x1E01, 0x1E00}, {0x1E03, 0x1E02}, {0x1E05, 0x1E04},
    {0x1E07, 0x1E06}, {0x1E09, 0x1E08}, {0x1E0B, 0x1E0A}, {0x1E0D, 0x1E0C}, {0x1E0F, 0x1E0E}, {0x1E11, 0x1E10},
    {0x1E13, 0x1E12}, {0x1E15, 0x1E14}, {0x1E17, 0x1E16}, {0x1E19, 0x1E18}, {0x1E1B, 0x1E1A}, {0x1E1D, 0x1E1C},
    {0x1E1F, 0x1E1E}, {0x1E21, 0x1E20}, {0x1E23, 0x1E22}, {0x1E25, 0x1E24}, {0x1E27, 0x1E26}, {0x1E29, 0x1E28},
    {0x1E2B, 0x1E2A}, {0x1E2D, 0x1E2C}, {0x1E2F, 0x1E2E}, {0x1E31, 0x1E30}, {0x1E33, 0x1E32}, {0x1E35, 0x1E34},
    {0x1E37, 0x1E36}, {0x1E39, 0x1E38}, {0x1E3B, 0x1E3A}, {0x1E3D, 0x1E3C}, {0x1E3F, 0x1E3E}, {0x1E41, 0x1E40},
    {0x1E43, 0x1E42}, {0x1E45, 0x1E44}, {0x1E47, 0x1E46}, {0x1E49, 0x1E48}, {0x1E4B, 0x1E4A}, {0x1E4D, 0x1E4C},
    {0x1E4F, 0x1E4E}, {0x1E51, 0x1E50}, {0x1E53, 0x1E52}, {0x1E55, 0x1E54}, {0x1E57, 0x1E56}, {0x1E59, 0x1E58},
    {0x1E5B, 0x1E5A}, {0x1E5D, 0x1E5C}, {0x1E5F, 0x1E5E}, {0x1E61, 0x1E60}, {0x1E63, 0x1E62}, {0x1E65, 0x1E64},
    {0x1E67, 0x1E66}, {0x1E69, 0x1E68}, {0x1E6B, 0x1E6A}, {0x1E6D, 0x1E6C}, {0x1E6F, 0x1E6E}, {0x1E71, 0x1E70},
    {0x1E73, 0x1E72}, {0x1E75, 0x1E74}, {0x1E77, 0x1E76}, {0x1E79, 0x1E78}, {0x1E7B, 0x1E7A}, {0x1E7D, 0x1E7C},
    {0x1E7F, 0x1E7E}, {0x1E81, 0x1E80}, {0x1E83, 0x1E82}, {0x1E85, 0x1E84}, {0x1E87, 0x1E86}, {0x1E89, 0x1E88},
    {0x1E8B, 0x1E8A}, {0x1E8D, 0x1E8C}, {0x1E8F, 0x1E8E}, {0x1E91, 0x1E90}, {0x1E93, 0x1E92}, {0x1E95, 0x1E94},
    {0x1E9B, 0x1E60}, {0x1EA1, 0x1EA0}, {0x1EA3, 0x1EA2}, {0x1EA5, 0x1EA4}, {0x1EA7, 0x1EA6}, {0x1EA9, 0x1EA8},
    {0x1EAB, 0x1EAA}, {0x1EAD, 0x1EAC}, {0x1EAF, 0x1EAE}, {0x1EB1, 0x1EB0}, {0x1EB3, 0x1EB2}, {0x1EB5, 0x1EB4},
    {0x1EB7, 0x1EB6}, {0x1EB9, 0x1EB8}, {0x1EBB, 0x1EBA}, {0x1EBD, 0x1EBC}, {0x1EBF, 0x1EBE}, {0x1EC1, 0x1EC0},
    {0x1EC3, 0x1EC2}, {0x1EC5, 0x1EC4}, {0x1EC7, 0x1EC6}, {0x1EC9, 0x1EC8}, {0x1ECB, 0x1ECA}, {0x1ECD, 0x1ECC},
    {0x1ECF, 0x1ECE}, {0x1ED1, 0x1ED0}, {0x1ED3, 0x1ED2}, {0x1ED5, 0x1ED4}, {0x1ED7, 0x1ED6}, {0x1ED9, 0x1ED8},
    {0x1EDB, 0x1EDA}, {0x1EDD, 0x1EDC}, {0x1EDF, 0x1EDE}, {0x1EE1, 0x1EE0}, {0x1EE3, 0x1EE2}, {0x1EE5, 0x1EE4},
    {0x1EE7, 0x1EE6}, {0x1EE9, 0x1EE8}, {0x1EEB, 0x1EEA}, {0x1EED, 0x1EEC}, {0x1EEF, 0x1EEE}, {0x1EF1, 0x1EF0},
    {0x1EF3, 0x1EF2}, {0x1EF5, 0x1EF4}, {0x1EF7, 0x1EF6}, {0x1EF9, 0x1EF8}, {0x1EFB, 0x1EFA}, {0x1EFD, 0x1EFC},
    {0x1EFF, 0x1EFE}, {0x1F00, 0x1F08}, {0x1F01, 0x1F09}, {0x1F02, 0x1F0A}, {0x1F03, 0x1F0B}, {0x1F04, 0x1F0C},
    {0x1F05, 0x1F0D}, {0x1F06, 0x1F0E}, {0x1F07, 0x1F0F}, {0x1F10, 0x1F18}, {0x1F11, 0x1F19}, {0x1F12, 0x1F1A},
    {0x1F13, 0x1F1B}, {0x1F14, 0x1F1C}, {0x1F15, 0x1F1D}, {0x1F20, 0x1F28}, {0x1F21, 0x1F29}, {0x1F22, 0x1F2A},
    {0x1F23, 0x1F2B}, {0x1F24, 0x1F2C}, {0x1F25, 0x1F2D}, {0x1F26, 0x1F2E}, {0x1F27, 0x1F2F}, {0x1F30, 0x1F38},
    {0x1F31, 0x1F39}, {0x1F32, 0x1F3A}, {0x1F33, 0x1F3B}, {0x1F34, 0x1F3C}, {0x1F35, 0x1F3D}, {0x1F36, 0x1F3E},
    {0x1F37, 0x1F3F}, {0x1F40, 0x1F48}, {0x1F41, 0x1F49}, {0x1F42, 0x1F4A}, {0x1F43, 0x1F4B}, {0x1F44, 0x1F4C},
    {0x1F45, 0x1F4D}, {0x1F51, 0x1F59}, {0x1F53, 0x1F5B}, {0x1F55, 0x1F5D}, {0x1F57, 0x1F5F}, {0x1F60, 0x1F68},
    {0x1F61, 0x1F69}, {0x1F62, 0x1F6A}, {0x1F63, 0x1F6B}, {0x1F64, 0x1F6C}, {0x1F65, 0x1F6D}, {0x1F66, 0x1F6E},
    {0x1F67, 0x1F6F}, {0x1F70, 0x1FBA}, {0x1F71, 0x1FBB}, {0x1F72, 0x1FC8}, {0x1F73, 0x1FC9}, {0x1F74, 0x1FCA},
    {0x1F75, 0x1FCB}, {0x1F76, 0x1FDA}, {0x1F77, 0x1FDB}, {0x1F78, 0x1FF8}, {0x1F79, 0x1FF9}, {0x1F7A, 0x1FEA},
    {0x1F7B, 0x1FEB}, {0x1F7C, 0x1FFA}, {0x1F7D, 0x1FFB}, {0x1F80, 0x1F88}, {0x1F81, 0x1F89}, {0x1F82, 0x1F8A},
    {0x1F83, 0x1F8B}, {0x1F84, 0x1F8C}, {0x1F85, 0x1F8D}, {0x1F86, 0x1F8E}, {0x1F87, 0x1F8F}, {0x1F90, 0x1F98},
    {0x1F91, 0x1F99}, {0x1F92, 0x1F9A}, {0x1F93, 0x1F9B}, {0x1F94, 0x1F9C}, {0x1F95, 0x1F9D}, {0x1F96, 0x1F9E},
    {0x1F97, 0x1F9F}, {0x1FA0, 0x1FA8}, {0x1FA1, 0x1FA9}, {0x1FA2, 0x1FAA}, {0x1FA3, 0x1FAB}, {0x1FA4, 0x1FAC},
    {0x1FA5, 0x1FAD}, {0x1FA6, 0x1FAE}, {0x1FA7, 0x1FAF}, {0x1FB0, 0x1FB8}, {0x1FB1, 0x1FB9}, {0x1FB3, 0x1FBC},
    {0x1FBE, 0x399}, {0x1FC3, 0x1FCC}, {0x1FD0, 0x1FD8}, {0x1FD1, 0x1FD9}, {0x1FE0, 0x1FE8}, {0x1FE1, 0x1FE9},
    {0x1FE5, 0x1FEC}, {0x1FF3, 0x1FFC}, {0x214E, 0x2132}, {0x2170, 0x2160}, {0x2171, 0x2161}, {0x2172, 0x2162},
    {0x2173, 0x2163}, {0x2174, 0x2164}, {0x2175, 0x2165}, {0x2176, 0x2166}, {0x2177, 0x2167}, {0x2178, 0x2168},
    {0x2179, 0x2169}, {0x217A, 0x216A}, {0x217B, 0x216B}, {0x217C, 0x216C}, {0x217D, 0x216D}, {0x217E, 0x216E},
    {0x217F, 0x216F}, {0x2184, 0x2183}, {0x24D0, 0x24B6}, {0x24D1, 0x24B7}, {0x24D2, 0x24B8}, {0x24D3, 0x24B9},
    {0x24D4, 0x24BA}, {0x24D5, 0x24BB}, {0x24D6, 0x24BC}, {0x24D7, 0x24BD}, {0x24D8, 0x24BE}, {0x24D9, 0x24BF},
    {0x24DA, 0x24C0}, {0x24DB, 0x24C1}, {0x24DC, 0x24C2}, {0x24DD, 0x24C3}, {0x24DE, 0x24C4}, {0x24DF, 0x24C5},
    {0x24E0, 0x24C6}, {0x24E1, 0x24C7}, {0x24E2, 0x24C8}, {0x24E3, 0x24C9}, {0x24E4, 0x24CA}, {0x24E5, 0x24CB},
    {0x24E6, 0x24CC}, {0x24E7, 0x24CD}, {0x24E8, 0x24CE}, {0x24E9, 0x24CF}, {0x2C30, 0x2C00}, {0x2C31, 0x2C01},
    {0x2C32, 0x2C02}, {0x2C33, 0x2C03}, {0x2C34, 0x2C04}, {0x2C35, 0x2C05}, {0x2C36, 0x2C06}, {0x2C37, 0x2C07},
    {0x2C38, 0x2C08}, {0x2C39, 0x2C09}, {0x2C3A, 0x2C0A}, {0x2C3B, 0x2C0B}, {0x2C3C, 0x2C0C}, {0x2C3D, 0x2C0D},
    {0x2C3E, 0x2C0E}, {0x2C3F, 0x2C0F}, {0x2C40, 0x2C10}, {0x2C41, 0x2C11}, {0x2C42, 0x2C12}, {0x2C43, 0x2C13},
    {0x2C44, 0x2C14}, {0x2C45, 0x2C15}, {0x2C46, 0x2C16}, {0x2C47, 0x2C17}, {0x2C48, 0x2C18}, {0x2C49, 0x2C19},
    {0x2C4A, 0x2C1A}, {0x2C4B, 0x2C1B}, {0x2C4C, 0x2C1C}, {0x2C4D, 0x2C1D}, {0x2C4E, 0x2C1E}, {0x2C4F, 0x2C1F},
    {0x2C50, 0x2C20}, {0x2C51, 0x2C21}, {0x2C52, 0x2C22}, {0x2C53, 0x2C23}, {0x2C54, 0x2C24}, {0x2C55, 0x2C25},
    {0x2C56, 0x2C26}, {0x2C57, 0x2C27}, {0x2C58, 0x2C28}, {0x2C59, 0x2C29}, {0x2C5A, 0x2C2A}, {0x2C5B, 0x2C2B},
    {0x2C5C, 0x2C2C}, {0x2C5D, 0x2C2D}, {0x2C5E, 0x2C2E}, {0x2C5F, 0x2C2F}, {0x2C61, 0x2C60}, {0x2C65, 0x23A},
    {0x2C66, 0x23E}, {0x2C68, 0x2C67}, {0x2C6A, 0x2C69}, {0x2C6C, 0x2C6B}, {0x2C73, 0x2C72}, {0x2C76, 0x2C75},
    {0x2C81, 0x2C80}, {0x2C83, 0x2C82}, {0x2C85, 0x2C84}, {0x2C87, 0x2C86}, {0x2C89, 0x2C88}, {0x2C8B, 0x2C8A},
    {0x2C8D, 0x2C8C}, {0x2C8F, 0x2C8E}, {0x2C91, 0x2C90}, {0x2C93, 0x2C92}, {0x2C95, 0x2C94}, {0x2C97, 0x2C96},
    {0x2C99, 0x2C98}, {0x2C9B, 0x2C9A}, {0x2C9D, 0x2C9C}, {0x2C9F, 0x2C9E}, {0x2CA1, 0x2CA0}, {0x2CA3, 0x2CA2},
    {0x2CA5, 0x2CA4}, {0x2CA7, 0x2CA6}, {0x2CA9, 0x2CA8}, {0x2CAB, 0x2CAA}, {0x2CAD, 0x2CAC}, {0x2CAF, 0x2CAE},
    {0x2CB1, 0x2CB0}, {0x2CB3, 0x2CB2}, {0x2CB5, 0x2CB4}, {0x2CB7, 0x2CB6}, {0x2CB9, 0x2CB8}, {0x2CBB, 0x2CBA},
    {0x2CBD, 0x2CBC}, {0x2CBF, 0x2CBE}, {0x2CC1, 0x2CC0}, {0x2CC3, 0x2CC2}, {0x2CC5, 0x2CC4}, {0x2CC7, 0x2CC6},
    {0x2CC9, 0x2CC8}, {0x2CCB, 0x2CCA}, {0x2CCD, 0x2CCC}, {0x2CCF, 0x2CCE}, {0x2CD1, 0x2CD0}, {0x2CD3, 0x2CD2},
    {0x2CD5, 0x2CD4}, {0x2CD7, 0x2CD6}, {0x2CD9, 0x2CD8}, {0x2CDB, 0x2CDA}, {0x2CDD, 0x2CDC}, {0x2CDF, 0x2CDE},
    {0x2CE1, 0x2CE0}, {0x2CE3, 0x2CE2}, {0x2CEC, 0x2CEB}, {0x2CEE, 0x2CED}, {0x2CF3, 0x2CF2}, {0x2D00, 0x10A0},
    {0x2D01, 0x10A1}, {0x2D02, 0x10A2}, {0x2D03, 0x10A3}, {0x2D04, 0x10A4}, {0x2D05, 0x10A5}, {0x2D06, 0x10A6},
    {0x2D07, 0x10A7}, {0x2D08, 0x10A8}, {0x2D09, 0x10A9}, {0x2D0A, 0x10AA}, {0x2D0B, 0x10AB}, {0x2D0C, 0x10AC},
    {0x2D0D, 0x10AD}, {0x2D0E, 0x10AE}, {0x2D0F, 0x10AF}, {0x2D10, 0x10B0}, {0x2D11, 0x10B1}, {0x2D12, 0x10B2},
    {0x2D13, 0x10B3}, {0x2D14, 0x10B4}, {0x2D15, 0x10B5}, {0x2D16, 0x10B6}, {0x2D17, 0x10B7}, {0x2D18, 0x10B8},
    {0x2D19, 0x10B9}, {0x2D1A, 0x10BA}, {0x2D1B, 0x10BB}, {0x2D1C, 0x10BC}, {0x2D1D, 0x10BD}, {0x2D1E, 0x10BE},
    {0x2D1F, 0x10BF}, {0x2D20, 0x10C0}, {0x2D21, 0x10C1}, {0x2D22, 0x10C2}, {0x2D23, 0x10C3}, {0x2D24, 0x10C4},
    {0x2D25, 0x10C5}, {0x2D27, 0x10C7}, {0x2D2D, 0x10CD}, {0xA641, 0xA640}, {0xA643, 0xA642}, {0xA645, 0xA644},
    {0xA647, 0xA646}, {0xA649, 0xA648}, {0xA64B, 0xA64A}, {0xA64D, 0xA64C}, {0xA64F, 0xA64E}, {0xA651, 0xA650},
    {0xA653, 0xA652}, {0xA655, 0xA654}, {0xA657, 0xA656}, {0xA659, 0xA658}, {0xA65B, 0xA65A}, {0xA65D, 0xA65C},
    {0xA65F, 0xA65E}, {0xA661, 0xA660}, {0xA663, 0xA662}, {0xA665, 0xA664}, {0xA667, 0xA666}, {0xA669, 0xA668},
    {0xA66B, 0xA66A}, {0xA66D, 0xA66C}, {0xA681, 0xA680}, {0xA683, 0xA682}, {0xA685, 0xA684}, {0xA687, 0xA686},
    {0xA689, 0xA688}, {0xA68B, 0xA68A}, {0xA68D, 0xA68C}, {0xA68F, 0xA68E}, {0xA691, 0xA690}, {0xA693, 0xA692},
    {0xA695, 0xA694}, {0xA697, 0xA696}, {0xA699, 0xA698}, {0xA69B, 0xA69A}, {0xA723, 0xA722}, {0xA725, 0xA724},
    {0xA727, 0xA726}, {0xA729, 0xA728}, {0xA72B, 0xA72A}, {0xA72D, 0xA72C}, {0xA72F, 0xA72E}, {0xA733, 0xA732},
    {0xA735, 0xA734}, {0xA737, 0xA736}, {0xA739, 0xA738}, {0xA73B, 0xA73A}, {0xA73D, 0xA73C}, {0xA73F, 0xA73E},
    {0xA741, 0xA740}, {0xA743, 0xA742}, {0xA745, 0xA744}, {0xA747, 0xA746}, {0xA749, 0xA748}, {0xA74B, 0xA74A},
    {0xA74D, 0xA74C}, {0xA74F, 0xA74E}, {0xA751, 0xA750}, {0xA753, 0xA752}, {0xA755, 0xA754}, {0xA757, 0xA756},
    {0xA759, 0xA758}, {0xA75B, 0xA75A}, {0xA75D, 0xA75C}, {0xA75F, 0xA75E}, {0xA761, 0xA760}, {0xA763, 0xA762},
    {0xA765, 0xA764}, {0xA767, 0xA766}, {0xA769, 0xA768}, {0xA76B, 0xA76A}, {0xA76D, 0xA76C}, {0xA76F, 0xA76E},
    {0xA77A, 0xA779}, {0xA77C, 0xA77B}, {0xA77F, 0xA77E}, {0xA781, 0xA780}, {0xA783, 0xA782}, {0xA785, 0xA784},
    {0xA787, 0xA786}, {0xA78C, 0xA78B}, {0xA791, 0xA790}, {0xA793, 0xA792}, {0xA794, 0xA7C4}, {0xA797, 0xA796},
    {0xA799, 0xA798}, {0xA79B, 0xA79A}, {0xA79D, 0xA79C}, {0xA79F, 0xA79E}, {0xA7A1, 0xA7A0}, {0xA7A3, 0xA7A2},
    {0xA7A5, 0xA7A4}, {0xA7A7, 0xA7A6}, {0xA7A9, 0xA7A8}, {0xA7B5, 0xA7B4}, {0xA7B7, 0xA7B6}, {0xA7B9, 0xA7B8},
    {0xA7BB, 0xA7BA}, {0xA7BD, 0xA7BC}, {0xA7BF, 0xA7BE}, {0xA7C1, 0xA7C0}, {0xA7C3, 0xA7C2}, {0xA7C8, 0xA7C7},
    {0xA7CA, 0xA7C9}, {0xA7CD, 0xA7CC}, {0xA7D1, 0xA7D0}, {0xA7D7, 0xA7D6}, {0xA7D9, 0xA7D8}, {0xA7DB, 0xA7DA},
    {0xA7F6, 0xA7F5}, {0xAB53, 0xA7B3}, {0xAB70, 0x13A0}, {0xAB71, 0x13A1}, {0xAB72, 0x13A2}, {0xAB73, 0x13A3},
    {0xAB74, 0x13A4}, {0xAB75, 0x13A5}, {0xAB76, 0x13A6}, {0xAB77, 0x13A7}, {0xAB78, 0x13A8}, {0xAB79, 0x13A9},
    {0xAB7A, 0x13AA}, {0xAB7B, 0x13AB}, {0xAB7C, 0x13AC}, {0xAB7D, 0x13AD}, {0xAB7E, 0x13AE}, {0xAB7F, 0x13AF},
    {0xAB80, 0x13B0}, {0xAB81, 0x13B1}, {0xAB82, 0x13B2}, {0xAB83, 0x13B3}, {0xAB84, 0x13B4}, {0xAB85, 0x13B5},
    {0xAB86, 0x13B6}, {0xAB87, 0x13B7}, {0xAB88, 0x13B8}, {0xAB89, 0x13B9}, {0xAB8A, 0x13BA}, {0xAB8B, 0x13BB},
    {0xAB8C, 0x13BC}, {0xAB8D, 0x13BD}, {0xAB8E, 0x13BE}, {0xAB8F, 0x13BF}, {0xAB90, 0x13C0}, {0xAB91, 0x13C1},
    {0xAB92, 0x13C2}, {0xAB93, 0x13C3}, {0xAB94, 0x13C4}, {0xAB95, 0x13C5}, {0xAB96, 0x13C6}, {0xAB97, 0x13C7},
    {0xAB98, 0x13C8}, {0xAB99, 0x13C9}, {0xAB9A, 0x13CA}, {0xAB9B, 0x13CB}, {0xAB9C, 0x13CC}, {0xAB9D, 0x13CD},
    {0xAB9E, 0x13CE}, {0xAB9F, 0x13CF}, {0xABA0, 0x13D0}, {0xABA1, 0x13D1}, {0xABA2, 0x13D2}, {0xABA3, 0x13D3},
    {0xABA4, 0x13D4}, {0xABA5, 0x13D5}, {0xABA6, 0x13D6}, {0xABA7, 0x13D7}, {0xABA8, 0x13D8}, {0xABA9, 0x13D9},
    {0xABAA, 0x13DA}, {0xABAB, 0x13DB}, {0xABAC, 0x13DC}, {0xABAD, 0x13DD}, {0xABAE, 0x13DE}, {0xABAF, 0x13DF},
    {0xABB0, 0x13E0}, {0xABB1, 0x13E1}, {0xABB2, 0x13E2}, {0xABB3, 0x13E3}, {0xABB4, 0x13E4}, {0xABB5, 0x13E5},
    {0xABB6, 0x13E6}, {0xABB7, 0x13E7}, {0xABB8, 0x13E8}, {0xABB9, 0x13E9}, {0xABBA, 0x13EA}, {0xABBB, 0x13EB},
    {0xABBC, 0x13EC}, {0xABBD, 0x13ED}, {0xABBE, 0x13EE}, {0xABBF, 0x13EF}, {0xFF41, 0xFF21}, {0xFF42, 0xFF22},
    {0xFF43, 0xFF23}, {0xFF44, 0xFF24}, {0xFF45, 0xFF25}, {0xFF46, 0xFF26}, {0xFF47, 0xFF27}, {0xFF48, 0xFF28},
    {0xFF49, 0xFF29}, {0xFF4A, 0xFF2A}, {0xFF4B, 0xFF2B}, {0xFF4C, 0xFF2C}, {0xFF4D, 0xFF2D}, {0xFF4E, 0xFF2E},
    {0xFF4F, 0xFF2F}, {0xFF50, 0xFF30}, {0xFF51, 0xFF31}, {0xFF52, 0xFF32}, {0xFF53, 0xFF33}, {0xFF54, 0xFF34},
    {0xFF55, 0xFF35}, {0xFF56, 0xFF36}, {0xFF57, 0xFF37}, {0xFF58, 0xFF38}, {0xFF59, 0xFF39}, {0xFF5A, 0xFF3A},
    {0x10428, 0x10400}, {0x10429, 0x10401}, {0x1042A, 0x10402}, {0x1042B, 0x10403}, {0x1042C, 0x10404}, {0x1042D, 0x10405},
    {0x1042E, 0x10406}, {0x1042F, 0x10407}, {0x10430, 0x10408}, {0x10431, 0x10409}, {0x10432, 0x1040A}, {0x10433, 0x1040B},
    {0x10434, 0x1040C}, {0x10435, 0x1040D}, {0x10436, 0x1040E}, {0x10437, 0x1040F}, {0x10438, 0x10410}, {0x10439, 0x10411},
    {0x1043A, 0x10412}, {0x1043B, 0x10413}, {0x1043C, 0x10414}, {0x1043D, 0x10415}, {0x1043E, 0x10416}, {0x1043F, 0x10417},
    {0x10440, 0x10418}, {0x10441, 0x10419}, {0x10442, 0x1041A}, {0x10443, 0x1041B}, {0x10444, 0x1041C}, {0x10445, 0x1041D},
    {0x10446, 0x1041E}, {0x10447, 0x1041F}, {0x10448, 0x10420}, {0x10449, 0x10421}, {0x1044A, 0x10422}, {0x1044B, 0x10423},
    {0x1044C, 0x10424}, {0x1044D, 0x10425}, {0x1044E, 0x10426}, {0x1044F, 0x10427}, {0x104D8, 0x104B0}, {0x104D9, 0x104B1},
    {0x104DA, 0x104B2}, {0x104DB, 0x104B3}, {0x104DC, 0x104B4}, {0x104DD, 0x104B5}, {0x104DE, 0x104B6}, {0x104DF, 0x104B7},
    {0x104E0, 0x104B8}, {0x104E1, 0x104B9}, {0x104E2, 0x104BA}, {0x104E3, 0x104BB}, {0x104E4, 0x104BC}, {0x104E5, 0x104BD},
    {0x104E6, 0x104BE}, {0x104E7, 0x104BF}, {0x104E8, 0x104C0}, {0x104E9, 0x104C1}, {0x104EA, 0x104C2}, {0x104EB, 0x104C3},
    {0x104EC, 0x104C4}, {0x104ED, 0x104C5}, {0x104EE, 0x104C6}, {0x104EF, 0x104C7}, {0x104F0, 0x104C8}, {0x104F1, 0x104C9},
    {0x104F2, 0x104CA}, {0x104F3, 0x104CB}, {0x104F4, 0x104CC}, {0x104F5, 0x104CD}, {0x104F6, 0x104CE}, {0x104F7, 0x104CF},
    {0x104F8, 0x104D0}, {0x104F9, 0x104D1}, {0x104FA, 0x104D2}, {0x104FB, 0x104D3}, {0x10597, 0x10570}, {0x10598, 0x10571},
    {0x10599, 0x10572}, {0x1059A, 0x10573}, {0x1059B, 0x10574}, {0x1059C, 0x10575}, {0x1059D, 0x10576}, {0x1059E, 0x10577},
    {0x1059F, 0x10578}, {0x105A0, 0x10579}, {0x105A1, 0x1057A}, {0x105A3, 0x1057C}, {0x105A4, 0x1057D}, {0x105A5, 0x1057E},
    {0x105A6, 0x1057F}, {0x105A7, 0x10580}, {0x105A8, 0x10581}, {0x105A9, 0x10582}, {0x105AA, 0x10583}, {0x105AB, 0x10584},
    {0x105AC, 0x10585}, {0x105AD, 0x10586}, {0x105AE, 0x10587}, {0x105AF, 0x10588}, {0x105B0, 0x10589}, {0x105B1, 0x1058A},
    {0x105B3, 0x1058C}, {0x105B4, 0x1058D}, {0x105B5, 0x1058E}, {0x105B6, 0x1058F}, {0x105B7, 0x10590}, {0x105B8, 0x10591},
    {0x105B9, 0x10592}, {0x105BB, 0x10594}, {0x105BC, 0x10595}, {0x10CC0, 0x10C80}, {0x10CC1, 0x10C81}, {0x10CC2, 0x10C82},
    {0x10CC3, 0x10C83}, {0x10CC4, 0x10C84}, {0x10CC5, 0x10C85}, {0x10CC6, 0x10C86}, {0x10CC7, 0x10C87}, {0x10CC8, 0x10C88},
    {0x10CC9, 0x10C89}, {0x10CCA, 0x10C8A}, {0x10CCB, 0x10C8B}, {0x10CCC, 0x10C8C}, {0x10CCD, 0x10C8D}, {0x10CCE, 0x10C8E},
    {0x10CCF, 0x10C8F}, {0x10CD0, 0x10C90}, {0x10CD1, 0x10C91}, {0x10CD2, 0x10C92}, {0x10CD3, 0x10C93}, {0x10CD4, 0x10C94},
    {0x10CD5, 0x10C95}, {0x10CD6, 0x10C96}, {0x10CD7, 0x10C97}, {0x10CD8, 0x10C98}, {0x10CD9, 0x10C99}, {0x10CDA, 0x10C9A},
    {0x10CDB, 0x10C9B}, {0x10CDC, 0x10C9C}, {0x10CDD, 0x10C9D}, {0x10CDE, 0x10C9E}, {0x10CDF, 0x10C9F}, {0x10CE0, 0x10CA0},
    {0x10CE1, 0x10CA1}, {0x10CE2, 0x10CA2}, {0x10CE3, 0x10CA3}, {0x10CE4, 0x10CA4}, {0x10CE5, 0x10CA5}, {0x10CE6, 0x10CA6},
    {0x10CE7, 0x10CA7}, {0x10CE8, 0x10CA8}, {0x10CE9, 0x10CA9}, {0x10CEA, 0x10CAA}, {0x10CEB, 0x10CAB}, {0x10CEC, 0x10CAC},
    {0x10CED, 0x10CAD}, {0x10CEE, 0x10CAE}, {0x10CEF, 0x10CAF}, {0x10CF0, 0x10CB0}, {0x10CF1, 0x10CB1}, {0x10CF2, 0x10CB2},
    {0x10D70, 0x10D50}, {0x10D71, 0x10D51}, {0x10D72, 0x10D52}, {0x10D73, 0x10D53}, {0x10D74, 0x10D54}, {0x10D75, 0x10D55},
    {0x10D76, 0x10D56}, {0x10D77, 0x10D57}, {0x10D78, 0x10D58}, {0x10D79, 0x10D59}, {0x10D7A, 0x10D5A}, {0x10D7B, 0x10D5B},
    {0x10D7C, 0x10D5C}, {0x10D7D, 0x10D5D}, {0x10D7E, 0x10D5E}, {0x10D7F, 0x10D5F}, {0x10D80, 0x10D60}, {0x10D81, 0x10D61},
    {0x10D82, 0x10D62}, {0x10D83, 0x10D63}, {0x10D84, 0x10D64}, {0x10D85, 0x10D65}, {0x118C0, 0x118A0}, {0x118C1, 0x118A1},
    {0x118C2, 0x118A2}, {0x118C3, 0x118A3}, {0x118C4, 0x118A4}, {0x118C5, 0x118A5}, {0x118C6, 0x118A6}, {0x118C7, 0x118A7},
    {0x118C8, 0x118A8}, {0x118C9, 0x118A9}, {0x118CA, 0x118AA}, {0x118CB, 0x118AB}, {0x118CC, 0x118AC}, {0x118CD, 0x118AD},
    {0x118CE, 0x118AE}, {0x118CF, 0x118AF}, {0x118D0, 0x118B0}, {0x118D1, 0x118B1}, {0x118D2, 0x118B2}, {0x118D3, 0x118B3},
    {0x118D4, 0x118B4}, {0x118D5, 0x118B5}, {0x118D6, 0x118B6}, {0x118D7, 0x118B7}, {0x118D8, 0x118B8}, {0x118D9, 0x118B9},
    {0x118DA, 0x118BA}, {0x118DB, 0x118BB}, {0x118DC, 0x118BC}, {0x118DD, 0x118BD}, {0x118DE, 0x118BE}, {0x118DF, 0x118BF},
    {0x16E60, 0x16E40}, {0x16E61, 0x16E41}, {0x16E62, 0x16E42}, {0x16E63, 0x16E43}, {0x16E64, 0x16E44}, {0x16E65, 0x16E45},
    {0x16E66, 0x16E46}, {0x16E67, 0x16E47}, {0x16E68, 0x16E48}, {0x16E69, 0x16E49}, {0x16E6A, 0x16E4A}, {0x16E6B, 0x16E4B},
    {0x16E6C, 0x16E4C}, {0x16E6D, 0x16E4D}, {0x16E6E, 0x16E4E}, {0x16E6F, 0x16E4F}, {0x16E70, 0x16E50}, {0x16E71, 0x16E51},
    {0x16E72, 0x16E52}, {0x16E73, 0x16E53}, {0x16E74, 0x16E54}, {0x16E75, 0x16E55}, {0x16E76, 0x16E56}, {0x16E77, 0x16E57},
    {0x16E78, 0x16E58}, {0x16E79, 0x16E59}, {0x16E7A, 0x16E5A}, {0x16E7B, 0x16E5B}, {0x16E7C, 0x16E5C}, {0x16E7D, 0x16E5D},
    {0x16E7E, 0x16E5E}, {0x16E7F, 0x16E5F}, {0x1E922, 0x1E900}, {0x1E923, 0x1E901}, {0x1E924, 0x1E902}, {0x1E925, 0x1E903},
    {0x1E926, 0x1E904}, {0x1E927, 0x1E905}, {0x1E928, 0x1E906}, {0x1E929, 0x1E907}, {0x1E92A, 0x1E908}, {0x1E92B, 0x1E909},
    {0x1E92C, 0x1E90A}, {0x1E92D, 0x1E90B}, {0x1E92E, 0x1E90C}, {0x1E92F, 0x1E90D}, {0x1E930, 0x1E90E}, {0x1E931, 0x1E90F},
    {0x1E932, 0x1E910}, {0x1E933, 0x1E911}, {0x1E934, 0x1E912}, {0x1E935, 0x1E913}, {0x1E936, 0x1E914}, {0x1E937, 0x1E915},
    {0x1E938, 0x1E916}, {0x1E939, 0x1E917}, {0x1E93A, 0x1E918}, {0x1E93B, 0x1E919}, {0x1E93C, 0x1E91A}, {0x1E93D, 0x1E91B},
    {0x1E93E, 0x1E91C}, {0x1E93F, 0x1E91D}, {0x1E940, 0x1E91E}, {0x1E941, 0x1E91F}, {0x1E942, 0x1E920}, {0x1E943, 0x1E921},
};
/* END generated by scripts/unicode/gen-lowercase.py */

/* c's simple case mapping from the tables above, or c. */
static uint32_t byn_case_map(uint32_t c, bool upper) {
    const uint32_t (*m)[2] = upper ? byn_upper_map : byn_lower_map;
    size_t lo = 0, hi = upper ? sizeof byn_upper_map / sizeof byn_upper_map[0] : sizeof byn_lower_map / sizeof byn_lower_map[0];
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (m[mid][0] == c) return m[mid][1];
        if (m[mid][0] < c) lo = mid + 1;
        else hi = mid;
    }
    return c;
}

byn_str byn_str_case(byn_str s, bool upper, byn_alloc* to) {
    if (s.len == 0) return s;
    /* A mapping can change the byte count (U+023A is 2 bytes, U+2C65 is 3), so measure first. */
    uint8_t b[4];
    int64_t len = 0;
    for (int64_t i = 0; i < s.len;) len += byn_utf8_put(b, byn_case_map(byn_str_next(s, &i), upper));
    uint8_t* out = to->resize(to, NULL, 0, len);
    for (int64_t i = 0, n = 0; i < s.len;) {
        int k = byn_utf8_put(b, byn_case_map(byn_str_next(s, &i), upper));
        memcpy(out + n, b, (size_t)k);
        n += k;
    }
    return (byn_str){out, len};
}

byn_str byn_str_padded(byn_str s, int64_t n, uint32_t c, byn_alloc* to, const char* file, int line) {
    int64_t runes = 0;
    for (int64_t pos = 0; pos < s.len; runes++) byn_str_next(s, &pos);
    uint8_t b[4];
    int w = byn_utf8_put(b, c);
    int64_t pad = n > runes ? n - runes : 0;
    if (pad > (INT64_MAX - s.len) / w) byn_panic("padded text is too long", file, line);
    int64_t len = s.len + pad * w;
    if (len == 0) return (byn_str){NULL, 0};
    uint8_t* out = to->resize(to, NULL, 0, len);
    if (s.len > 0) memcpy(out, s.ptr, (size_t)s.len);
    for (int64_t i = 0; i < pad; i++) memcpy(out + s.len + i * w, b, (size_t)w);
    return (byn_str){out, len};
}

byn_str byn_bytes_string(const uint8_t* p, int64_t n, byn_alloc* to) {
    /* At most "255, " per byte, plus the brackets. */
    uint8_t* out = to->resize(to, NULL, 0, n * 5 + 2);
    int64_t o = 0;
    out[o++] = '[';
    for (int64_t i = 0; i < n; i++) {
        if (i > 0) out[o++] = ',', out[o++] = ' ';
        uint8_t v = p[i];
        if (v >= 100) out[o++] = (uint8_t)('0' + v / 100);
        if (v >= 10) out[o++] = (uint8_t)('0' + v / 10 % 10);
        out[o++] = (uint8_t)('0' + v % 10);
    }
    out[o++] = ']';
    return (byn_str){out, o};
}

/* Kinds as in `BuiltinMember`'s view order: 0 runes, 1 utf16, 2 lines, 3 parts. */
bool byn_view_more(byn_text_view v, int64_t pos, int32_t kind) {
    if (kind == 3) return pos >= 0;
    return pos < v.s.len || (kind == 1 && v.pending != 0);
}

byn_text_view byn_parts(byn_str s, byn_str sep, int64_t limit, const char* file, int line) {
    if (sep.len == 0) byn_panic("parts with an empty separator", file, line);
    if (limit < 0) byn_panic("parts with a negative limit", file, line);
    return (byn_text_view){s, sep, limit, 0, {0}};
}

byn_text_view byn_parts_rune(byn_str s, uint32_t c, int64_t limit, const char* file, int line) {
    if (limit < 0) byn_panic("parts with a negative limit", file, line);
    byn_text_view v = {s, {NULL, 0}, limit, 0, {0}};
    v.sep.len = byn_utf8_put(v.rune, c);
    return v;
}

uint16_t byn_utf16_next(byn_text_view* v, int64_t* pos) {
    if (v->pending != 0) {
        uint16_t low = v->pending;
        v->pending = 0;
        return low;
    }
    uint32_t c = byn_str_next(v->s, pos);
    if (c < 0x10000) return (uint16_t)c;
    c -= 0x10000;
    v->pending = (uint16_t)(0xDC00 | (c & 0x3FF));
    return (uint16_t)(0xD800 | (c >> 10));
}

byn_str byn_lines_next(byn_text_view* v, int64_t* pos) {
    int64_t start = *pos, end = start;
    while (end < v->s.len && v->s.ptr[end] != '\n') end++;
    bool newline = end < v->s.len;
    *pos = newline ? end + 1 : end;
    if (newline && end > start && v->s.ptr[end - 1] == '\r') end--;
    return (byn_str){v->s.ptr + start, end - start};
}

byn_str byn_parts_next(byn_text_view* v, int64_t* pos) {
    int64_t start = *pos;
    byn_str sep = v->sep.ptr != NULL ? v->sep : (byn_str){v->rune, v->sep.len};
    int64_t at = v->limit == 1 ? -1 : byn_find(v->s, sep, start);
    if (at < 0) {
        *pos = -1;
        return (byn_str){v->s.ptr + start, v->s.len - start};
    }
    if (v->limit > 1) v->limit--;
    *pos = at + sep.len;
    return (byn_str){v->s.ptr + start, at - start};
}

uint16_t* byn_utf16_copy(byn_str s, int64_t* len, byn_alloc* to) {
    byn_text_view v = {s, {NULL, 0}, 0, 0, {0}};
    int64_t n = 0;
    for (int64_t pos = 0; byn_view_more(v, pos, 1); byn_utf16_next(&v, &pos)) n++;
    *len = n;
    if (n == 0) return NULL;
    uint16_t* out = to->resize(to, NULL, 0, n * (int64_t)sizeof(uint16_t));
    int64_t i = 0;
    for (int64_t pos = 0; byn_view_more(v, pos, 1);) out[i++] = byn_utf16_next(&v, &pos);
    return out;
}

/* ── Sorting ─────────────────────────────────────────────────────────────── */

/* Insertion sort on short runs, then in-place merges by rotation (SymMerge): stable, O(n log² n), no scratch memory. */

/* Swaps through memcpy, not a byte loop: Fil-C keeps a pointer's capability only when it is copied whole (HF-0003). */
static void byn_sort_reverse(uint8_t* p, int64_t i, int64_t j, int64_t size) {
    void* t[8]; /* pointer-typed so a copied pointer lands aligned */
    for (j--; i < j; i++, j--)
        for (int64_t k = 0; k < size; k += (int64_t)sizeof t) {
            size_t n = size - k < (int64_t)sizeof t ? (size_t)(size - k) : sizeof t;
            memcpy(t, p + i * size + k, n);
            memcpy(p + i * size + k, p + j * size + k, n);
            memcpy(p + j * size + k, t, n);
        }
}

/* Moves [m, j) in front of [i, m). */
static void byn_sort_rotate(uint8_t* p, int64_t i, int64_t m, int64_t j, int64_t size) {
    byn_sort_reverse(p, i, m, size);
    byn_sort_reverse(p, m, j, size);
    byn_sort_reverse(p, i, j, size);
}

/* Merges the sorted runs [lo, m) and [m, hi). */
static void byn_sort_merge(uint8_t* p, int64_t lo, int64_t m, int64_t hi, int64_t size, bool (*less)(const void*, const void*)) {
    if (m - lo == 1) {
        int64_t i = m, j = hi;
        while (i < j) {
            int64_t h = i + (j - i) / 2;
            if (less(p + h * size, p + lo * size)) i = h + 1;
            else j = h;
        }
        byn_sort_rotate(p, lo, lo + 1, i, size);
        return;
    }
    if (hi - m == 1) {
        int64_t i = lo, j = m;
        while (i < j) {
            int64_t h = i + (j - i) / 2;
            if (!less(p + m * size, p + h * size)) i = h + 1;
            else j = h;
        }
        byn_sort_rotate(p, i, m, m + 1, size);
        return;
    }
    int64_t mid = lo + (hi - lo) / 2, n = mid + m, start, r;
    if (m > mid) {
        start = n - hi;
        r = mid;
    } else {
        start = lo;
        r = m;
    }
    int64_t last = n - 1;
    while (start < r) {
        int64_t c = start + (r - start) / 2;
        if (!less(p + (last - c) * size, p + c * size)) start = c + 1;
        else r = c;
    }
    int64_t end = n - start;
    if (start < m && m < end) byn_sort_rotate(p, start, m, end, size);
    if (lo < start && start < mid) byn_sort_merge(p, lo, start, mid, size, less);
    if (mid < end && end < hi) byn_sort_merge(p, mid, end, hi, size, less);
}

void byn_sort(void* base, int64_t n, int64_t size, bool (*less)(const void* a, const void* b)) {
    enum { run = 20 };
    uint8_t* p = (uint8_t*)base;
    for (int64_t lo = 0; lo < n; lo += run) {
        int64_t hi = lo + run < n ? lo + run : n;
        for (int64_t i = lo + 1; i < hi; i++)
            for (int64_t j = i; j > lo && less(p + j * size, p + (j - 1) * size); j--) byn_sort_reverse(p, j - 1, j + 1, size);
    }
    for (int64_t w = run; w < n; w *= 2)
        for (int64_t lo = 0; lo + w < n; lo += 2 * w) byn_sort_merge(p, lo, lo + w, lo + 2 * w < n ? lo + 2 * w : n, size, less);
}

/* ── Allocators ──────────────────────────────────────────────────────────── */

#ifdef BYN_ALLOC_STATS
/* Plan 025 pass 2 counters, compiled in only with -DBYN_ALLOC_STATS. alloc_* count General's resize calls: calls, the
 * bytes asked for (new_size, summed) and the peak of the live bytes. Live bytes are the allocator's usable block sizes
 * (malloc_size, malloc_usable_size, _msize: at least the bytes asked for): a resize adds the new block's and subtracts
 * the old one's, byn_release subtracts the block it frees. arena_* count arena bump calls and their bytes (rounded to
 * 16). At exit one line is appended to the file named by $BYN_ALLOC_STATS_OUT, else written to stderr, with the fields
 * alloc_calls\talloc_bytes\talloc_peak_bytes\tarena_calls\tarena_bytes (no header line). */
#if defined(__APPLE__)
size_t malloc_size(const void* p); /* <malloc/malloc.h>, which does not build under this file's feature macros */
#define byn_stats_block_size(p) ((int64_t)malloc_size(p))
#elif defined(_WIN32)
#include <malloc.h>
#define byn_stats_block_size(p) ((int64_t)_msize(p))
#else
size_t malloc_usable_size(void* p); /* <malloc.h> (glibc, musl) */
#define byn_stats_block_size(p) ((int64_t)malloc_usable_size(p))
#endif
/* Process totals, added to by every worker with relaxed atomics (spec 027 P7); the peak by a compare-exchange. */
static int64_t byn_stats_alloc_calls, byn_stats_alloc_bytes, byn_stats_live, byn_stats_peak, byn_stats_arena_calls, byn_stats_arena_bytes;
static int64_t byn_stats_hooked;

static void byn_stats_live_add(int64_t d) {
    int64_t live = byn_atomic_add_relaxed(&byn_stats_live, d);
    int64_t peak = __atomic_load_n(&byn_stats_peak, __ATOMIC_RELAXED);
    while (live > peak && !__atomic_compare_exchange_n(&byn_stats_peak, &peak, live, true, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {}
}

static void byn_stats_write(void) {
    const char* path = getenv("BYN_ALLOC_STATS_OUT");
    FILE* f = path && *path ? fopen(path, "a") : NULL;
    fprintf(f ? f : stderr, "%lld\t%lld\t%lld\t%lld\t%lld\n", (long long)byn_stats_alloc_calls, (long long)byn_stats_alloc_bytes,
            (long long)byn_stats_peak, (long long)byn_stats_arena_calls, (long long)byn_stats_arena_bytes);
    if (f) fclose(f);
}

static void byn_stats_hook(void) {
    if (__atomic_load_n(&byn_stats_hooked, __ATOMIC_ACQUIRE) || byn_atomic_exchange(&byn_stats_hooked, 1)) return;
    atexit(byn_stats_write);
}
#endif

static void* byn_general_resize(byn_alloc* self, void* old, int64_t old_size, int64_t new_size) {
    (void)self;
    (void)old_size;
#ifdef BYN_ALLOC_STATS
    byn_stats_hook();
    byn_atomic_add_relaxed(&byn_stats_alloc_calls, 1);
    byn_atomic_add_relaxed(&byn_stats_alloc_bytes, new_size);
    if (old) byn_stats_live_add(-byn_stats_block_size(old));
#endif
    void* p = realloc(old, (size_t)new_size);
    if (!p) byn_panic("out of memory", NULL, 0);
#ifdef BYN_ALLOC_STATS
    byn_stats_live_add(byn_stats_block_size(p));
#endif
    return p;
}

byn_alloc byn_general = {byn_general_resize};
_Thread_local byn_alloc* byn_context = &byn_general;

void byn_release(byn_alloc* from, void* p) {
    if (from != &byn_general) return;
#ifdef BYN_ALLOC_STATS
    if (p) byn_atomic_add_relaxed(&byn_stats_live, -byn_stats_block_size(p));
#endif
    free(p);
}

/* The header in front of an `Owned<T>` payload: its allocator, and 16 bytes so the payload keeps the block's
 * alignment. */
typedef struct byn_owned_head {
    byn_alloc* from;
    int64_t size;
} byn_owned_head;

void* byn_owned_new(const void* v, int64_t size, byn_alloc* from) {
    if (size < 0 || size > INT64_MAX - (int64_t)sizeof(byn_owned_head)) byn_panic("out of memory", NULL, 0);
    byn_owned_head* h = from->resize(from, NULL, 0, (int64_t)sizeof *h + size);
    h->from = from;
    h->size = size;
    if (size > 0) memcpy(h + 1, v, (size_t)size);
    return h + 1;
}

void byn_owned_release(void* p) {
    if (!p) return;
#ifdef BYN_DEBUG
    /* The box's storage is gone: the ownership checker forgets it, or a later box at the same address would be a
     * second owner. */
    byn_own_release(p);
#endif
    byn_owned_head* h = (byn_owned_head*)p - 1;
    byn_alloc* from = h->from;
    h->from = NULL;
    byn_release(from, h);
}

/* ── Stored callbacks: the registry ───────────────────────────────────────── */

/* Fails to compile when the registry has more slots than keys can index. */
typedef char byn_cb_slots_fit_keys[(BYN_CB_CAP <= ((uint64_t)1 << BYN_CB_KEY_BITS)) ? 1 : -1];

typedef struct byn_cb_slot {
    uint64_t gen;
    byn_cb_state state;
    int64_t depth;
    const void* thread; /* the registering worker: rule 15, and rule 13's foreign-thread check */
    void* ptr;
    void (*drop)(void* ptr);
    byn_alloc* alloc;
    bool permanent;
    const char* file;
    int line;
} byn_cb_slot;

static byn_cb_slot byn_cb_slots[BYN_CB_CAP];
static bool byn_cb_closed;
/* Its address names the calling thread; it is never read. */
static _Thread_local int byn_cb_thread_anchor;
#define BYN_CB_THIS_THREAD ((const void*)&byn_cb_thread_anchor)

static uint64_t byn_cb_key_index(void* key) { return (uint64_t)(uintptr_t)key >> BYN_CB_KEY_BITS; }
static uint64_t byn_cb_key_gen(void* key) { return (uint64_t)(uintptr_t)key & BYN_CB_GEN_MAX; }
uint64_t byn_cb_index_of(void* key) { return byn_cb_key_index(key); }

static void* byn_cb_make_key(uint64_t index, uint64_t gen) {
    return (void*)(uintptr_t)((index << BYN_CB_KEY_BITS) | gen);
}

/* The slot a key names, or NULL for a key that cannot name one (out of range, or generation 0, which no slot has once
 * reserved). The slot may hold another generation: callers compare. */
static byn_cb_slot* byn_cb_slot_of(void* key) {
    uint64_t index = byn_cb_key_index(key);
    if (index >= BYN_CB_CAP || byn_cb_key_gen(key) == 0) return NULL;
    return &byn_cb_slots[index];
}

/* The generation the key's slot holds now (0 for a key that names no slot). */
uint64_t byn_cb_generation_of(void* key) {
    byn_cb_slot* s = byn_cb_slot_of(key);
    return s ? s->gen : 0;
}

/* A key names a current registration: its slot has the same generation. */
static byn_cb_slot* byn_cb_current(void* key) {
    byn_cb_slot* s = byn_cb_slot_of(key);
    return s && s->gen == byn_cb_key_gen(key) ? s : NULL;
}

/* Ends a slot's use: free, or retired once its generation has reached the maximum. */
static void byn_cb_finish(byn_cb_slot* s) {
    s->state = s->gen >= BYN_CB_GEN_MAX ? BYN_CB_RETIRED : BYN_CB_FREE;
    s->depth = 0;
    s->ptr = NULL;
    s->drop = NULL;
    s->alloc = NULL;
}

/* Drops the handler through its vtable, then frees it with the allocator that made it. */
static void byn_cb_drop_handler(byn_cb_slot* s) {
    void* p = s->ptr;
    void (*hook)(void* ptr) = s->drop;
    byn_alloc* alloc = s->alloc;
    s->ptr = NULL;
    if (hook) hook(p);
    byn_release(alloc, p);
}

void* byn_cb_reserve(byn_cb_handler h, const char* file, int line) {
    for (uint64_t i = 0; i < BYN_CB_CAP; i++) {
        byn_cb_slot* s = &byn_cb_slots[i];
        if (s->state != BYN_CB_FREE) continue;
        if (s->gen == 0) s->gen = 1;
        s->state = BYN_CB_LIVE;
        s->depth = 0;
        s->thread = BYN_CB_THIS_THREAD;
        s->ptr = h.ptr;
        s->drop = h.drop;
        s->alloc = h.alloc;
        s->permanent = h.permanent;
        s->file = file;
        s->line = line;
        return byn_cb_make_key(i, s->gen);
    }
    byn_panic("callback registry full", file, line);
}

void byn_cb_release(void* key) {
    byn_cb_slot* s = byn_cb_current(key);
    if (!s) return; /* rule 10: a stale key does nothing, in every build mode */
    s->gen++;
    if (s->state == BYN_CB_TOMBSTONE) { /* the handler was dropped when it became a tombstone */
        byn_cb_finish(s);
        return;
    }
    if (s->depth > 0) {
        s->state = BYN_CB_DRAINING; /* rule 14: the drop waits for the outermost return */
        return;
    }
    byn_cb_drop_handler(s);
    byn_cb_finish(s);
}

bool byn_cb_begin_close(void* key) {
    byn_cb_slot* s = byn_cb_current(key);
    if (!s || (s->state != BYN_CB_LIVE && s->state != BYN_CB_CLOSING)) return false;
    s->state = BYN_CB_CLOSING;
    return true;
}

bool byn_cb_tombstone(void* key) {
    byn_cb_slot* s = byn_cb_current(key);
    if (!s || s->state != BYN_CB_CLOSING) return false;
    if (s->depth > 0) { /* the call in progress is the one C makes: release at its return (rule 11) */
        s->gen++;
        s->state = BYN_CB_DRAINING;
        return true;
    }
    byn_cb_drop_handler(s);
    s->state = BYN_CB_TOMBSTONE;
    return true;
}

bool byn_cb_enter(void* key, bool ref_this, void** handler, const char* file, int line) {
    if (byn_cb_closed) return false; /* rule 13: registry closed */
    byn_cb_slot* s = byn_cb_slot_of(key);
    if (s && s->state == BYN_CB_TOMBSTONE && s->gen == byn_cb_key_gen(key)) {
        /* rule 13: C's one call. The key goes stale, and the slot is free for reuse. */
        s->gen++;
        byn_cb_finish(s);
        return false;
    }
    if (!s || s->gen != byn_cb_key_gen(key)) byn_panic("callback on a released registration", file, line);
    if (s->thread != BYN_CB_THIS_THREAD) byn_panic("callback on a foreign thread", file, line);
    if (ref_this && s->depth > 0) byn_panic("callback re-entered", file, line);
    s->depth++;
    *handler = s->ptr;
    return true;
}

void byn_cb_exit(void* key) {
    byn_cb_slot* s = byn_cb_slot_of(key);
    if (!s || s->depth <= 0) return;
    if (--s->depth == 0 && s->state == BYN_CB_DRAINING) {
        byn_cb_drop_handler(s);
        byn_cb_finish(s);
    }
}

void byn_cb_close_at_exit(void) {
    if (byn_cb_closed) return; /* once: a panic's resume calls it for each handler it runs */
    byn_cb_closed = true;
#ifdef BYN_DEBUG
    for (uint64_t i = 0; i < BYN_CB_CAP; i++) {
        byn_cb_slot* s = &byn_cb_slots[i];
        const char* where_file = s->file ? s->file : "?";
        if ((s->state == BYN_CB_LIVE || s->state == BYN_CB_CLOSING) && !s->permanent)
            fprintf(stderr, "callback leak: reserved at %s:%d\n", where_file, s->line);
        else if (s->state == BYN_CB_TOMBSTONE)
            fprintf(stderr, "callback tombstone: reserved at %s:%d\n", where_file, s->line);
    }
#endif
}

byn_cb_state byn_cb_state_of(void* key) {
    byn_cb_slot* s = byn_cb_slot_of(key);
    return s ? s->state : BYN_CB_FREE;
}

int64_t byn_cb_depth_of(void* key) {
    byn_cb_slot* s = byn_cb_slot_of(key);
    return s ? s->depth : 0;
}

typedef struct byn_chunk {
    struct byn_chunk* next;
    int64_t size;
    int64_t used;
    _Alignas(16) uint8_t data[];
} byn_chunk;

struct byn_arena {
    byn_alloc base; /* first, so a byn_arena* is a byn_alloc* */
    byn_chunk* chunks;
};

static void* byn_arena_take(byn_arena* a, int64_t n) {
    /* Checked before rounding: n near INT64_MAX would round to a negative size and pass the room check. */
    if (n < 0 || n > INT64_MAX - 15 - (int64_t)sizeof(byn_chunk)) byn_panic("arena allocation is too large", NULL, 0);
    n = (n + 15) & ~(int64_t)15;
#ifdef BYN_ALLOC_STATS
    byn_stats_hook();
    byn_atomic_add_relaxed(&byn_stats_arena_calls, 1);
    byn_atomic_add_relaxed(&byn_stats_arena_bytes, n);
#endif
    byn_chunk* c = a->chunks;
    if (!c || n > c->size - c->used) {
        int64_t size = n > 4096 ? n : 4096;
        if (c && c->size <= (INT64_MAX - (int64_t)sizeof(byn_chunk)) / 2 && c->size * 2 > size) size = c->size * 2;
        c = (byn_chunk*)malloc(sizeof(byn_chunk) + (size_t)size);
        if (!c) byn_panic("out of memory", NULL, 0);
        c->next = a->chunks;
        c->size = size;
        c->used = 0;
        a->chunks = c;
    }
    void* p = c->data + c->used;
    c->used += n;
    return p;
}

static void* byn_arena_resize(byn_alloc* self, void* old, int64_t old_size, int64_t new_size) {
    void* p = byn_arena_take((byn_arena*)self, new_size);
    if (old && old_size > 0) memcpy(p, old, (size_t)(old_size < new_size ? old_size : new_size));
    return p;
}

byn_arena* byn_arena_new(void) {
    byn_arena* a = (byn_arena*)malloc(sizeof *a);
    if (!a) byn_panic("out of memory", NULL, 0);
    a->base.resize = byn_arena_resize;
    a->chunks = NULL;
    return a;
}

void byn_arena_reset(byn_arena* a) {
    byn_chunk* c = a->chunks;
    while (c) {
        byn_chunk* next = c->next;
#ifdef BYN_DEBUG
        byn_own_forget(c->data, c->data + c->size);
#endif
        free(c);
        c = next;
    }
    a->chunks = NULL;
}

void byn_arena_free(byn_arena* a) {
    byn_arena_reset(a);
    free(a);
}

byn_alloc* byn_arena_alloc(byn_arena* a) { return &a->base; }

void* byn_copy_bytes(const void* p, int64_t n, byn_alloc* to) {
    if (n == 0) return NULL;
    void* q = to->resize(to, NULL, 0, n);
    memcpy(q, p, (size_t)n);
    return q;
}

byn_str byn_str_copy(byn_str s, byn_alloc* to) {
    return (byn_str){(const uint8_t*)byn_copy_bytes(s.ptr, s.len, to), s.len};
}

byn_str byn_int_string(int64_t v, int32_t bits, bool is_signed, byn_builtin_Radix radix, byn_alloc* to) {
    static const uint8_t bases[] = {2, 8, 10, 16};
    uint64_t base = bases[radix];
    bool negative = radix == 2 && is_signed && v < 0;
    uint64_t u = negative ? 0 - (uint64_t)v : (uint64_t)v;
    if (bits < 64) u &= (UINT64_C(1) << bits) - 1;
    uint8_t buf[65];
    int n = 65;
    do {
        buf[--n] = (uint8_t)"0123456789abcdef"[u % base];
        u /= base;
    } while (u != 0);
    if (negative) buf[--n] = '-';
    return byn_str_copy((byn_str){buf + n, 65 - n}, to);
}

int64_t byn_int_parse_at(byn_str s, int32_t bits, bool is_signed, byn_builtin_Radix radix, int64_t* out) {
    static const uint8_t bases[] = {2, 8, 10, 16};
    uint64_t base = bases[radix];
    bool decimal = radix == 2;
    int64_t i = 0;
    bool negative = decimal && is_signed && s.len > 0 && s.ptr[0] == '-';
    if (negative) i = 1;
    if (i >= s.len) return i;
    /* Decimal: the magnitude's limit; the others: every bit of the type. */
    uint64_t max = bits < 64 ? (UINT64_C(1) << bits) - 1 : UINT64_MAX;
    if (decimal && is_signed) max = negative ? (UINT64_C(1) << (bits - 1)) : (UINT64_C(1) << (bits - 1)) - 1;
    uint64_t u = 0;
    bool overflow = false;
    for (; i < s.len; i++) {
        uint8_t c = s.ptr[i];
        uint64_t d = c >= '0' && c <= '9' ? (uint64_t)(c - '0') : c >= 'a' && c <= 'f' ? (uint64_t)(c - 'a' + 10)
            : c >= 'A' && c <= 'F' ? (uint64_t)(c - 'A' + 10) : 99;
        if (d >= base) return i;
        /* A bad digit after the overflow is still reported first. */
        if (overflow || u > (max - d) / base) overflow = true;
        else u = u * base + d;
    }
    if (overflow) return -2;
    if (negative) *out = (int64_t)(0 - u);
    else if (is_signed && bits < 64 && (u >> (bits - 1)) != 0) *out = (int64_t)(u | ~((UINT64_C(1) << bits) - 1));
    else *out = (int64_t)u;
    return -1;
}

bool byn_int_parse(byn_str s, int32_t bits, bool is_signed, byn_builtin_Radix radix, int64_t* out) {
    return byn_int_parse_at(s, bits, is_signed, radix, out) == -1;
}

/* The "C" locale, created once, so a float's `.` never depends on the process locale. */
#ifdef _WIN32
static _locale_t byn_c_locale(void) {
    static _locale_t volatile c;
    _locale_t got = c;
    if (got) return got;
    got = _create_locale(LC_ALL, "C");
    if (!got) byn_panic("out of memory", NULL, 0);
    /* Two workers may race here (spec 027 P7): the first store wins and the loser frees its copy. */
    _locale_t had = InterlockedCompareExchangePointer((void* volatile*)&c, got, NULL);
    if (had) {
        _free_locale(got);
        return had;
    }
    return got;
}
#else
static locale_t byn_c_locale(void) {
    static locale_t c;
    locale_t got = __atomic_load_n(&c, __ATOMIC_ACQUIRE);
    if (got) return got;
    got = newlocale(LC_ALL_MASK, "C", (locale_t)0);
    if (!got) byn_panic("out of memory", NULL, 0);
    /* Two workers may race here (spec 027 P7): the first store wins and the loser frees its copy. */
    locale_t had = NULL;
    if (!__atomic_compare_exchange_n(&c, &had, got, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
        freelocale(got);
        return had;
    }
    return got;
}
#endif

/* s is the whole of `-`? digits (`.` digits)? ([eE] [+-]? digits)?. */
static bool byn_float_form(byn_str s) {
    int64_t i = s.len > 0 && s.ptr[0] == '-' ? 1 : 0, from = i;
    while (i < s.len && s.ptr[i] >= '0' && s.ptr[i] <= '9') i++;
    if (i == from) return false;
    if (i < s.len && s.ptr[i] == '.') {
        from = ++i;
        while (i < s.len && s.ptr[i] >= '0' && s.ptr[i] <= '9') i++;
        if (i == from) return false;
    }
    if (i < s.len && (s.ptr[i] | 0x20) == 'e') {
        i++;
        if (i < s.len && (s.ptr[i] == '+' || s.ptr[i] == '-')) i++;
        from = i;
        while (i < s.len && s.ptr[i] >= '0' && s.ptr[i] <= '9') i++;
        if (i == from) return false;
    }
    return i == s.len;
}

bool byn_float_parse(byn_str s, bool single, double* out) {
    if (!byn_float_form(s)) return false;
    /* strtod needs a terminated copy. */
    char small[64];
    char* buf = s.len < (int64_t)sizeof small ? small : (char*)malloc((size_t)s.len + 1);
    if (!buf) byn_panic("out of memory", NULL, 0);
    memcpy(buf, s.ptr, (size_t)s.len);
    buf[s.len] = '\0';
    char* end;
#ifdef _WIN32
    double v = single ? (double)_strtof_l(buf, &end, byn_c_locale()) : _strtod_l(buf, &end, byn_c_locale());
#else
    double v = single ? (double)strtof_l(buf, &end, byn_c_locale()) : strtod_l(buf, &end, byn_c_locale());
#endif
    bool whole = end == buf + s.len;
    if (buf != small) free(buf);
    if (!whole) return false;
    *out = v;
    return true;
}

int64_t byn_hex_decode(byn_str s, uint8_t** out, byn_alloc* to) {
    for (int64_t i = 0; i < s.len; i++) {
        uint8_t c = s.ptr[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return i;
    }
    /* An odd count lacks the last byte's second digit, which would be at the end. */
    if (s.len % 2 != 0) return s.len;
    uint8_t* p = s.len == 0 ? NULL : to->resize(to, NULL, 0, s.len / 2);
    for (int64_t i = 0; i < s.len / 2; i++) {
        uint8_t h = s.ptr[2 * i], l = s.ptr[2 * i + 1];
        int hi = h <= '9' ? h - '0' : (h | 0x20) - 'a' + 10;
        int lo = l <= '9' ? l - '0' : (l | 0x20) - 'a' + 10;
        p[i] = (uint8_t)(hi << 4 | lo);
    }
    *out = p;
    return -1;
}

byn_str byn_hex_encode(const uint8_t* p, int64_t n, byn_alloc* to) {
    if (n == 0) return (byn_str){NULL, 0};
    uint8_t* out = to->resize(to, NULL, 0, n * 2);
    for (int64_t i = 0; i < n; i++) {
        out[2 * i] = (uint8_t)"0123456789abcdef"[p[i] >> 4];
        out[2 * i + 1] = (uint8_t)"0123456789abcdef"[p[i] & 0xf];
    }
    return (byn_str){out, n * 2};
}

/* ── Path ────────────────────────────────────────────────────────────────── */

/* .NET's `System.IO.Path` algorithms (`Path.cs`, `PathInternal.cs` and their Windows and Unix halves), over UTF-8 bytes
 * instead of UTF-16 units; every separator, `.`, `:` and drive letter is ASCII, so the indexes agree. `relative` compares
 * text, so it decodes the full paths to UTF-16 units and compares those as .NET does. */

#ifdef _WIN32
#define BYN_PATH_SEP '\\'
static bool byn_path_sep(uint8_t c) { return c == '\\' || c == '/'; }
#else
#define BYN_PATH_SEP '/'
static bool byn_path_sep(uint8_t c) { return c == '/'; }
#endif

/* .NET's casing differs by OS (Windows .NET maps fewer code points than macOS .NET), so each OS has its own block; Linux compares
 * ordinally and uses none, so it takes the #else one. */
#if defined(_WIN32)
/* BEGIN path case tables (Windows): generated by StdPathTests.CaseTablesMatchDotNet from .NET's own casing; `BAYAN_UPDATE=1` rewrites them. */
/* `char.ToUpperInvariant` on a UTF-16 unit: {first, last, step, delta} runs. */
static const int32_t byn_path_upper_invariant[][4] = {
    {0x0061, 0x007A, 1, -32}, {0x00B5, 0x00B5, 1, 743}, {0x00E0, 0x00F6, 1, -32}, {0x00F8, 0x00FE, 1, -32},
    {0x00FF, 0x00FF, 1, 121}, {0x0101, 0x012F, 2, -1}, {0x0133, 0x0137, 2, -1}, {0x013A, 0x0148, 2, -1},
    {0x014B, 0x0177, 2, -1}, {0x017A, 0x017E, 2, -1}, {0x017F, 0x017F, 1, -300}, {0x0180, 0x0180, 1, 195},
    {0x0183, 0x0185, 2, -1}, {0x0188, 0x0188, 1, -1}, {0x018C, 0x018C, 1, -1}, {0x0192, 0x0192, 1, -1},
    {0x0195, 0x0195, 1, 97}, {0x0199, 0x0199, 1, -1}, {0x019A, 0x019A, 1, 163}, {0x019E, 0x019E, 1, 130},
    {0x01A1, 0x01A5, 2, -1}, {0x01A8, 0x01A8, 1, -1}, {0x01AD, 0x01AD, 1, -1}, {0x01B0, 0x01B0, 1, -1},
    {0x01B4, 0x01B6, 2, -1}, {0x01B9, 0x01B9, 1, -1}, {0x01BD, 0x01BD, 1, -1}, {0x01BF, 0x01BF, 1, 56},
    {0x01C5, 0x01C5, 1, -1}, {0x01C6, 0x01C6, 1, -2}, {0x01C8, 0x01C8, 1, -1}, {0x01C9, 0x01C9, 1, -2},
    {0x01CB, 0x01CB, 1, -1}, {0x01CC, 0x01CC, 1, -2}, {0x01CE, 0x01DC, 2, -1}, {0x01DD, 0x01DD, 1, -79},
    {0x01DF, 0x01EF, 2, -1}, {0x01F2, 0x01F2, 1, -1}, {0x01F3, 0x01F3, 1, -2}, {0x01F5, 0x01F5, 1, -1},
    {0x01F9, 0x021F, 2, -1}, {0x0223, 0x0233, 2, -1}, {0x023C, 0x023C, 1, -1}, {0x023F, 0x0240, 1, 10815},
    {0x0242, 0x0242, 1, -1}, {0x0247, 0x024F, 2, -1}, {0x0250, 0x0250, 1, 10783}, {0x0251, 0x0251, 1, 10780},
    {0x0252, 0x0252, 1, 10782}, {0x0253, 0x0253, 1, -210}, {0x0254, 0x0254, 1, -206}, {0x0256, 0x0257, 1, -205},
    {0x0259, 0x0259, 1, -202}, {0x025B, 0x025B, 1, -203}, {0x025C, 0x025C, 1, 42319}, {0x0260, 0x0260, 1, -205},
    {0x0261, 0x0261, 1, 42315}, {0x0263, 0x0263, 1, -207}, {0x0265, 0x0265, 1, 42280}, {0x0266, 0x0266, 1, 42308},
    {0x0268, 0x0268, 1, -209}, {0x0269, 0x0269, 1, -211}, {0x026A, 0x026A, 1, 42308}, {0x026B, 0x026B, 1, 10743},
    {0x026C, 0x026C, 1, 42305}, {0x026F, 0x026F, 1, -211}, {0x0271, 0x0271, 1, 10749}, {0x0272, 0x0272, 1, -213},
    {0x0275, 0x0275, 1, -214}, {0x027D, 0x027D, 1, 10727}, {0x0280, 0x0280, 1, -218}, {0x0282, 0x0282, 1, 42307},
    {0x0283, 0x0283, 1, -218}, {0x0287, 0x0287, 1, 42282}, {0x0288, 0x0288, 1, -218}, {0x0289, 0x0289, 1, -69},
    {0x028A, 0x028B, 1, -217}, {0x028C, 0x028C, 1, -71}, {0x0292, 0x0292, 1, -219}, {0x029D, 0x029D, 1, 42261},
    {0x029E, 0x029E, 1, 42258}, {0x0345, 0x0345, 1, 84}, {0x0371, 0x0373, 2, -1}, {0x0377, 0x0377, 1, -1},
    {0x037B, 0x037D, 1, 130}, {0x03AC, 0x03AC, 1, -38}, {0x03AD, 0x03AF, 1, -37}, {0x03B1, 0x03C1, 1, -32},
    {0x03C2, 0x03C2, 1, -31}, {0x03C3, 0x03CB, 1, -32}, {0x03CC, 0x03CC, 1, -64}, {0x03CD, 0x03CE, 1, -63},
    {0x03D0, 0x03D0, 1, -62}, {0x03D1, 0x03D1, 1, -57}, {0x03D5, 0x03D5, 1, -47}, {0x03D6, 0x03D6, 1, -54},
    {0x03D7, 0x03D7, 1, -8}, {0x03D9, 0x03EF, 2, -1}, {0x03F0, 0x03F0, 1, -86}, {0x03F1, 0x03F1, 1, -80},
    {0x03F2, 0x03F2, 1, 7}, {0x03F3, 0x03F3, 1, -116}, {0x03F5, 0x03F5, 1, -96}, {0x03F8, 0x03F8, 1, -1},
    {0x03FB, 0x03FB, 1, -1}, {0x0430, 0x044F, 1, -32}, {0x0450, 0x045F, 1, -80}, {0x0461, 0x0481, 2, -1},
    {0x048B, 0x04BF, 2, -1}, {0x04C2, 0x04CE, 2, -1}, {0x04CF, 0x04CF, 1, -15}, {0x04D1, 0x052F, 2, -1},
    {0x0561, 0x0586, 1, -48}, {0x10D0, 0x10FA, 1, 3008}, {0x10FD, 0x10FF, 1, 3008}, {0x13F8, 0x13FD, 1, -8},
    {0x1C80, 0x1C80, 1, -6254}, {0x1C81, 0x1C81, 1, -6253}, {0x1C82, 0x1C82, 1, -6244}, {0x1C83, 0x1C84, 1, -6242},
    {0x1C85, 0x1C85, 1, -6243}, {0x1C86, 0x1C86, 1, -6236}, {0x1C87, 0x1C87, 1, -6181}, {0x1C88, 0x1C88, 1, 35266},
    {0x1D79, 0x1D79, 1, 35332}, {0x1D7D, 0x1D7D, 1, 3814}, {0x1D8E, 0x1D8E, 1, 35384}, {0x1E01, 0x1E95, 2, -1},
    {0x1E9B, 0x1E9B, 1, -59}, {0x1EA1, 0x1EFF, 2, -1}, {0x1F00, 0x1F07, 1, 8}, {0x1F10, 0x1F15, 1, 8},
    {0x1F20, 0x1F27, 1, 8}, {0x1F30, 0x1F37, 1, 8}, {0x1F40, 0x1F45, 1, 8}, {0x1F51, 0x1F57, 2, 8},
    {0x1F60, 0x1F67, 1, 8}, {0x1F70, 0x1F71, 1, 74}, {0x1F72, 0x1F75, 1, 86}, {0x1F76, 0x1F77, 1, 100},
    {0x1F78, 0x1F79, 1, 128}, {0x1F7A, 0x1F7B, 1, 112}, {0x1F7C, 0x1F7D, 1, 126}, {0x1F80, 0x1F87, 1, 8},
    {0x1F90, 0x1F97, 1, 8}, {0x1FA0, 0x1FA7, 1, 8}, {0x1FB0, 0x1FB1, 1, 8}, {0x1FB3, 0x1FB3, 1, 9},
    {0x1FBE, 0x1FBE, 1, -7205}, {0x1FC3, 0x1FC3, 1, 9}, {0x1FD0, 0x1FD1, 1, 8}, {0x1FE0, 0x1FE1, 1, 8},
    {0x1FE5, 0x1FE5, 1, 7}, {0x1FF3, 0x1FF3, 1, 9}, {0x214E, 0x214E, 1, -28}, {0x2170, 0x217F, 1, -16},
    {0x2184, 0x2184, 1, -1}, {0x24D0, 0x24E9, 1, -26}, {0x2C30, 0x2C5F, 1, -48}, {0x2C61, 0x2C61, 1, -1},
    {0x2C65, 0x2C65, 1, -10795}, {0x2C66, 0x2C66, 1, -10792}, {0x2C68, 0x2C6C, 2, -1}, {0x2C73, 0x2C73, 1, -1},
    {0x2C76, 0x2C76, 1, -1}, {0x2C81, 0x2CE3, 2, -1}, {0x2CEC, 0x2CEE, 2, -1}, {0x2CF3, 0x2CF3, 1, -1},
    {0x2D00, 0x2D25, 1, -7264}, {0x2D27, 0x2D27, 1, -7264}, {0x2D2D, 0x2D2D, 1, -7264}, {0xA641, 0xA66D, 2, -1},
    {0xA681, 0xA69B, 2, -1}, {0xA723, 0xA72F, 2, -1}, {0xA733, 0xA76F, 2, -1}, {0xA77A, 0xA77C, 2, -1},
    {0xA77F, 0xA787, 2, -1}, {0xA78C, 0xA78C, 1, -1}, {0xA791, 0xA793, 2, -1}, {0xA794, 0xA794, 1, 48},
    {0xA797, 0xA7A9, 2, -1}, {0xA7B5, 0xA7C3, 2, -1}, {0xA7C8, 0xA7CA, 2, -1}, {0xA7D1, 0xA7D1, 1, -1},
    {0xA7D7, 0xA7D9, 2, -1}, {0xA7F6, 0xA7F6, 1, -1}, {0xAB53, 0xAB53, 1, -928}, {0xAB70, 0xABBF, 1, -38864},
    {0xFF41, 0xFF5A, 1, -32}
};
/* `OrdinalCasing.ToUpper` (`OrdinalIgnoreCase` on a unit) where it differs from `char.ToUpperInvariant`: {unit, upper}. */
static const int32_t byn_path_upper_ordinal[][2] = {
    {0x017F, 0x017F}
};
/* `CharUnicodeInfo.ToUpper` (`OrdinalIgnoreCase` on a surrogate pair's scalar): {first, last, step, delta} runs. */
static const int32_t byn_path_upper_scalar[][4] = {
    {0x10428, 0x1044F, 1, -40}, {0x104D8, 0x104FB, 1, -40}, {0x10597, 0x105A1, 1, -39}, {0x105A3, 0x105B1, 1, -39},
    {0x105B3, 0x105B9, 1, -39}, {0x105BB, 0x105BC, 1, -39}, {0x10CC0, 0x10CF2, 1, -64}, {0x10D70, 0x10D85, 1, -32},
    {0x118C0, 0x118DF, 1, -32}, {0x16E60, 0x16E7F, 1, -32}, {0x1E922, 0x1E943, 1, -34}
};
/* END path case tables (Windows) */
#else
/* BEGIN path case tables (macOS): generated by StdPathTests.CaseTablesMatchDotNet from .NET's own casing; `BAYAN_UPDATE=1` rewrites them. */
/* `char.ToUpperInvariant` on a UTF-16 unit: {first, last, step, delta} runs. */
static const int32_t byn_path_upper_invariant[][4] = {
    {0x0061, 0x007A, 1, -32}, {0x00B5, 0x00B5, 1, 743}, {0x00E0, 0x00F6, 1, -32}, {0x00F8, 0x00FE, 1, -32},
    {0x00FF, 0x00FF, 1, 121}, {0x0101, 0x012F, 2, -1}, {0x0133, 0x0137, 2, -1}, {0x013A, 0x0148, 2, -1},
    {0x014B, 0x0177, 2, -1}, {0x017A, 0x017E, 2, -1}, {0x017F, 0x017F, 1, -300}, {0x0180, 0x0180, 1, 195},
    {0x0183, 0x0185, 2, -1}, {0x0188, 0x0188, 1, -1}, {0x018C, 0x018C, 1, -1}, {0x0192, 0x0192, 1, -1},
    {0x0195, 0x0195, 1, 97}, {0x0199, 0x0199, 1, -1}, {0x019A, 0x019A, 1, 163}, {0x019B, 0x019B, 1, 42561},
    {0x019E, 0x019E, 1, 130}, {0x01A1, 0x01A5, 2, -1}, {0x01A8, 0x01A8, 1, -1}, {0x01AD, 0x01AD, 1, -1},
    {0x01B0, 0x01B0, 1, -1}, {0x01B4, 0x01B6, 2, -1}, {0x01B9, 0x01B9, 1, -1}, {0x01BD, 0x01BD, 1, -1},
    {0x01BF, 0x01BF, 1, 56}, {0x01C5, 0x01C5, 1, -1}, {0x01C6, 0x01C6, 1, -2}, {0x01C8, 0x01C8, 1, -1},
    {0x01C9, 0x01C9, 1, -2}, {0x01CB, 0x01CB, 1, -1}, {0x01CC, 0x01CC, 1, -2}, {0x01CE, 0x01DC, 2, -1},
    {0x01DD, 0x01DD, 1, -79}, {0x01DF, 0x01EF, 2, -1}, {0x01F2, 0x01F2, 1, -1}, {0x01F3, 0x01F3, 1, -2},
    {0x01F5, 0x01F5, 1, -1}, {0x01F9, 0x021F, 2, -1}, {0x0223, 0x0233, 2, -1}, {0x023C, 0x023C, 1, -1},
    {0x023F, 0x0240, 1, 10815}, {0x0242, 0x0242, 1, -1}, {0x0247, 0x024F, 2, -1}, {0x0250, 0x0250, 1, 10783},
    {0x0251, 0x0251, 1, 10780}, {0x0252, 0x0252, 1, 10782}, {0x0253, 0x0253, 1, -210}, {0x0254, 0x0254, 1, -206},
    {0x0256, 0x0257, 1, -205}, {0x0259, 0x0259, 1, -202}, {0x025B, 0x025B, 1, -203}, {0x025C, 0x025C, 1, 42319},
    {0x0260, 0x0260, 1, -205}, {0x0261, 0x0261, 1, 42315}, {0x0263, 0x0263, 1, -207}, {0x0264, 0x0264, 1, 42343},
    {0x0265, 0x0265, 1, 42280}, {0x0266, 0x0266, 1, 42308}, {0x0268, 0x0268, 1, -209}, {0x0269, 0x0269, 1, -211},
    {0x026A, 0x026A, 1, 42308}, {0x026B, 0x026B, 1, 10743}, {0x026C, 0x026C, 1, 42305}, {0x026F, 0x026F, 1, -211},
    {0x0271, 0x0271, 1, 10749}, {0x0272, 0x0272, 1, -213}, {0x0275, 0x0275, 1, -214}, {0x027D, 0x027D, 1, 10727},
    {0x0280, 0x0280, 1, -218}, {0x0282, 0x0282, 1, 42307}, {0x0283, 0x0283, 1, -218}, {0x0287, 0x0287, 1, 42282},
    {0x0288, 0x0288, 1, -218}, {0x0289, 0x0289, 1, -69}, {0x028A, 0x028B, 1, -217}, {0x028C, 0x028C, 1, -71},
    {0x0292, 0x0292, 1, -219}, {0x029D, 0x029D, 1, 42261}, {0x029E, 0x029E, 1, 42258}, {0x0345, 0x0345, 1, 84},
    {0x0371, 0x0373, 2, -1}, {0x0377, 0x0377, 1, -1}, {0x037B, 0x037D, 1, 130}, {0x03AC, 0x03AC, 1, -38},
    {0x03AD, 0x03AF, 1, -37}, {0x03B1, 0x03C1, 1, -32}, {0x03C2, 0x03C2, 1, -31}, {0x03C3, 0x03CB, 1, -32},
    {0x03CC, 0x03CC, 1, -64}, {0x03CD, 0x03CE, 1, -63}, {0x03D0, 0x03D0, 1, -62}, {0x03D1, 0x03D1, 1, -57},
    {0x03D5, 0x03D5, 1, -47}, {0x03D6, 0x03D6, 1, -54}, {0x03D7, 0x03D7, 1, -8}, {0x03D9, 0x03EF, 2, -1},
    {0x03F0, 0x03F0, 1, -86}, {0x03F1, 0x03F1, 1, -80}, {0x03F2, 0x03F2, 1, 7}, {0x03F3, 0x03F3, 1, -116},
    {0x03F5, 0x03F5, 1, -96}, {0x03F8, 0x03F8, 1, -1}, {0x03FB, 0x03FB, 1, -1}, {0x0430, 0x044F, 1, -32},
    {0x0450, 0x045F, 1, -80}, {0x0461, 0x0481, 2, -1}, {0x048B, 0x04BF, 2, -1}, {0x04C2, 0x04CE, 2, -1},
    {0x04CF, 0x04CF, 1, -15}, {0x04D1, 0x052F, 2, -1}, {0x0561, 0x0586, 1, -48}, {0x10D0, 0x10FA, 1, 3008},
    {0x10FD, 0x10FF, 1, 3008}, {0x13F8, 0x13FD, 1, -8}, {0x1C80, 0x1C80, 1, -6254}, {0x1C81, 0x1C81, 1, -6253},
    {0x1C82, 0x1C82, 1, -6244}, {0x1C83, 0x1C84, 1, -6242}, {0x1C85, 0x1C85, 1, -6243}, {0x1C86, 0x1C86, 1, -6236},
    {0x1C87, 0x1C87, 1, -6181}, {0x1C88, 0x1C88, 1, 35266}, {0x1C8A, 0x1C8A, 1, -1}, {0x1D79, 0x1D79, 1, 35332},
    {0x1D7D, 0x1D7D, 1, 3814}, {0x1D8E, 0x1D8E, 1, 35384}, {0x1E01, 0x1E95, 2, -1}, {0x1E9B, 0x1E9B, 1, -59},
    {0x1EA1, 0x1EFF, 2, -1}, {0x1F00, 0x1F07, 1, 8}, {0x1F10, 0x1F15, 1, 8}, {0x1F20, 0x1F27, 1, 8},
    {0x1F30, 0x1F37, 1, 8}, {0x1F40, 0x1F45, 1, 8}, {0x1F51, 0x1F57, 2, 8}, {0x1F60, 0x1F67, 1, 8},
    {0x1F70, 0x1F71, 1, 74}, {0x1F72, 0x1F75, 1, 86}, {0x1F76, 0x1F77, 1, 100}, {0x1F78, 0x1F79, 1, 128},
    {0x1F7A, 0x1F7B, 1, 112}, {0x1F7C, 0x1F7D, 1, 126}, {0x1F80, 0x1F87, 1, 8}, {0x1F90, 0x1F97, 1, 8},
    {0x1FA0, 0x1FA7, 1, 8}, {0x1FB0, 0x1FB1, 1, 8}, {0x1FB3, 0x1FB3, 1, 9}, {0x1FBE, 0x1FBE, 1, -7205},
    {0x1FC3, 0x1FC3, 1, 9}, {0x1FD0, 0x1FD1, 1, 8}, {0x1FE0, 0x1FE1, 1, 8}, {0x1FE5, 0x1FE5, 1, 7},
    {0x1FF3, 0x1FF3, 1, 9}, {0x214E, 0x214E, 1, -28}, {0x2170, 0x217F, 1, -16}, {0x2184, 0x2184, 1, -1},
    {0x24D0, 0x24E9, 1, -26}, {0x2C30, 0x2C5F, 1, -48}, {0x2C61, 0x2C61, 1, -1}, {0x2C65, 0x2C65, 1, -10795},
    {0x2C66, 0x2C66, 1, -10792}, {0x2C68, 0x2C6C, 2, -1}, {0x2C73, 0x2C73, 1, -1}, {0x2C76, 0x2C76, 1, -1},
    {0x2C81, 0x2CE3, 2, -1}, {0x2CEC, 0x2CEE, 2, -1}, {0x2CF3, 0x2CF3, 1, -1}, {0x2D00, 0x2D25, 1, -7264},
    {0x2D27, 0x2D27, 1, -7264}, {0x2D2D, 0x2D2D, 1, -7264}, {0xA641, 0xA66D, 2, -1}, {0xA681, 0xA69B, 2, -1},
    {0xA723, 0xA72F, 2, -1}, {0xA733, 0xA76F, 2, -1}, {0xA77A, 0xA77C, 2, -1}, {0xA77F, 0xA787, 2, -1},
    {0xA78C, 0xA78C, 1, -1}, {0xA791, 0xA793, 2, -1}, {0xA794, 0xA794, 1, 48}, {0xA797, 0xA7A9, 2, -1},
    {0xA7B5, 0xA7C3, 2, -1}, {0xA7C8, 0xA7CA, 2, -1}, {0xA7CD, 0xA7DB, 2, -1}, {0xA7F6, 0xA7F6, 1, -1},
    {0xAB53, 0xAB53, 1, -928}, {0xAB70, 0xABBF, 1, -38864}, {0xFF41, 0xFF5A, 1, -32}
};
/* `OrdinalCasing.ToUpper` (`OrdinalIgnoreCase` on a unit) where it differs from `char.ToUpperInvariant`: {unit, upper}. */
static const int32_t byn_path_upper_ordinal[][2] = {
    {0x017F, 0x017F}
};
/* `CharUnicodeInfo.ToUpper` (`OrdinalIgnoreCase` on a surrogate pair's scalar): {first, last, step, delta} runs. */
static const int32_t byn_path_upper_scalar[][4] = {
    {0x10428, 0x1044F, 1, -40}, {0x104D8, 0x104FB, 1, -40}, {0x10597, 0x105A1, 1, -39}, {0x105A3, 0x105B1, 1, -39},
    {0x105B3, 0x105B9, 1, -39}, {0x105BB, 0x105BC, 1, -39}, {0x10CC0, 0x10CF2, 1, -64}, {0x10D70, 0x10D85, 1, -32},
    {0x118C0, 0x118DF, 1, -32}, {0x16E60, 0x16E7F, 1, -32}, {0x1E922, 0x1E943, 1, -34}
};
/* END path case tables (macOS) */
#endif

/* A `{first, last, step, delta}` run table: `c + delta` when `c` is in a run, else `c`. */
static uint32_t byn_path_runs(const int32_t (*t)[4], size_t n, uint32_t c) {
    size_t lo = 0, hi = n;
    while (lo < hi) {
        size_t mid = (lo + hi) / 2;
        if ((int64_t)t[mid][0] <= (int64_t)c) lo = mid + 1;
        else hi = mid;
    }
    if (lo == 0) return c;
    const int32_t* r = t[lo - 1];
    return (int64_t)c <= r[1] && (c - (uint32_t)r[0]) % (uint32_t)r[2] == 0 ? (uint32_t)((int64_t)c + r[3]) : c;
}

/* `char.ToUpperInvariant`, which `PathInternal.EqualStartingCharacterCount` applies to each UTF-16 unit. */
static uint16_t byn_path_upper(uint16_t c) {
    return (uint16_t)byn_path_runs(byn_path_upper_invariant, sizeof byn_path_upper_invariant / sizeof byn_path_upper_invariant[0], c);
}

/* `OrdinalCasing.ToUpper`, which `OrdinalIgnoreCase` applies to a unit outside a surrogate pair. */
static uint16_t byn_path_upper_ordinal_unit(uint16_t c) {
    for (size_t i = 0; i < sizeof byn_path_upper_ordinal / sizeof byn_path_upper_ordinal[0]; i++)
        if (byn_path_upper_ordinal[i][0] == c) return (uint16_t)byn_path_upper_ordinal[i][1];
    return byn_path_upper(c);
}

/* `CharUnicodeInfo.ToUpper`, which `OrdinalIgnoreCase` applies to the scalar of a surrogate pair. */
static uint32_t byn_path_upper_scalar_of(uint32_t c) {
    return byn_path_runs(byn_path_upper_scalar, sizeof byn_path_upper_scalar / sizeof byn_path_upper_scalar[0], c);
}

/* `PathInternal.IsCaseSensitive` is false on Windows and Apple platforms (measured on macOS). */
#if defined(_WIN32) || defined(__APPLE__)
#define BYN_PATH_IGNORE_CASE 1
#else
#define BYN_PATH_IGNORE_CASE 0
#endif

#ifdef _WIN32
static bool byn_path_drive(uint8_t c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }

/* `PathInternal.IsExtended`: `\\?\` or `\??\`. */
static bool byn_path_extended(const uint8_t* p, int64_t n) {
    return n >= 4 && p[0] == '\\' && (p[1] == '\\' || p[1] == '?') && p[2] == '?' && p[3] == '\\';
}

/* `PathInternal.IsDevice`: extended, or `\\.\` / `\\?\` with either separator. */
static bool byn_path_device(const uint8_t* p, int64_t n) {
    return byn_path_extended(p, n) || (n >= 4 && byn_path_sep(p[0]) && byn_path_sep(p[1]) && (p[2] == '.' || p[2] == '?') && byn_path_sep(p[3]));
}

/* `PathInternal.GetRootLength` (Windows): device, UNC (`\\server\share`), `\`, or a drive (`C:`, `C:\`). */
static int64_t byn_path_root_length(const uint8_t* p, int64_t n) {
    int64_t i = 0;
    bool device = byn_path_device(p, n);
    bool unc = device && n >= 8 && byn_path_sep(p[7]) && p[4] == 'U' && p[5] == 'N' && p[6] == 'C';
    if ((!device || unc) && n > 0 && byn_path_sep(p[0])) {
        if (unc || (n > 1 && byn_path_sep(p[1]))) {
            i = unc ? 8 : 2;
            int skip = 2;
            while (i < n && (!byn_path_sep(p[i]) || --skip > 0)) i++;
        } else {
            i = 1;
        }
    } else if (device) {
        i = 4;
        while (i < n && !byn_path_sep(p[i])) i++;
        if (i < n && i > 4 && byn_path_sep(p[i])) i++;
    } else if (n >= 2 && p[1] == ':' && byn_path_drive(p[0])) {
        i = 2;
        if (n > 2 && byn_path_sep(p[2])) i++;
    }
    return i;
}
#else
static int64_t byn_path_root_length(const uint8_t* p, int64_t n) { return n > 0 && p[0] == '/' ? 1 : 0; }
#endif

bool byn_path_is_rooted(byn_str s) {
#ifdef _WIN32
    return (s.len >= 1 && byn_path_sep(s.ptr[0])) || (s.len >= 2 && byn_path_drive(s.ptr[0]) && s.ptr[1] == ':');
#else
    return s.len >= 1 && s.ptr[0] == '/';
#endif
}

byn_str byn_path_file_name(byn_str s, byn_alloc* to) {
    if (s.len == 0) return (byn_str){NULL, 0};
    int64_t root = byn_path_root_length(s.ptr, s.len);
    int64_t i = s.len - 1;
    while (i >= 0 && !byn_path_sep(s.ptr[i])) i--;
    int64_t start = i < root ? root : i + 1;
    return byn_str_copy((byn_str){s.ptr + start, s.len - start}, to);
}

typedef struct {
    uint8_t* p;
    int64_t n, cap;
} byn_path_buf;

static void byn_path_put(byn_path_buf* b, const void* s, int64_t n) {
    if (b->n + n > b->cap) {
        int64_t cap = b->cap < 64 ? 64 : b->cap * 2;
        while (cap < b->n + n) cap *= 2;
        uint8_t* q = (uint8_t*)realloc(b->p, (size_t)cap);
        if (!q) byn_panic("out of memory", NULL, 0);
        b->p = q;
        b->cap = cap;
    }
    if (n > 0) memcpy(b->p + b->n, s, (size_t)n);
    b->n += n;
}

/* A full path as the UTF-16 units .NET holds, with each unit's byte offset in the UTF-8 text (`at[n]` is its length; both units of a
 * surrogate pair have the sequence's offset). Bayan text is valid UTF-8; an invalid sequence would still become one U+FFFD per
 * maximal subpart, as .NET's decoder makes it. */
typedef struct {
    uint16_t* u;
    int64_t* at;
    int64_t n;
} byn_path_units;

static byn_path_units byn_path_units_of(const uint8_t* s, int64_t n) {
    byn_path_units r = {(uint16_t*)malloc(sizeof(uint16_t) * (size_t)(n + 1)), (int64_t*)malloc(sizeof(int64_t) * (size_t)(n + 1)), 0};
    if (!r.u || !r.at) byn_panic("out of memory", NULL, 0);
    for (int64_t i = 0; i < n;) {
        uint8_t b = s[i];
        int len = b < 0x80 ? 1 : b >= 0xC2 && b <= 0xDF ? 2 : b >= 0xE0 && b <= 0xEF ? 3 : b >= 0xF0 && b <= 0xF4 ? 4 : 0;
        uint8_t lo = b == 0xE0 ? 0xA0 : b == 0xF0 ? 0x90 : 0x80, hi = b == 0xED ? 0x9F : b == 0xF4 ? 0x8F : 0xBF;
        uint32_t c = len == 1 ? b : len == 2 ? b & 0x1Fu : len == 3 ? b & 0x0Fu : b & 0x07u;
        int k = 1;
        for (; k < len && i + k < n; k++) {
            uint8_t t = s[i + k];
            if (t < (k == 1 ? lo : 0x80) || t > (k == 1 ? hi : 0xBF)) break;
            c = c << 6 | (t & 0x3Fu);
        }
        if (k < len || len == 0) c = 0xFFFD;
        if (c >= 0x10000) {
            r.at[r.n] = i;
            r.u[r.n++] = (uint16_t)(0xD800 + ((c - 0x10000) >> 10));
            r.at[r.n] = i;
            r.u[r.n++] = (uint16_t)(0xDC00 + ((c - 0x10000) & 0x3FF));
        } else {
            r.at[r.n] = i;
            r.u[r.n++] = (uint16_t)c;
        }
        i += k;
    }
    r.at[r.n] = n;
    return r;
}

#ifdef _WIN32
static wchar_t* byn_path_wide(int64_t n) {
    wchar_t* w = (wchar_t*)malloc(sizeof(wchar_t) * (size_t)(n > 0 ? n : 1));
    if (!w) byn_panic("out of memory", NULL, 0);
    return w;
}

/* The capacity .NET's `ValueStringBuilder` has after growing from `have` units to hold `want`: `ArrayPool<char>.Shared.Rent` of
 * the larger of `want` and twice `have`, which is a power of two from 16. */
static int64_t byn_path_grown(int64_t have, int64_t want) {
    int64_t n = want > have * 2 ? want : have * 2, cap = 16;
    while (cap < n) cap *= 2;
    return cap;
}

/* UTF-8 bytes to NUL-terminated UTF-16 as `Encoding.UTF8.GetString` decodes them (one U+FFFD per maximal invalid subpart). */
static wchar_t* byn_path_wide_of(const uint8_t* s, int64_t n) {
    byn_path_units u = byn_path_units_of(s, n);
    wchar_t* w = byn_path_wide(u.n + 1);
    for (int64_t i = 0; i < u.n; i++) w[i] = (wchar_t)u.u[i];
    w[u.n] = 0;
    free(u.u);
    free(u.at);
    return w;
}

/* UTF-16 to UTF-8 as `Encoding.UTF8.GetBytes` encodes it: a surrogate outside a pair becomes U+FFFD. */
static void byn_path_utf8_of(byn_path_buf* out, const wchar_t* w, int64_t n) {
    for (int64_t i = 0; i < n; i++) {
        uint32_t c = w[i];
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < n && w[i + 1] >= 0xDC00 && w[i + 1] <= 0xDFFF)
            c = 0x10000 + ((c - 0xD800) << 10) + ((uint32_t)w[++i] - 0xDC00);
        else if (c >= 0xD800 && c <= 0xDFFF)
            c = 0xFFFD;
        uint8_t b[4];
        int k;
        if (c < 0x80) b[0] = (uint8_t)c, k = 1;
        else if (c < 0x800) b[0] = (uint8_t)(0xC0 | c >> 6), b[1] = (uint8_t)(0x80 | (c & 0x3F)), k = 2;
        else if (c < 0x10000) b[0] = (uint8_t)(0xE0 | c >> 12), b[1] = (uint8_t)(0x80 | (c >> 6 & 0x3F)), b[2] = (uint8_t)(0x80 | (c & 0x3F)), k = 3;
        else b[0] = (uint8_t)(0xF0 | c >> 18), b[1] = (uint8_t)(0x80 | (c >> 12 & 0x3F)), b[2] = (uint8_t)(0x80 | (c >> 6 & 0x3F)), b[3] = (uint8_t)(0x80 | (c & 0x3F)), k = 4;
        byn_path_put(out, b, k);
    }
}

/* `PathHelper.TryExpandShortFileName` (dotnet/runtime `PathHelper.Windows.cs`): `GetLongPathNameW` on a `\\?\` form of the full
 * path, trimming a segment at a time from the end until the rest exists, then the trimmed part put back; the full path itself
 * when nothing can be expanded. Takes `full` (`*n` units, freed) and `cap`, the capacity .NET's builder holding it has, and
 * returns the result, its length in `*n`. `GetLongPathNameW` writes into a buffer of that capacity; when the long name does not
 * fit, .NET grows it and retries with the temporary NUL already put back, so the capacity decides which segment is found. */
static wchar_t* byn_path_expand_short(wchar_t* full, int64_t* n, int64_t cap) {
    /* Root and device tests look only at ASCII, so the UTF-16 units' ASCII shape answers them. */
    uint8_t* shape = (uint8_t*)malloc((size_t)(*n > 0 ? *n : 1));
    if (!shape) byn_panic("out of memory", NULL, 0);
    for (int64_t i = 0; i < *n; i++) shape[i] = full[i] < 0x80 ? (uint8_t)full[i] : 0x80;
    int64_t root = byn_path_root_length(shape, *n);
    bool device = byn_path_device(shape, *n);
    free(shape);
    bool dos_unc = false, dot_device = false;
    int64_t diff = 0, in_n;
    wchar_t* in = byn_path_wide(*n + 9);
    if (device) {
        memcpy(in, full, sizeof(wchar_t) * (size_t)*n);
        in_n = *n;
        if (full[2] == L'.') {
            dot_device = true;
            in[2] = L'?';
        }
    } else {
        /* `PrependDevicePathChars`: `\\server\share` becomes `\\?\UNC\server\share`, anything else `\\?\` plus the path. */
        dos_unc = *n > 1 && full[0] == L'\\' && full[1] == L'\\';
        if (dos_unc) {
            memcpy(in, L"\\\\?\\UNC\\", sizeof(wchar_t) * 8);
            memcpy(in + 8, full + 2, sizeof(wchar_t) * (size_t)(*n - 2));
            diff = 6;
        } else {
            memcpy(in, L"\\\\?\\", sizeof(wchar_t) * 4);
            memcpy(in + 4, full, sizeof(wchar_t) * (size_t)*n);
            diff = 4;
        }
        in_n = *n + diff;
    }
    in[in_n] = 0;
    root += diff;
    wchar_t* out = byn_path_wide(cap);
    int64_t out_n = 0, found = in_n - 1;
    bool ok = false;
    while (!ok) {
        DWORD r = GetLongPathNameW(in, out, (DWORD)cap);
        /* Put back any temporary NUL. */
        if (in[found] == 0) in[found] = L'\\';
        if (r == 0) {
            DWORD e = GetLastError();
            if (e != ERROR_FILE_NOT_FOUND && e != ERROR_PATH_NOT_FOUND) break;
            /* Not found at this index: look further back, ending the string there for now. */
            found--;
            for (; found > root && in[found] != L'\\'; found--) {}
            if (found <= root) break; /* `found` can start at most one past `root` (a device root that is the whole path). */
            in[found] = 0;
        } else if (r > cap) {
            cap = byn_path_grown(cap, r);
            free(out);
            out = byn_path_wide(cap);
        } else {
            ok = true;
            out_n = r;
            if (found < in_n - 1) {
                /* A partial find: put back the part that does not exist. */
                wchar_t* longer = byn_path_wide(out_n + in_n - found);
                memcpy(longer, out, sizeof(wchar_t) * (size_t)out_n);
                memcpy(longer + out_n, in + found, sizeof(wchar_t) * (size_t)(in_n - found));
                free(out);
                out = longer;
                out_n += in_n - found;
            }
        }
    }
    wchar_t* use = ok ? out : in;
    int64_t use_n = ok ? out_n : in_n;
    if (dot_device) use[2] = L'.';
    /* `\\?\UNC\` back to `\\` once the prefix difference is cut. */
    if (dos_unc) use[6] = L'\\';
    wchar_t* result = byn_path_wide(use_n - diff);
    memcpy(result, use + diff, sizeof(wchar_t) * (size_t)(use_n - diff));
    *n = use_n - diff;
    free(in);
    free(out);
    free(full);
    return result;
}
#endif

/* Panics with `name: what`, `name` being the `Path` function that was called. */
static BYN_NORETURN void byn_path_fail(const char* name, const char* what, const char* file, int line) {
    char msg[96];
    snprintf(msg, sizeof msg, "%s: %s", name, what);
    byn_panic(msg, file, line);
}

/* `Path.GetFullPath`: on Windows `GetFullPathNameW` and, when the result has a `~`, short-name expansion, as .NET's
 * `PathHelper.Normalize` does (an extended `\\?\` path is already full); elsewhere the working directory joined to a relative
 * path, then `PathInternal.RemoveRelativeSegments`, and `/` for an empty result. `name` names the caller in
 * the panic text. */
static byn_path_buf byn_path_full(byn_str s, const char* name, const char* file, int line) {
    byn_path_buf out = {0};
#ifdef _WIN32
    if (byn_path_extended(s.ptr, s.len)) {
        byn_path_put(&out, s.ptr, s.len);
        return out;
    }
    wchar_t* w = byn_path_wide_of(s.ptr, s.len);
    /* .NET's builder starts as `stackalloc char[MaxShortPath]` (260) and grows when the full path does not fit. */
    int64_t cap = 260;
    DWORD need = GetFullPathNameW(w, 0, NULL, NULL);
    if (need == 0) byn_path_fail(name, "the path cannot be made full", file, line);
    if (need > cap) cap = byn_path_grown(cap, need);
    wchar_t* full = byn_path_wide(cap);
    DWORD got = GetFullPathNameW(w, (DWORD)cap, full, NULL);
    if (got == 0 || got >= cap) byn_path_fail(name, "the path cannot be made full", file, line);
    int64_t fulln = got;
    for (int64_t i = 0; i < fulln; i++)
        if (full[i] == L'~') {
            full = byn_path_expand_short(full, &fulln, cap);
            break;
        }
    byn_path_utf8_of(&out, full, fulln);
    free(full);
    free(w);
    return out;
#else
    byn_path_buf in = {0};
    if (s.ptr[0] != '/') {
        char* cwd = getcwd(NULL, 0);
        if (!cwd) byn_path_fail(name, "the working directory cannot be read", file, line);
        int64_t cn = (int64_t)strlen(cwd);
        if (!byn_utf8_valid((const uint8_t*)cwd, cn))
            byn_path_fail(name, "the working directory is not valid UTF-8", file, line);
        byn_path_put(&in, cwd, cn);
        if (cn == 0 || cwd[cn - 1] != '/') byn_path_put(&in, "/", 1);
        free(cwd);
    }
    byn_path_put(&in, s.ptr, s.len);
    const uint8_t* p = in.p;
    int64_t n = in.n;
    int64_t skip = byn_path_root_length(p, n);
    if (skip > 0 && byn_path_sep(p[skip - 1])) skip--;
    if (skip > 0) byn_path_put(&out, p, skip);
    for (int64_t i = skip; i < n; i++) {
        uint8_t c = p[i];
        if (byn_path_sep(c) && i + 1 < n) {
            if (byn_path_sep(p[i + 1])) continue;
            if ((i + 2 == n || byn_path_sep(p[i + 2])) && p[i + 1] == '.') {
                i++;
                continue;
            }
            if (i + 2 < n && (i + 3 == n || byn_path_sep(p[i + 3])) && p[i + 1] == '.' && p[i + 2] == '.') {
                int64_t k;
                for (k = out.n - 1; k >= skip; k--) {
                    if (byn_path_sep(out.p[k])) {
                        out.n = (i + 3 >= n && k == skip) ? k + 1 : k;
                        break;
                    }
                }
                if (k < skip) out.n = skip;
                i += 2;
                continue;
            }
        }
        byn_path_put(&out, &c, 1);
    }
    free(in.p);
    if (out.n == 0) byn_path_put(&out, "/", 1);
    (void)name;
    (void)file;
    (void)line;
    return out;
#endif
}

/* `PathInternal.IsEffectivelyEmpty`: empty, or on Windows only spaces. */
static bool byn_path_effectively_empty(byn_str s) {
#ifdef _WIN32
    for (int64_t i = 0; i < s.len; i++)
        if (s.ptr[i] != ' ') return false;
    return true;
#else
    return s.len == 0;
#endif
}

/* `Path.GetDirectoryName`: `GetDirectoryNameOffset`, then `PathInternal.NormalizeDirectorySeparators` on the prefix. */
bool byn_path_directory_name(byn_str s, byn_str* out, byn_alloc* to) {
    if (byn_path_effectively_empty(s)) return false;
    int64_t root = byn_path_root_length(s.ptr, s.len), end = s.len;
    if (end <= root) return false;
    while (end > root && !byn_path_sep(s.ptr[--end])) {}
    while (end > root && byn_path_sep(s.ptr[end - 1])) end--;
    uint8_t* d = end > 0 ? to->resize(to, NULL, 0, end) : NULL;
    int64_t n = 0, i = 0;
#ifdef _WIN32
    /* Windows keeps a leading separator before a second one (UNC, device), as `\`. */
    if (end > 0 && byn_path_sep(s.ptr[0])) {
        d[n++] = '\\';
        i = 1;
    }
#endif
    for (; i < end; i++) {
        if (byn_path_sep(s.ptr[i]) && i + 1 < end && byn_path_sep(s.ptr[i + 1])) continue;
        d[n++] = byn_path_sep(s.ptr[i]) ? BYN_PATH_SEP : s.ptr[i];
    }
    *out = (byn_str){d, n};
    return true;
}

/* `Path.Combine(params string[])`: from the last rooted part on, each non-empty part, with the OS separator before it unless the
   text so far ends in a separator. The two-argument `CombineInternal` gives the same bytes: a `b` that starts with a separator is rooted. */
byn_str byn_path_combine_span(const byn_str* p, int64_t n, byn_alloc* to) {
    int64_t first = 0, size = 0;
    for (int64_t i = 0; i < n; i++)
        if (p[i].len > 0 && byn_path_is_rooted(p[i])) first = i;
    for (int64_t i = first; i < n; i++) size += p[i].len + 1;
    uint8_t* d = size > 0 ? to->resize(to, NULL, 0, size) : NULL;
    int64_t len = 0;
    for (int64_t i = first; i < n; i++) {
        if (p[i].len == 0) continue;
        if (len > 0 && !byn_path_sep(d[len - 1])) d[len++] = BYN_PATH_SEP;
        memcpy(d + len, p[i].ptr, (size_t)p[i].len);
        len += p[i].len;
    }
    return (byn_str){d, len};
}

byn_str byn_path_combine(byn_str a, byn_str b, byn_alloc* to) {
    byn_str parts[2] = {a, b};
    return byn_path_combine_span(parts, 2, to);
}

static bool byn_path_usep(uint16_t c) { return c < 0x80 && byn_path_sep((uint8_t)c); }

static bool byn_path_high(const uint16_t* u, int64_t i, int64_t n) {
    return u[i] >= 0xD800 && u[i] <= 0xDBFF && i < n - 1 && u[i + 1] >= 0xDC00 && u[i + 1] <= 0xDFFF;
}

/* `PathInternal.AreRootsEqual`'s `string.Compare` over the first `n` units: `Ordinal`, or where case is ignored `OrdinalIgnoreCase`
 * as `OrdinalCasing.CompareStringIgnoreCase` does it (a surrogate pair by its scalar, never equal to a lone unit). */
static bool byn_path_roots_equal(const uint16_t* a, const uint16_t* b, int64_t n) {
#if BYN_PATH_IGNORE_CASE
    for (int64_t i = 0; i < n;) {
        bool pa = byn_path_high(a, i, n), pb = byn_path_high(b, i, n);
        if (pa != pb) return false;
        if (!pa) {
            if (a[i] != b[i] && byn_path_upper_ordinal_unit(a[i]) != byn_path_upper_ordinal_unit(b[i])) return false;
            i++;
            continue;
        }
        uint32_t sa = 0x10000 + ((uint32_t)(a[i] - 0xD800) << 10) + (uint32_t)(a[i + 1] - 0xDC00);
        uint32_t sb = 0x10000 + ((uint32_t)(b[i] - 0xD800) << 10) + (uint32_t)(b[i + 1] - 0xDC00);
        if (sa != sb && byn_path_upper_scalar_of(sa) != byn_path_upper_scalar_of(sb)) return false;
        i += 2;
    }
    return true;
#else
    /* The ignore-case helpers stay compiled for std-path-case-tables-cases.c, which includes this file on every OS;
     * naming them here keeps a case-sensitive build free of unused-function warnings. */
    (void)byn_path_high;
    (void)byn_path_upper_ordinal_unit;
    (void)byn_path_upper_scalar_of;
    return memcmp(a, b, sizeof(uint16_t) * (size_t)n) == 0;
#endif
}

/* `PathInternal.EqualStartingCharacterCount`'s test: equal units, or where case is ignored equal `char.ToUpperInvariant`. */
static bool byn_path_unit_eq(uint16_t a, uint16_t b) {
#if BYN_PATH_IGNORE_CASE
    return a == b || byn_path_upper(a) == byn_path_upper(b);
#else
    return a == b;
#endif
}

/* The unit index whose byte offset is `at` (a root ends at a separator or the end, so at a unit's start). */
static int64_t byn_path_unit_index(const byn_path_units* x, int64_t at) {
    int64_t i = 0;
    while (i < x->n && x->at[i] < at) i++;
    return i;
}

/* `Path.GetRelativePath` after both paths are full, over their UTF-16 units: the target when the roots differ or nothing is shared,
 * `.` for the same path, otherwise a `..` per segment of `f` past the common part, then the rest of `p` (its trailing separator
 * kept), copied from `p`'s bytes. */
static void byn_path_relative_into(byn_path_buf* sb, const uint8_t* fb, int64_t fbn, const uint8_t* pb, int64_t pbn) {
    static const uint8_t sep = BYN_PATH_SEP;
    byn_path_units fx = byn_path_units_of(fb, fbn), px = byn_path_units_of(pb, pbn);
    const uint16_t *f = fx.u, *p = px.u;
    int64_t fn = fx.n, pn = px.n;
    int64_t root = byn_path_unit_index(&fx, byn_path_root_length(fb, fbn));
    bool same_root = root == byn_path_unit_index(&px, byn_path_root_length(pb, pbn)) && byn_path_roots_equal(f, p, root);
    /* `GetCommonPathLength`. */
    int64_t common = 0;
    while (common < fn && common < pn && byn_path_unit_eq(f[common], p[common])) common++;
    if (common != 0 && !(common == fn && (common == pn || byn_path_usep(p[common]))) && !(common == pn && byn_path_usep(f[common])))
        while (common > 0 && !byn_path_usep(f[common - 1])) common--;
    if (!same_root || common == 0) {
        byn_path_put(sb, pb, pbn);
    } else {
        int64_t from_len = byn_path_usep(f[fn - 1]) ? fn - 1 : fn;
        bool trailing = byn_path_usep(p[pn - 1]);
        int64_t path_len = trailing ? pn - 1 : pn;
        if (from_len == path_len && common >= from_len) {
            byn_path_put(sb, ".", 1);
        } else {
            if (common < from_len) {
                byn_path_put(sb, "..", 2);
                for (int64_t i = common + 1; i < from_len; i++)
                    if (byn_path_usep(f[i])) {
                        byn_path_put(sb, &sep, 1);
                        byn_path_put(sb, "..", 2);
                    }
            } else if (byn_path_usep(p[common])) {
                common++;
            }
            int64_t diff = path_len - common + (trailing ? 1 : 0);
            if (diff > 0) {
                if (sb->n > 0) byn_path_put(sb, &sep, 1);
                byn_path_put(sb, pb + px.at[common], px.at[common + diff] - px.at[common]);
            }
        }
    }
    free(fx.u);
    free(fx.at);
    free(px.u);
    free(px.at);
}

byn_str byn_path_relative(byn_str from, byn_str path, byn_alloc* to, const char* file, int line) {
    if (byn_path_effectively_empty(from) || byn_path_effectively_empty(path)) byn_panic("Path.relative: the path is empty", file, line);
    if (memchr(from.ptr, 0, (size_t)from.len) || memchr(path.ptr, 0, (size_t)path.len)) byn_panic("Path.relative: the path has a NUL byte", file, line);
    byn_path_buf f = byn_path_full(from, "Path.relative", file, line), p = byn_path_full(path, "Path.relative", file, line), sb = {0};
    byn_path_relative_into(&sb, f.p, f.n, p.p, p.n);
    byn_str result = byn_str_copy((byn_str){sb.p, sb.n}, to);
    free(sb.p);
    free(f.p);
    free(p.p);
    return result;
}

byn_str byn_path_full_path(byn_str s, byn_alloc* to, const char* file, int line) {
    if (byn_path_effectively_empty(s)) byn_panic("Path.fullPath: the path is empty", file, line);
    if (memchr(s.ptr, 0, (size_t)s.len)) byn_panic("Path.fullPath: the path has a NUL byte", file, line);
    byn_path_buf f = byn_path_full(s, "Path.fullPath", file, line);
    byn_str result = byn_str_copy((byn_str){f.p, f.n}, to);
    free(f.p);
    return result;
}

void byn_list_reserve(void** ptr, int64_t* cap, int64_t need, int64_t elem_size, byn_alloc* alloc) {
    if (need <= *cap) return;
    int64_t grown = *cap < 4 ? 4 : *cap > INT64_MAX / 2 ? INT64_MAX : *cap * 2;
    if (grown < need) grown = need;
    int64_t bytes;
    if (__builtin_mul_overflow(grown, elem_size, &bytes)) byn_panic("list is too long", NULL, 0);
#ifdef BYN_DEBUG
    void* old = *ptr;
#endif
    *ptr = alloc->resize(alloc, *ptr, *cap * elem_size, bytes);
#ifdef BYN_DEBUG
    byn_own_rekey(old, *ptr);
#endif
    *cap = grown;
}

/* ── Maps ────────────────────────────────────────────────────────────────── */

uint64_t byn_hash_seed;
uint64_t byn_hash_seed_hi;

/* Fills p with n bytes from the operating system's CSPRNG. */
static void byn_os_random(void* p, size_t n) {
#ifdef _WIN32
    /* Looked up at run time from System32, so programs link without -lbcrypt. */
    typedef NTSTATUS WINAPI byn_gen_random_fn(BCRYPT_ALG_HANDLE alg, PUCHAR buf, ULONG len, ULONG flags);
    HMODULE bcrypt = LoadLibraryExW(L"bcrypt.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    byn_gen_random_fn* byn_gen_random = bcrypt ? (byn_gen_random_fn*)(void (*)(void))GetProcAddress(bcrypt, "BCryptGenRandom") : NULL;
    if (!byn_gen_random || byn_gen_random(NULL, (PUCHAR)p, (ULONG)n, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
        byn_panic("cannot read the system random source", NULL, 0);
#elif defined(__linux__)
    uint8_t* b = (uint8_t*)p;
    while (n > 0) {
        ssize_t got = getrandom(b, n, 0);
        if (got < 0) {
            if (errno == EINTR) continue;
            byn_panic("cannot read the system random source", NULL, 0);
        }
        b += got;
        n -= (size_t)got;
    }
#else
    arc4random_buf(p, n);
#endif
}

uint64_t byn_io_random_u64(void) {
    uint64_t r;
    byn_os_random(&r, sizeof r);
    return r;
}

void byn_hash_seed_init(bool fixed) {
    uint64_t key[2] = {0, 0};
    if (!fixed) byn_os_random(key, sizeof key);
    byn_hash_seed = key[0];
    byn_hash_seed_hi = key[1];
}

static inline uint64_t byn_rotl(uint64_t x, int b) {
    return (x << b) | (x >> (64 - b));
}

static inline void byn_sip_round(uint64_t* v) {
    v[0] += v[1], v[1] = byn_rotl(v[1], 13), v[1] ^= v[0], v[0] = byn_rotl(v[0], 32);
    v[2] += v[3], v[3] = byn_rotl(v[3], 16), v[3] ^= v[2];
    v[0] += v[3], v[3] = byn_rotl(v[3], 21), v[3] ^= v[0];
    v[2] += v[1], v[1] = byn_rotl(v[1], 17), v[1] ^= v[2], v[2] = byn_rotl(v[2], 32);
}

/* SipHash-1-3 (one compression round, three finalization rounds) of n bytes under the key (k0, k1). */
static uint64_t byn_siphash13(uint64_t k0, uint64_t k1, const uint8_t* b, int64_t n) {
    uint64_t v[4] = {k0 ^ UINT64_C(0x736f6d6570736575), k1 ^ UINT64_C(0x646f72616e646f6d),
                     k0 ^ UINT64_C(0x6c7967656e657261), k1 ^ UINT64_C(0x7465646279746573)};
    int64_t end = n - n % 8;
    for (int64_t i = 0; i < end; i += 8) {
        uint64_t m = 0;
        for (int j = 7; j >= 0; j--) m = m << 8 | b[i + j];
        v[3] ^= m;
        byn_sip_round(v);
        v[0] ^= m;
    }
    uint64_t last = (uint64_t)n << 56;
    for (int64_t j = n % 8 - 1; j >= 0; j--) last |= (uint64_t)b[end + j] << (8 * j);
    v[3] ^= last;
    byn_sip_round(v);
    v[0] ^= last;
    v[2] ^= 0xff;
    for (int i = 0; i < 3; i++) byn_sip_round(v);
    return v[0] ^ v[1] ^ v[2] ^ v[3];
}

uint64_t byn_hash_bytes(const void* p, int64_t n) {
    return byn_siphash13(byn_hash_seed, byn_hash_seed_hi, (const uint8_t*)p, n);
}

uint64_t byn_hash_mix(uint64_t h, uint64_t part) {
    uint8_t b[16];
    for (int i = 0; i < 8; i++) {
        b[i] = (uint8_t)(h >> (i * 8));
        b[8 + i] = (uint8_t)(part >> (i * 8));
    }
    return byn_siphash13(byn_hash_seed, byn_hash_seed_hi, b, 16);
}

int64_t byn_map_find(const byn_map_hdr* h, const void* keys, int64_t ksize, const void* key, uint64_t hash, byn_key_eq eq) {
    if (h->icap == 0) return -1;
    uint64_t mask = (uint64_t)h->icap - 1;
    for (uint64_t s = hash & mask;; s = (s + 1) & mask) {
        int32_t e = h->index[s];
        if (e < 0) return -1;
        if (!h->dead[e] && h->hashes[e] == hash && eq((const uint8_t*)keys + e * ksize, key)) return e;
    }
}

static void byn_map_place(byn_map_hdr* h, int64_t e) {
    uint64_t mask = (uint64_t)h->icap - 1;
    uint64_t s = h->hashes[e] & mask;
    while (h->index[s] >= 0) s = (s + 1) & mask;
    h->index[s] = (int32_t)e;
}

/* Compacts away tombstones, grows the entries to `cap` and rebuilds the index. */
static void byn_map_rehash(byn_map_hdr* h, uint8_t** keys, int64_t ksize, uint8_t** vals, int64_t vsize, int64_t cap) {
    int64_t j = 0;
    for (int64_t i = 0; i < h->len; i++) {
        if (h->dead[i]) continue;
        if (i != j) {
            memcpy(*keys + j * ksize, *keys + i * ksize, (size_t)ksize);
            memcpy(*vals + j * vsize, *vals + i * vsize, (size_t)vsize);
            h->hashes[j] = h->hashes[i];
        }
        h->dead[j++] = false;
    }
    h->len = h->live = j;
    if (cap > h->cap) {
        byn_alloc* a = h->alloc;
#ifdef BYN_DEBUG
        uint8_t* old = *keys;
#endif
        *keys = a->resize(a, *keys, h->cap * ksize, cap * ksize);
#ifdef BYN_DEBUG
        byn_own_rekey(old, *keys);
#endif
        *vals = a->resize(a, *vals, h->cap * vsize, cap * vsize);
        h->hashes = a->resize(a, h->hashes, h->cap * (int64_t)sizeof(uint64_t), cap * (int64_t)sizeof(uint64_t));
        h->dead = a->resize(a, h->dead, h->cap * (int64_t)sizeof(bool), cap * (int64_t)sizeof(bool));
        h->index = a->resize(a, h->index, h->icap * (int64_t)sizeof(int32_t), cap * 2 * (int64_t)sizeof(int32_t));
        h->cap = cap;
        h->icap = cap * 2;
    }
    memset(h->index, 0xFF, (size_t)h->icap * sizeof(int32_t));
    for (int64_t i = 0; i < h->len; i++) byn_map_place(h, i);
}

int64_t byn_map_insert(byn_map_hdr* h, void** keys, int64_t ksize, void** vals, int64_t vsize, const void* key,
                       uint64_t hash, byn_key_eq eq, bool* added) {
    int64_t e = byn_map_find(h, *keys, ksize, key, hash, eq);
    *added = e < 0;
    if (e >= 0) return e;
    if (h->len == h->cap) {
        int64_t cap = h->cap < 8 ? 8 : h->cap;
        if ((h->live + 1) * 2 > cap) cap *= 2;
        if (cap > INT32_MAX / 2) byn_panic("map too large", __FILE__, __LINE__);
        byn_map_rehash(h, (uint8_t**)keys, ksize, (uint8_t**)vals, vsize, cap);
    }
    e = h->len++;
    h->live++;
    h->hashes[e] = hash;
    h->dead[e] = false;
    byn_map_place(h, e);
    return e;
}

bool byn_map_remove(byn_map_hdr* h, const void* keys, int64_t ksize, const void* key, uint64_t hash, byn_key_eq eq) {
    int64_t e = byn_map_find(h, keys, ksize, key, hash, eq);
    if (e < 0) return false;
    h->dead[e] = true;
    h->live--;
    return true;
}

void byn_map_clear(byn_map_hdr* h) {
    h->len = h->live = 0;
    if (h->icap > 0) memset(h->index, 0xFF, (size_t)h->icap * sizeof(int32_t));
}

void byn_map_copy(const byn_map_hdr* src, const void* keys, int64_t ksize, void** dkeys, const void* vals, int64_t vsize,
                  void** dvals, byn_map_hdr* dst, byn_alloc* to) {
    *dst = (byn_map_hdr){0};
    dst->alloc = to;
    *dkeys = NULL;
    *dvals = NULL;
    if (src->live == 0) return;
    int64_t cap = 8;
    while (cap < src->live) cap *= 2;
    dst->cap = cap;
    dst->icap = cap * 2;
    *dkeys = to->resize(to, NULL, 0, cap * ksize);
    *dvals = to->resize(to, NULL, 0, cap * vsize);
    dst->hashes = to->resize(to, NULL, 0, cap * (int64_t)sizeof(uint64_t));
    dst->dead = to->resize(to, NULL, 0, cap * (int64_t)sizeof(bool));
    dst->index = to->resize(to, NULL, 0, dst->icap * (int64_t)sizeof(int32_t));
    int64_t j = 0;
    for (int64_t i = 0; i < src->len; i++) {
        if (src->dead[i]) continue;
        memcpy((uint8_t*)*dkeys + j * ksize, (const uint8_t*)keys + i * ksize, (size_t)ksize);
        memcpy((uint8_t*)*dvals + j * vsize, (const uint8_t*)vals + i * vsize, (size_t)vsize);
        dst->hashes[j] = src->hashes[i];
        dst->dead[j++] = false;
    }
    dst->len = dst->live = j;
    memset(dst->index, 0xFF, (size_t)dst->icap * sizeof(int32_t));
    for (int64_t i = 0; i < j; i++) byn_map_place(dst, i);
}

byn_writer byn_strbuf_copy(byn_writer w, byn_alloc* to) {
    byn_writer r = byn_strbuf_grow(to);
    r.buf = (uint8_t*)byn_copy_bytes(w.buf, w.len, to);
    r.cap = r.len = w.len;
    return r;
}

/* ── Symbols ─────────────────────────────────────────────────────────────── */

/* Texts and their hashes by ID, an open-addressed index of IDs (UINT32_MAX empty, twice the capacity), and the chunk new
 * texts are copied into. All from the general allocator, never freed. Shared by every worker (spec 027 P8):
 * byn_sym_intern runs under byn_sym_lock; byn_sym_text takes none, so `texts` is never resized in place: a grown array
 * is a fresh one, published with a release store, and the old one is kept on byn_sym_kept until exit (a reader may
 * still hold it; together they total at most the final size again). */
static byn_str* byn_sym_texts;
static uint64_t* byn_sym_hashes;
static uint32_t* byn_sym_index;
static uint32_t byn_sym_len, byn_sym_cap;
static uint8_t* byn_sym_chunk;
static int64_t byn_sym_room;
static byn_lock byn_sym_lock = BYN_LOCK_INIT;
typedef struct byn_sym_old {
    struct byn_sym_old* next;
    byn_str* texts;
} byn_sym_old;
static byn_sym_old* byn_sym_kept;

static void byn_sym_place(uint32_t id) {
    uint64_t mask = (uint64_t)byn_sym_cap * 2 - 1;
    uint64_t s = byn_sym_hashes[id] & mask;
    while (byn_sym_index[s] != UINT32_MAX) s = (s + 1) & mask;
    byn_sym_index[s] = id;
}

/* Under byn_sym_lock. */
static uint32_t byn_sym_add(byn_str s, uint64_t hash) {
    if (byn_sym_len == byn_sym_cap) {
        uint32_t cap = byn_sym_cap < 64 ? 64 : byn_sym_cap * 2;
        if (cap > UINT32_MAX / 4) byn_panic("symbol table too large", __FILE__, __LINE__);
        byn_alloc* a = &byn_general;
        byn_str* texts = a->resize(a, NULL, 0, cap * (int64_t)sizeof(byn_str));
        if (byn_sym_len > 0) memcpy(texts, byn_sym_texts, (size_t)byn_sym_len * sizeof(byn_str));
        if (byn_sym_texts) {
            byn_sym_old* old = a->resize(a, NULL, 0, (int64_t)sizeof(byn_sym_old));
            *old = (byn_sym_old){byn_sym_kept, byn_sym_texts};
            byn_sym_kept = old;
        }
        __atomic_store_n(&byn_sym_texts, texts, __ATOMIC_RELEASE);
        byn_sym_hashes = a->resize(a, byn_sym_hashes, byn_sym_cap * (int64_t)sizeof(uint64_t), cap * (int64_t)sizeof(uint64_t));
        byn_sym_index = a->resize(a, byn_sym_index, byn_sym_cap * 2 * (int64_t)sizeof(uint32_t), cap * 2 * (int64_t)sizeof(uint32_t));
        byn_sym_cap = cap;
        memset(byn_sym_index, 0xFF, (size_t)cap * 2 * sizeof(uint32_t));
        for (uint32_t i = 0; i < byn_sym_len; i++) byn_sym_place(i);
    }
    uint32_t id = byn_sym_len++;
    byn_sym_texts[id] = s;
    byn_sym_hashes[id] = hash;
    byn_sym_place(id);
    return id;
}

void byn_sym_init(const byn_str* lits, uint32_t n) {
    byn_lock_take(&byn_sym_lock);
    for (uint32_t i = 0; i < n; i++) byn_sym_add(lits[i], byn_hash_bytes(lits[i].ptr, lits[i].len));
    byn_lock_give(&byn_sym_lock);
}

byn_sym byn_sym_intern(byn_str s) {
    uint64_t hash = byn_hash_bytes(s.ptr, s.len);
    byn_lock_take(&byn_sym_lock);
    if (byn_sym_cap > 0) {
        uint64_t mask = (uint64_t)byn_sym_cap * 2 - 1;
        for (uint64_t i = hash & mask; byn_sym_index[i] != UINT32_MAX; i = (i + 1) & mask) {
            uint32_t id = byn_sym_index[i];
            if (byn_sym_hashes[id] == hash && byn_str_eq(byn_sym_texts[id], s)) {
                byn_lock_give(&byn_sym_lock);
                return (byn_sym){id};
            }
        }
    }
    if (s.len > byn_sym_room) {
        int64_t size = s.len > 4096 ? s.len : 4096;
        byn_sym_chunk = byn_general.resize(&byn_general, NULL, 0, size);
        byn_sym_room = size;
    }
    if (s.len > 0) memcpy(byn_sym_chunk, s.ptr, (size_t)s.len);
    byn_str text = {byn_sym_chunk, s.len};
    byn_sym_chunk += s.len;
    byn_sym_room -= s.len;
    uint32_t id = byn_sym_add(text, hash);
    byn_lock_give(&byn_sym_lock);
    return (byn_sym){id};
}

byn_str byn_sym_text(byn_sym s) {
    return __atomic_load_n(&byn_sym_texts, __ATOMIC_ACQUIRE)[s.id];
}

/* ── Program entry ───────────────────────────────────────────────────────── */

int64_t byn_utf8_invalid_at(const uint8_t* p, int64_t n) {
    int64_t i = 0;
    while (i < n) {
        uint8_t c = p[i];
        if (c < 0x80) {
            i++;
            continue;
        }
        int len;
        uint32_t min;
        uint32_t v;
        if ((c & 0xE0) == 0xC0) len = 2, min = 0x80, v = c & 0x1F;
        else if ((c & 0xF0) == 0xE0) len = 3, min = 0x800, v = c & 0x0F;
        else if ((c & 0xF8) == 0xF0) len = 4, min = 0x10000, v = c & 0x07;
        else return i;
        if (n - i < len) return i;
        for (int k = 1; k < len; k++) {
            if ((p[i + k] & 0xC0) != 0x80) return i;
            v = v << 6 | (p[i + k] & 0x3F);
        }
        if (v < min || v > 0x10FFFF || (v >= 0xD800 && v <= 0xDFFF)) return i;
        i += len;
    }
    return -1;
}

byn_str byn_utf8_decode_replace(const uint8_t* p, int64_t n, byn_alloc* to) {
    /* At most three bytes per input byte: a lone invalid byte becomes U+FFFD. */
    uint8_t* out = n == 0 ? NULL : to->resize(to, NULL, 0, n * 3);
    int64_t len = 0;
    int64_t i = 0;
    while (i < n) {
        int64_t bad = byn_utf8_invalid_at(p + i, n - i);
        int64_t valid = bad < 0 ? n - i : bad;
        memcpy(out + len, p + i, (size_t)valid);
        len += valid;
        i += valid;
        if (bad < 0) break;
        out[len++] = 0xEF, out[len++] = 0xBF, out[len++] = 0xBD;
        /* One U+FFFD per invalid sequence: a lead byte takes the continuation bytes it expects. */
        uint8_t c = p[i++];
        int expect = (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : 0;
        while (expect-- > 0 && i < n && (p[i] & 0xC0) == 0x80) i++;
    }
    if (out) out = to->resize(to, out, n * 3, len);
    return (byn_str){out, len};
}

bool byn_utf8_valid(const uint8_t* p, int64_t n) {
    return byn_utf8_invalid_at(p, n) < 0;
}

static BYN_NORETURN void byn_bad_arg(int i) {
    byn_stdio_binary();
    fprintf(stderr, "error: argument %d is not valid UTF-8\n", i);
    fflush(stderr);
    exit(1);
}

byn_str* byn_args(int* argc, char** argv) {
#ifdef _WIN32
    /* The CRT's argv is in the ANSI code page; the UTF-16 command line is what the caller passed. */
    (void)argv;
    int wargc = 0;
    wchar_t** wargv = CommandLineToArgvW(GetCommandLineW(), &wargc);
    if (!wargv) byn_panic("out of memory", NULL, 0);
    *argc = wargc;
    int n = wargc > 1 ? wargc - 1 : 0;
    byn_str* args = (byn_str*)malloc(sizeof(byn_str) * (size_t)(n > 0 ? n : 1));
    if (!args) byn_panic("out of memory", NULL, 0);
    for (int i = 0; i < n; i++) {
        const wchar_t* w = wargv[i + 1];
        int un = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, w, -1, NULL, 0, NULL, NULL);
        if (un <= 0) byn_bad_arg(i + 1);
        char* p = (char*)malloc((size_t)un);
        if (!p) byn_panic("out of memory", NULL, 0);
        WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, w, -1, p, un, NULL, NULL);
        args[i] = (byn_str){(const uint8_t*)p, un - 1};
    }
    LocalFree(wargv);
    return args;
#else
    int n = *argc > 1 ? *argc - 1 : 0;
    byn_str* args = (byn_str*)malloc(sizeof(byn_str) * (size_t)(n > 0 ? n : 1));
    if (!args) byn_panic("out of memory", NULL, 0);
    for (int i = 0; i < n; i++) {
        const uint8_t* p = (const uint8_t*)argv[i + 1];
        int64_t len = (int64_t)strlen(argv[i + 1]);
        if (!byn_utf8_valid(p, len)) byn_bad_arg(i + 1);
        args[i] = (byn_str){p, len};
    }
    return args;
#endif
}

/* ── Io ──────────────────────────────────────────────────────────────────── */

static uint32_t byn_io_error(int e) {
    switch (e) {
    case ENOENT: return BYN_IO_NOT_FOUND;
    case EACCES:
    case EPERM: return BYN_IO_PERMISSION_DENIED;
    case ENOTDIR: return BYN_IO_NOT_A_DIRECTORY;
    default: return BYN_IO_OTHER;
    }
}

/* Opens a UTF-8 path; NULL with errno set on failure. */
static FILE* byn_io_open(byn_str path, const char* mode) {
    if (memchr(path.ptr, 0, (size_t)path.len)) {
        errno = ENOENT;
        return NULL;
    }
#ifdef _WIN32
    int wn = MultiByteToWideChar(CP_UTF8, 0, (const char*)path.ptr, (int)path.len, NULL, 0);
    wchar_t* wpath = (wchar_t*)malloc(sizeof(wchar_t) * (size_t)(wn + 1));
    if (!wpath) byn_panic("out of memory", NULL, 0);
    MultiByteToWideChar(CP_UTF8, 0, (const char*)path.ptr, (int)path.len, wpath, wn);
    wpath[wn] = 0;
    wchar_t wmode[4] = {0};
    for (int i = 0; mode[i] && i < 3; i++) wmode[i] = (wchar_t)mode[i];
    FILE* f = _wfopen(wpath, wmode);
    free(wpath);
    return f;
#else
    char* cpath = (char*)malloc((size_t)path.len + 1);
    if (!cpath) byn_panic("out of memory", NULL, 0);
    memcpy(cpath, path.ptr, (size_t)path.len);
    cpath[path.len] = 0;
    FILE* f = fopen(cpath, mode);
    free(cpath);
    return f;
#endif
}

uint32_t byn_io_read(byn_str path, uint8_t** ptr, int64_t* len, byn_alloc* alloc) {
    FILE* f = byn_io_open(path, "rb");
    if (!f) return byn_io_error(errno);
    /* One buffer of the file's size plus one byte, so EOF shows without growing: inside an arena every buffer a resize
     * leaves behind stays live until the arena ends (a 1.5 MiB file kept about 4 MiB). Unseekable inputs start at 4 KiB.
     * POSIX trusts only a regular file's st_size: ext4 seeks a directory's end to about LONG_MAX (laws-nightly 45095535473).
     * Windows cannot open a directory here, so its seek is used. */
    int64_t size = 0;
#ifndef _WIN32
    struct stat st;
    if (fstat(fileno(f), &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0) size = (int64_t)st.st_size;
#else
    if (fseek(f, 0, SEEK_END) == 0) {
        long end = ftell(f);
        if (end > 0) size = (int64_t)end;
    }
    if (fseek(f, 0, SEEK_SET) != 0) size = 0, clearerr(f);
#endif
    uint8_t* buf = NULL;
    int64_t cap = 0;
    int64_t n = 0;
    for (;;) {
        if (n == cap) {
            int64_t grown = cap == 0 && size > 0 ? size + 1 : cap < 4096 ? 4096 : cap * 2;
            buf = (uint8_t*)alloc->resize(alloc, buf, cap, grown);
            cap = grown;
        }
        size_t got = fread(buf + n, 1, (size_t)(cap - n), f);
        n += (int64_t)got;
        if (got == 0) break;
    }
    bool failed = ferror(f) != 0;
    int e = errno;
    if (fclose(f) != 0 && !failed) failed = true, e = errno;
    if (failed) {
        byn_release(alloc, buf);
        return byn_io_error(e);
    }
    *ptr = buf;
    *len = n;
    return 0;
}

uint32_t byn_io_read_text(byn_str path, byn_str* out, byn_alloc* alloc) {
    uint8_t* p;
    int64_t n;
    uint32_t err = byn_io_read(path, &p, &n, alloc);
    if (err != 0) return err;
    if (!byn_utf8_valid(p, n)) {
        byn_release(alloc, p);
        return BYN_IO_INVALID_UTF8;
    }
    if (out) *out = (byn_str){p, n};
    return 0;
}

static int64_t byn_stdin_drain(uint8_t* dst, int64_t n);
static uint32_t byn_stdin_read_fd(bool sched, uint8_t* buf, int64_t want, int64_t* n);
#ifdef _WIN32
static bool byn_stdin_win_started(void);
static void byn_stdin_win_cancel(void);
#endif

uint32_t byn_io_read_stdin_bytes(uint8_t** ptr, int64_t* len, byn_alloc* alloc) {
    /* As in byn_io_read_stdin_some: a prompt printed before the read must not wait in the buffer while it blocks. */
    byn_stdout_flush();
#ifdef _WIN32
    /* Text mode would turn CRLF into LF and stop at Ctrl-Z. */
    _setmode(_fileno(stdin), _O_BINARY);
#endif
    uint8_t* buf = NULL;
    int64_t cap = 0;
    int64_t n = 0;
    for (;;) {
        if (n == cap) {
            int64_t grown = cap < 4096 ? 4096 : cap * 2;
            buf = (uint8_t*)alloc->resize(alloc, buf, cap, grown);
            cap = grown;
        }
        int64_t ahead = byn_stdin_drain(buf + n, cap - n); /* T104: a line read's read-ahead first */
        if (ahead > 0) {
            n += ahead;
            continue;
        }
#ifdef _WIN32
        if (byn_stdin_win_started()) { /* T105: the reader thread is then the only caller of ReadFile on stdin */
            int64_t more = 0;
            uint32_t st = byn_stdin_read_fd(false, buf + n, cap - n, &more);
            if (st) {
                byn_release(alloc, buf);
                return st;
            }
            n += more;
            if (more == 0) break;
            continue;
        }
#endif
        size_t got = fread(buf + n, 1, (size_t)(cap - n), stdin);
        n += (int64_t)got;
        if (got == 0) break;
    }
    if (ferror(stdin)) {
        int e = errno;
        clearerr(stdin);
        byn_release(alloc, buf);
        return byn_io_error(e);
    }
    *ptr = buf;
    *len = n;
    return 0;
}

uint32_t byn_io_read_stdin(byn_str* out, byn_alloc* alloc) {
    uint8_t* p;
    int64_t n;
    uint32_t err = byn_io_read_stdin_bytes(&p, &n, alloc);
    if (err != 0) return err;
    if (!byn_utf8_valid(p, n)) {
        byn_release(alloc, p);
        return BYN_IO_INVALID_UTF8;
    }
    if (out) *out = (byn_str){p, n};
    return 0;
}

uint32_t byn_io_read_stdin_some(uint8_t* ptr, int64_t len, int64_t* got) {
    /* A reply written before the read must not wait in the buffer while this read blocks. */
    byn_stdout_flush();
    int64_t n = len > 0 ? byn_stdin_drain(ptr, len) : 0; /* T104: what a line read took ahead comes first */
    if (len > 0 && n == 0) {
#ifdef _WIN32
        /* Blocking even in a fiber, as on POSIX; through the reader thread once it runs (T105). */
        uint32_t st = byn_stdin_read_fd(false, ptr, len, &n);
        if (st) return st;
#else
        size_t want = len > SSIZE_MAX ? (size_t)SSIZE_MAX : (size_t)len;
        do n = read(0, ptr, want);
        while (n < 0 && errno == EINTR);
        if (n < 0) return byn_io_error(errno);
#endif
    }
    if (got) *got = n;
    return 0;
}

uint32_t byn_io_write_file(byn_str path, const uint8_t* ptr, int64_t len) {
    FILE* f = byn_io_open(path, "wb");
    if (!f) return byn_io_error(errno);
    size_t put = len > 0 ? fwrite(ptr, 1, (size_t)len, f) : 0;
    bool failed = (int64_t)put != len;
    int e = errno;
    if (fclose(f) != 0 && !failed) failed = true, e = errno;
    if (failed) return byn_io_error(e);
    return 0;
}

/* Growable bytes from malloc: process output is drained before `alloc` sees it. */
typedef struct byn_bytes {
    uint8_t* ptr;
    int64_t len;
    int64_t cap;
} byn_bytes;

static void byn_bytes_reserve(byn_bytes* b, int64_t more) {
    if (b->len + more <= b->cap) return;
    int64_t grown = b->cap < 4096 ? 4096 : b->cap * 2;
    while (grown < b->len + more) grown *= 2;
    uint8_t* p = (uint8_t*)realloc(b->ptr, (size_t)grown);
    if (!p) byn_panic("out of memory", NULL, 0);
    b->ptr = p;
    b->cap = grown;
}

static int byn_str_order(const void* a, const void* b) {
    const byn_str* x = (const byn_str*)a;
    const byn_str* y = (const byn_str*)b;
    int64_t n = x->len < y->len ? x->len : y->len;
    int c = n > 0 ? memcmp(x->ptr, y->ptr, (size_t)n) : 0;
    if (c != 0) return c;
    return x->len < y->len ? -1 : x->len > y->len;
}

/* Copies an entry name into `alloc` and appends it to the list; false if it is not UTF-8. */
static bool byn_list_dir_add(byn_str** ptr, int64_t* len, int64_t* cap, const char* name, int64_t n, byn_alloc* alloc) {
    if (!byn_utf8_valid((const uint8_t*)name, n)) return false;
    byn_list_reserve((void**)ptr, cap, *len + 1, (int64_t)sizeof(byn_str), alloc);
    (*ptr)[(*len)++] = byn_str_copy((byn_str){(const uint8_t*)name, n}, alloc);
    return true;
}

#ifdef _WIN32
/* A UTF-8 string as a NUL-terminated wide string from malloc. */
static wchar_t* byn_wide(const uint8_t* p, int64_t n) {
    int wn = n > 0 ? MultiByteToWideChar(CP_UTF8, 0, (const char*)p, (int)n, NULL, 0) : 0;
    wchar_t* w = (wchar_t*)malloc(sizeof(wchar_t) * (size_t)(wn + 1));
    if (!w) byn_panic("out of memory", NULL, 0);
    if (wn > 0) MultiByteToWideChar(CP_UTF8, 0, (const char*)p, (int)n, w, wn);
    w[wn] = 0;
    return w;
}

/* With BAYAN_IO_TRACE naming a file, appends `<site> <Win32 code> <pid>` to it for an error the runtime reports as
 * BYN_IO_OTHER (spec 019 T41b); a trace that cannot be written is dropped. The thread's last error is kept. */
static void byn_io_trace(const char* site, DWORD e) {
    DWORD keep = GetLastError();
    wchar_t path[1024];
    DWORD n = GetEnvironmentVariableW(L"BAYAN_IO_TRACE", path, 1024);
    if (n > 0 && n < 1024) {
        HANDLE h = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            char line[96];
            int len = snprintf(line, sizeof line, "%s %lu %lu\n", site, (unsigned long)e, (unsigned long)GetCurrentProcessId());
            DWORD wrote;
            if (len > 0 && len < (int)sizeof line) WriteFile(h, line, (DWORD)len, &wrote, NULL);
            CloseHandle(h);
        }
    }
    SetLastError(keep);
}

static uint32_t byn_win_error(DWORD e) {
    switch (e) {
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND:
    case ERROR_INVALID_NAME:
    case ERROR_BAD_PATHNAME: return BYN_IO_NOT_FOUND;
    case ERROR_ACCESS_DENIED: return BYN_IO_PERMISSION_DENIED;
    case ERROR_DIRECTORY: return BYN_IO_NOT_A_DIRECTORY;
    default: byn_io_trace("win_error", e); return BYN_IO_OTHER;
    }
}
#else
/* A path as a NUL-terminated string from malloc, or NULL if it holds a NUL byte. */
static char* byn_cstr(byn_str s) {
    if (memchr(s.ptr, 0, (size_t)s.len)) return NULL;
    char* c = (char*)malloc((size_t)s.len + 1);
    if (!c) byn_panic("out of memory", NULL, 0);
    memcpy(c, s.ptr, (size_t)s.len);
    c[s.len] = 0;
    return c;
}
#endif

#ifndef _WIN32
/* The bytes of an environment value as .NET decodes them: each well-formed sequence cut short, each lone invalid byte, and each lead
   with an out-of-range second byte, is one U+FFFD (measured against live .NET in StdEnvTests; `byn_utf8_decode_replace` skips the continuation bytes
   a lead byte expects instead). */
static byn_str byn_env_decode(const uint8_t* p, int64_t n, byn_alloc* to) {
    uint8_t* out = n == 0 ? NULL : to->resize(to, NULL, 0, n * 3);
    int64_t len = 0, i = 0;
    while (i < n) {
        uint8_t c = p[i];
        int need = c >= 0xC2 && c <= 0xDF ? 1 : c >= 0xE0 && c <= 0xEF ? 2 : c >= 0xF0 && c <= 0xF4 ? 3 : 0;
        uint8_t lo = 0x80, hi = 0xBF;
        if (c == 0xE0) lo = 0xA0;
        else if (c == 0xED) hi = 0x9F;
        else if (c == 0xF0) lo = 0x90;
        else if (c == 0xF4) hi = 0x8F;
        int64_t j = i + 1;
        int k = 0;
        for (; k < need && j < n && p[j] >= lo && p[j] <= hi; k++, j++) lo = 0x80, hi = 0xBF;
        /* A second byte that is a continuation but out of range (overlong, surrogate, past U+10FFFF) goes with its lead, as in .NET. */
        int skip = need > 0 && k == 0 && j < n && (p[j] & 0xC0) == 0x80;
        if (skip) j++;
        if (!skip && (c < 0x80 || (need > 0 && k == need))) {
            memcpy(out + len, p + i, (size_t)(j - i));
            len += j - i;
        } else {
            out[len++] = 0xEF, out[len++] = 0xBF, out[len++] = 0xBD;
        }
        i = j;
    }
    if (out) out = to->resize(to, out, n * 3, len);
    return (byn_str){out, len};
}
#endif

/* `BAYAN_TEST_RUN_ID` belongs to the test runner (decision 2026-12-03-015): `Env.get` never finds it, only `Test.tempDir` reads it.
   The name as the lookup would see it: up to a NUL, and on Windows in any ASCII case. */
static bool byn_env_hidden(byn_str name) {
    static const char hidden[] = "BAYAN_TEST_RUN_ID";
    int64_t n = 0;
    while (n < name.len && name.ptr[n] != 0) n++;
    if (n != (int64_t)sizeof hidden - 1) return false;
    for (int64_t i = 0; i < n; i++) {
        uint8_t c = name.ptr[i];
#ifdef _WIN32
        if (c >= 'a' && c <= 'z') c = (uint8_t)(c - 'a' + 'A');
#endif
        if (c != (uint8_t)hidden[i]) return false;
    }
    return true;
}

bool byn_env_get(byn_str name, byn_str* out, byn_alloc* to) {
    if (byn_env_hidden(name)) return false;
#ifdef _WIN32
    wchar_t* w = byn_wide(name.ptr, name.len);
    DWORD n = 128;
    wchar_t* v = NULL;
    DWORD got = 0;
    /* As .NET: grow the buffer while the value does not fit. */
    for (;;) {
        v = (wchar_t*)malloc(sizeof(wchar_t) * (size_t)n);
        if (!v) byn_panic("out of memory", NULL, 0);
        SetLastError(ERROR_SUCCESS);
        got = GetEnvironmentVariableW(w, v, n);
        if (got == 0 && GetLastError() == ERROR_ENVVAR_NOT_FOUND) {
            free(v);
            free(w);
            return false;
        }
        if (got < n) break;
        free(v);
        n = got;
    }
    free(w);
    int un = got > 0 ? WideCharToMultiByte(CP_UTF8, 0, v, (int)got, NULL, 0, NULL, NULL) : 0;
    char* u = (char*)malloc((size_t)un + 1);
    if (!u) byn_panic("out of memory", NULL, 0);
    if (un > 0) WideCharToMultiByte(CP_UTF8, 0, v, (int)got, u, un, NULL, NULL);
    free(v);
    *out = byn_utf8_decode_replace((const uint8_t*)u, un, to);
    free(u);
    return true;
#else
    /* .NET passes the name as a C string, so a NUL ends it; a name with `=` is never found. */
    const uint8_t* nul = name.len > 0 ? memchr(name.ptr, 0, (size_t)name.len) : NULL;
    if (nul) name.len = nul - name.ptr;
    if (name.len > 0 && memchr(name.ptr, '=', (size_t)name.len)) return false;
    char* c = byn_cstr(name);
    const char* v = getenv(c);
    free(c);
    if (!v) return false;
    *out = byn_env_decode((const uint8_t*)v, (int64_t)strlen(v), to);
    return true;
#endif
}

/* As .NET `File.Exists`: an empty path, a NUL, a path (made full as `Path.GetFullPath`) ending in a separator, a missing entry and a directory give false; a dangling symlink gives true on POSIX. */
bool byn_fs_file_exists(byn_str path) {
    if (byn_path_effectively_empty(path) || (path.len > 0 && memchr(path.ptr, 0, (size_t)path.len))) return false;
    byn_path_buf f = byn_path_full(path, "Fs.fileExists", NULL, 0);
    bool found = false;
    if (f.n > 0 && !byn_path_sep(f.p[f.n - 1])) {
#ifdef _WIN32
        wchar_t* w = byn_path_wide_of(f.p, f.n);
        size_t wn = wcslen(w);
        /* As .NET `EnsureExtendedPrefixIfNeeded`: a full path of 260 or more chars gets `\\?\` (`\\?\UNC\` for `\\server\share`). */
        if (wn >= 260 && !byn_path_extended((const uint8_t*)f.p, f.n) && !(wn >= 4 && w[0] == L'\\' && w[1] == L'\\' && w[2] == L'.' && w[3] == L'\\')) {
            bool unc = wn >= 2 && w[0] == L'\\' && w[1] == L'\\';
            const wchar_t* prefix = unc ? L"\\\\?\\UNC\\" : L"\\\\?\\";
            size_t pn = wcslen(prefix);
            wchar_t* x = (wchar_t*)malloc(sizeof(wchar_t) * (wn + pn + 1));
            if (!x) byn_panic("out of memory", NULL, 0);
            wcscpy(x, prefix);
            wcscpy(x + pn, unc ? w + 2 : w);
            free(w);
            w = x;
        }
        DWORD attrs = GetFileAttributesW(w);
        /* As .NET `FillAttributeInfo`: a sharing violation falls back to the directory listing's attributes. */
        if (attrs == INVALID_FILE_ATTRIBUTES && GetLastError() == ERROR_SHARING_VIOLATION) {
            WIN32_FIND_DATAW fd;
            HANDLE h = FindFirstFileW(w, &fd);
            if (h != INVALID_HANDLE_VALUE) {
                attrs = fd.dwFileAttributes;
                FindClose(h);
            }
        }
        found = attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY);
        free(w);
#else
        char* c = byn_cstr((byn_str){f.p, f.n});
        struct stat st;
        /* As .NET: a link whose target is missing is still an entry, and not a directory. */
        found = (stat(c, &st) == 0 || lstat(c, &st) == 0) && (st.st_mode & S_IFMT) != S_IFDIR;
        free(c);
#endif
    }
    free(f.p);
    return found;
}

uint32_t byn_io_list_dir(byn_str path, byn_str** ptr, int64_t* len, byn_alloc* alloc) {
    byn_str* names = NULL;
    int64_t n = 0;
    int64_t cap = 0;
    if (memchr(path.ptr, 0, (size_t)path.len)) return BYN_IO_NOT_FOUND;
#ifdef _WIN32
    wchar_t* wpath = byn_wide(path.ptr, path.len);
    DWORD attrs = GetFileAttributesW(wpath);
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        free(wpath);
        return byn_win_error(GetLastError());
    }
    if (!(attrs & FILE_ATTRIBUTE_DIRECTORY)) {
        free(wpath);
        return BYN_IO_NOT_A_DIRECTORY;
    }
    size_t wn = wcslen(wpath);
    wchar_t* pattern = (wchar_t*)malloc(sizeof(wchar_t) * (wn + 3));
    if (!pattern) byn_panic("out of memory", NULL, 0);
    memcpy(pattern, wpath, sizeof(wchar_t) * wn);
    if (wn > 0 && wpath[wn - 1] != L'\\' && wpath[wn - 1] != L'/') pattern[wn++] = L'\\';
    pattern[wn++] = L'*';
    pattern[wn] = 0;
    free(wpath);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    free(pattern);
    if (h == INVALID_HANDLE_VALUE) {
        DWORD e = GetLastError();
        if (e != ERROR_FILE_NOT_FOUND) return byn_win_error(e);
    } else {
        uint32_t err = 0;
        do {
            const wchar_t* w = fd.cFileName;
            if (wcscmp(w, L".") == 0 || wcscmp(w, L"..") == 0) continue;
            char name[MAX_PATH * 4];
            int un = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, w, -1, name, (int)sizeof name, NULL, NULL);
            if (un <= 0 || !byn_list_dir_add(&names, &n, &cap, name, un - 1, alloc)) {
                err = BYN_IO_INVALID_UTF8;
                break;
            }
        } while (FindNextFileW(h, &fd));
        DWORD e = GetLastError();
        FindClose(h);
        if (err != 0) return err;
        if (e != ERROR_NO_MORE_FILES) return byn_win_error(e);
    }
#else
    char* cpath = byn_cstr(path);
    DIR* d = opendir(cpath);
    int e = errno;
    free(cpath);
    if (!d) return byn_io_error(e);
    for (;;) {
        errno = 0;
        struct dirent* ent = readdir(d);
        if (!ent) {
            e = errno;
            break;
        }
        const char* name = ent->d_name;
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
        if (!byn_list_dir_add(&names, &n, &cap, name, (int64_t)strlen(name), alloc)) {
            closedir(d);
            return BYN_IO_INVALID_UTF8;
        }
    }
    closedir(d);
    if (e != 0) return byn_io_error(e);
#endif
    if (n > 1) qsort(names, (size_t)n, sizeof(byn_str), byn_str_order);
    *ptr = names;
    *len = n;
    return 0;
}

uint32_t byn_io_remove(byn_str path) {
    if (byn_path_effectively_empty(path) || memchr(path.ptr, 0, (size_t)path.len)) return BYN_IO_NOT_FOUND;
#ifdef _WIN32
    /* As .NET `File.Delete`: `Path.GetFullPath`, then DeleteFileW; a missing file is not an error, a missing directory is. */
    byn_path_buf f = byn_path_full(path, "Io.remove", NULL, 0);
    wchar_t* wpath = byn_wide(f.p, f.n);
    free(f.p);
    BOOL ok = DeleteFileW(wpath);
    DWORD e = ok ? 0 : GetLastError();
    free(wpath);
    if (ok || e == ERROR_FILE_NOT_FOUND) return 0;
    return byn_win_error(e);
#else
    /* As .NET: the path is made full (`.` and `..` resolved) before it is deleted. */
    byn_path_buf f = byn_path_full(path, "Io.remove", NULL, 0);
    char* cpath = byn_cstr((byn_str){f.p, f.n});
    int rc = unlink(cpath);
    int e = errno;
    free(cpath);
    if (rc == 0) {
        free(f.p);
        return 0;
    }
    if (e == ENOENT) {
        /* A missing file is not an error, but a missing directory is. */
        int64_t i = f.n;
        while (i > 0 && !byn_path_sep(f.p[i - 1])) i--;
        bool missing = false;
        if (i > 0) {
            char* d = byn_cstr((byn_str){f.p, i > 1 ? i - 1 : i});
            struct stat st;
            missing = stat(d, &st) != 0 || (st.st_mode & S_IFMT) != S_IFDIR;
            free(d);
        }
        free(f.p);
        return missing ? BYN_IO_NOT_FOUND : 0;
    }
    if (e == EROFS) {
        /* As .NET's Unix `DeleteFile` (dotnet/runtime#22382): on a read-only file system a path that does not exist (stat
         * fails and lstat fails with ENOENT, as `FileExists` falls back to LStat, trailing separators trimmed) is no
         * error. A dangling symbolic link exists: its EROFS stands. */
        int64_t n = f.n;
        while (n > 1 && byn_path_sep(f.p[n - 1])) n--;
        char* t = byn_cstr((byn_str){f.p, n});
        struct stat st;
        bool gone = stat(t, &st) != 0 && lstat(t, &st) != 0 && errno == ENOENT;
        free(t);
        if (gone) {
            free(f.p);
            return 0;
        }
    }
    free(f.p);
    if (e == EISDIR) return BYN_IO_PERMISSION_DENIED;
    return byn_io_error(e);
#endif
}

#ifndef _WIN32
/* `mkdir` with the missing parents made first; 0 or the errno. An existing directory is not an error, an existing file is. */
static int byn_mkdir_all(char* p, int64_t n) {
    if (mkdir(p, 0777) == 0) return 0;
    int e = errno;
    struct stat st;
    if (e == EEXIST) return stat(p, &st) == 0 && (st.st_mode & S_IFMT) == S_IFDIR ? 0 : EEXIST;
    if (e != ENOENT) return e;
    int64_t i = n;
    while (i > 0 && p[i - 1] != '/') i--;
    if (i <= 1) return e;
    p[i - 1] = 0;
    int r = byn_mkdir_all(p, i - 1);
    p[i - 1] = '/';
    if (r != 0) return r;
    if (mkdir(p, 0777) == 0) return 0;
    e = errno;
    return e == EEXIST && stat(p, &st) == 0 && (st.st_mode & S_IFMT) == S_IFDIR ? 0 : e;
}
#endif

uint32_t byn_io_create_directory(byn_str path) {
    if (byn_path_effectively_empty(path) || memchr(path.ptr, 0, (size_t)path.len)) return BYN_IO_NOT_FOUND;
    /* As .NET: the full path without its trailing separators. */
    byn_path_buf f = byn_path_full(path, "Io.createDirectory", NULL, 0);
    while (f.n > 1 && byn_path_sep(f.p[f.n - 1])) f.n--;
#ifdef _WIN32
    /* .NET starts after `Path.GetPathRoot`: `C:\`, `\\?\C:\` or `\\server\share\`, so the walk never creates a root. */
    wchar_t* wroot = byn_wide(f.p, byn_path_root_length(f.p, f.n));
    size_t root = wcslen(wroot);
    free(wroot);
    wchar_t* w = byn_wide(f.p, f.n);
    free(f.p);
    size_t wn = wcslen(w);
    uint32_t result = 0;
    for (size_t i = root; i <= wn && result == 0; i++) {
        if (i < wn && w[i] != L'\\' && w[i] != L'/') continue;
        wchar_t keep = w[i];
        w[i] = 0;
        if (!CreateDirectoryW(w, NULL)) {
            DWORD e = GetLastError();
            DWORD attrs = e == ERROR_ALREADY_EXISTS ? GetFileAttributesW(w) : INVALID_FILE_ATTRIBUTES;
            if (attrs == INVALID_FILE_ATTRIBUTES || !(attrs & FILE_ATTRIBUTE_DIRECTORY)) result = e == ERROR_ALREADY_EXISTS ? BYN_IO_OTHER : byn_win_error(e);
        }
        w[i] = keep;
    }
    free(w);
    return result;
#else
    char* cpath = byn_cstr((byn_str){f.p, f.n});
    free(f.p);
    int e = byn_mkdir_all(cpath, (int64_t)strlen(cpath));
    free(cpath);
    return e == 0 ? 0 : byn_io_error(e);
#endif
}

uint32_t byn_io_remove_directory(byn_str path) {
    if (byn_path_effectively_empty(path) || memchr(path.ptr, 0, (size_t)path.len)) return BYN_IO_NOT_FOUND;
#ifdef _WIN32
    wchar_t* wpath = byn_wide(path.ptr, path.len);
    BOOL ok = RemoveDirectoryW(wpath);
    DWORD e = ok ? 0 : GetLastError();
    free(wpath);
    return ok ? 0 : byn_win_error(e);
#else
    /* As .NET: the path is made full first, and a symlink to a directory is unlinked. */
    byn_path_buf f = byn_path_full(path, "Io.removeDirectory", NULL, 0);
    char* cpath = byn_cstr((byn_str){f.p, f.n});
    free(f.p);
    int rc = rmdir(cpath);
    int e = errno;
    struct stat st;
    if (rc != 0 && e == ENOTDIR && lstat(cpath, &st) == 0 && (st.st_mode & S_IFMT) == S_IFLNK && stat(cpath, &st) == 0 && (st.st_mode & S_IFMT) == S_IFDIR) {
        rc = unlink(cpath);
        e = errno;
    }
    free(cpath);
    return rc == 0 ? 0 : byn_io_error(e);
#endif
}

/* ── Fs: rename, copy, write times, realPath ─────────────────────────────── */

/* Whether a path holds a NUL byte: such a path fails `invalidInput` before any call is made. */
static bool byn_has_nul(byn_str s) {
    return s.len > 0 && memchr(s.ptr, 0, (size_t)s.len) != NULL;
}

#ifdef _WIN32
/* 100 ns ticks from 1601-01-01 to 1970-01-01. */
#define BYN_FILETIME_EPOCH ((int64_t)116444736000000000)

/* A handle to `path`, a file or a directory, opened for `access`; INVALID_HANDLE_VALUE, with the error kept for GetLastError, on failure. */
static HANDLE byn_fs_handle(byn_str path, DWORD access) {
    wchar_t* w = byn_wide(path.ptr, path.len);
    HANDLE h = CreateFileW(w, access, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    DWORD e = h == INVALID_HANDLE_VALUE ? GetLastError() : 0;
    free(w);
    if (h == INVALID_HANDLE_VALUE) SetLastError(e);
    return h;
}

/* Closes `h`: `r`, or the close's error when `r` is 0 and the close fails. */
static uint32_t byn_fs_close(HANDLE h, uint32_t r) {
    if (!CloseHandle(h) && r == 0) return byn_win_error(GetLastError());
    return r;
}
#endif

uint32_t byn_fs_rename(byn_str path, byn_str dest) {
    if (byn_has_nul(path) || byn_has_nul(dest)) return BYN_IO_INVALID_INPUT;
#ifdef _WIN32
    wchar_t* wfrom = byn_wide(path.ptr, path.len);
    wchar_t* wto = byn_wide(dest.ptr, dest.len);
    BOOL ok = MoveFileExW(wfrom, wto, MOVEFILE_REPLACE_EXISTING);
    DWORD e = ok ? 0 : GetLastError();
    free(wfrom);
    free(wto);
    if (ok) return 0;
    return e == ERROR_NOT_SAME_DEVICE ? BYN_IO_CROSS_DEVICE : byn_win_error(e);
#else
    char* from = byn_cstr(path);
    char* to = byn_cstr(dest);
    int rc = rename(from, to);
    int e = rc == 0 ? 0 : errno;
    free(from);
    free(to);
    if (rc == 0) return 0;
    return e == EXDEV ? BYN_IO_CROSS_DEVICE : byn_io_error(e);
#endif
}

#ifndef _WIN32
/* Copies the open file `in` (`st` its stat) to `to`, then gives `to` the permission bits of `st`: 0 or an `IoError` code. */
static uint32_t byn_fs_copy_to(int in, const struct stat* st, const char* to) {
    int out = open(to, O_WRONLY | O_CREAT | O_CLOEXEC, 0600);
    if (out < 0) return byn_io_error(errno);
    struct stat dst;
    int e = 0;
    if (fstat(out, &dst) != 0) {
        e = errno;
    } else if (dst.st_dev == st->st_dev && dst.st_ino == st->st_ino) {
        /* The same file by identity, whatever the spelling: truncating it would empty the source. */
        if (close(out) != 0) return byn_io_error(errno);
        return BYN_IO_INVALID_INPUT;
    } else if (ftruncate(out, 0) != 0) {
        e = errno;
    }
    uint8_t buf[65536];
    while (e == 0) {
        ssize_t n = read(in, buf, sizeof buf);
        if (n < 0) {
            if (errno != EINTR) e = errno;
            continue;
        }
        if (n == 0) break;
        for (ssize_t done = 0; done < n && e == 0;) {
            ssize_t w = write(out, buf + done, (size_t)(n - done));
            if (w >= 0) done += w;
            else if (errno != EINTR) e = errno;
        }
    }
    if (e == 0 && fchmod(out, st->st_mode & 07777) != 0) e = errno;
    if (close(out) != 0 && e == 0) e = errno;
    return e == 0 ? 0 : byn_io_error(e);
}
#endif

uint32_t byn_fs_copy(byn_str path, byn_str dest) {
    if (byn_has_nul(path) || byn_has_nul(dest)) return BYN_IO_INVALID_INPUT;
#ifdef _WIN32
    HANDLE in = byn_fs_handle(path, FILE_READ_ATTRIBUTES);
    if (in == INVALID_HANDLE_VALUE) return byn_win_error(GetLastError());
    BY_HANDLE_FILE_INFORMATION src;
    if (!GetFileInformationByHandle(in, &src)) return byn_fs_close(in, byn_win_error(GetLastError()));
    uint32_t r = (src.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? BYN_IO_IS_DIRECTORY : 0;
    if (r == 0) {
        HANDLE out = byn_fs_handle(dest, FILE_READ_ATTRIBUTES);
        if (out != INVALID_HANDLE_VALUE) {
            BY_HANDLE_FILE_INFORMATION dst;
            if (!GetFileInformationByHandle(out, &dst)) r = byn_win_error(GetLastError());
            /* The same file by identity, whatever the spelling. */
            else if (dst.dwVolumeSerialNumber == src.dwVolumeSerialNumber && dst.nFileIndexHigh == src.nFileIndexHigh && dst.nFileIndexLow == src.nFileIndexLow) r = BYN_IO_INVALID_INPUT;
            r = byn_fs_close(out, r);
        } else {
            DWORD e = GetLastError();
            /* A missing destination is created by the copy, which reports a missing directory itself. */
            if (e != ERROR_FILE_NOT_FOUND && e != ERROR_PATH_NOT_FOUND) r = byn_win_error(e);
        }
    }
    r = byn_fs_close(in, r);
    if (r != 0) return r;
    wchar_t* wfrom = byn_wide(path.ptr, path.len);
    wchar_t* wto = byn_wide(dest.ptr, dest.len);
    BOOL ok = CopyFileW(wfrom, wto, FALSE);
    DWORD e = ok ? 0 : GetLastError();
    free(wfrom);
    free(wto);
    if (!ok) return byn_win_error(e);
    /* `CopyFileW` keeps the source's write time; a copy is new, as on POSIX. */
    HANDLE h = byn_fs_handle(dest, FILE_WRITE_ATTRIBUTES);
    if (h == INVALID_HANDLE_VALUE) return byn_win_error(GetLastError());
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    if (!SetFileTime(h, NULL, NULL, &now)) return byn_fs_close(h, byn_win_error(GetLastError()));
    return byn_fs_close(h, 0);
#else
    char* from = byn_cstr(path);
    char* to = byn_cstr(dest);
    uint32_t r;
    int in = open(from, O_RDONLY | O_CLOEXEC);
    if (in < 0) {
        r = byn_io_error(errno);
    } else {
        struct stat st;
        if (fstat(in, &st) != 0) r = byn_io_error(errno);
        /* Files only. */
        else if ((st.st_mode & S_IFMT) == S_IFDIR) r = BYN_IO_IS_DIRECTORY;
        else r = byn_fs_copy_to(in, &st, to);
        if (close(in) != 0 && r == 0) r = byn_io_error(errno);
    }
    free(from);
    free(to);
    return r;
#endif
}

uint32_t byn_fs_modified(byn_str path, byn_time* out) {
    if (byn_has_nul(path)) return BYN_IO_INVALID_INPUT;
#ifdef _WIN32
    HANDLE h = byn_fs_handle(path, FILE_READ_ATTRIBUTES);
    if (h == INVALID_HANDLE_VALUE) return byn_win_error(GetLastError());
    FILETIME ft;
    if (!GetFileTime(h, NULL, NULL, &ft)) return byn_fs_close(h, byn_win_error(GetLastError()));
    uint32_t r = byn_fs_close(h, 0);
    int64_t ticks = (int64_t)(((uint64_t)ft.dwHighDateTime << 32) | ft.dwLowDateTime);
    if (r == 0 && out) out->nanos = (ticks - BYN_FILETIME_EPOCH) * 100;
    return r;
#else
    char* c = byn_cstr(path);
    struct stat st;
    int rc = stat(c, &st);
    int e = rc == 0 ? 0 : errno;
    free(c);
    if (rc != 0) return byn_io_error(e);
#ifdef __APPLE__
    /* Under _POSIX_C_SOURCE Darwin names the parts `st_mtime` and `st_mtimensec`, not `st_mtimespec`. */
    int64_t sec = st.st_mtime, nsec = st.st_mtimensec;
#else
    int64_t sec = st.st_mtim.tv_sec, nsec = st.st_mtim.tv_nsec;
#endif
    if (out) out->nanos = sec * 1000000000 + nsec;
    return 0;
#endif
}

uint32_t byn_fs_size(byn_str path, int64_t* out) {
    if (byn_has_nul(path)) return BYN_IO_INVALID_INPUT;
#ifdef _WIN32
    wchar_t* w = byn_wide(path.ptr, path.len);
    WIN32_FILE_ATTRIBUTE_DATA a;
    BOOL ok = GetFileAttributesExW(w, GetFileExInfoStandard, &a);
    DWORD e = ok ? 0 : GetLastError();
    free(w);
    if (!ok) return byn_win_error(e);
    if (out) *out = (int64_t)(((uint64_t)a.nFileSizeHigh << 32) | a.nFileSizeLow);
    return 0;
#else
    char* c = byn_cstr(path);
    struct stat st;
    int rc = stat(c, &st);
    int e = rc == 0 ? 0 : errno;
    free(c);
    if (rc != 0) return byn_io_error(e);
    if (out) *out = (int64_t)st.st_size;
    return 0;
#endif
}

uint32_t byn_fs_set_modified(byn_str path, byn_time t) {
    if (byn_has_nul(path)) return BYN_IO_INVALID_INPUT;
    /* Floored, so a time before 1970 keeps a non-negative part below the second. */
    int64_t sec = t.nanos / 1000000000;
    int64_t nsec = t.nanos % 1000000000;
    if (nsec < 0) {
        sec--;
        nsec += 1000000000;
    }
#ifdef _WIN32
    /* FILETIME counts 100 ns ticks from 1601; an earlier time has no FILETIME. */
    if (sec < -BYN_FILETIME_EPOCH / 10000000) return BYN_IO_INVALID_INPUT;
    int64_t ticks = sec * 10000000 + nsec / 100 + BYN_FILETIME_EPOCH;
    FILETIME ft = {(DWORD)((uint64_t)ticks & 0xFFFFFFFFu), (DWORD)((uint64_t)ticks >> 32)};
    HANDLE h = byn_fs_handle(path, FILE_WRITE_ATTRIBUTES);
    if (h == INVALID_HANDLE_VALUE) return byn_win_error(GetLastError());
    if (!SetFileTime(h, NULL, NULL, &ft)) return byn_fs_close(h, byn_win_error(GetLastError()));
    return byn_fs_close(h, 0);
#else
    char* c = byn_cstr(path);
    struct timespec ts[2] = {{0, UTIME_OMIT}, {(time_t)sec, (long)nsec}};
    int rc = utimensat(AT_FDCWD, c, ts, 0);
    int e = rc == 0 ? 0 : errno;
    free(c);
    return rc == 0 ? 0 : byn_io_error(e);
#endif
}

uint32_t byn_fs_real_path(byn_str path, byn_str* out, byn_alloc* alloc) {
    if (byn_has_nul(path)) return BYN_IO_INVALID_INPUT;
#ifdef _WIN32
    HANDLE h = byn_fs_handle(path, 0);
    if (h == INVALID_HANDLE_VALUE) return byn_win_error(GetLastError());
    DWORD n = GetFinalPathNameByHandleW(h, NULL, 0, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (n == 0) return byn_fs_close(h, byn_win_error(GetLastError()));
    wchar_t* w = (wchar_t*)malloc(sizeof(wchar_t) * n);
    if (!w) byn_panic("out of memory", NULL, 0);
    DWORD got = GetFinalPathNameByHandleW(h, w, n, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    uint32_t r = byn_fs_close(h, got == 0 ? byn_win_error(GetLastError()) : got >= n ? BYN_IO_OTHER : 0);
    /* `\\?\C:\x` is `C:\x`, and `\\?\UNC\server\share` is `\\server\share`. */
    const wchar_t* p = w;
    if (r == 0 && got >= 4 && w[0] == L'\\' && w[1] == L'\\' && w[2] == L'?' && w[3] == L'\\') {
        if (got >= 8 && w[4] == L'U' && w[5] == L'N' && w[6] == L'C' && w[7] == L'\\') {
            w[6] = L'\\';
            p = w + 6;
        } else {
            p = w + 4;
        }
    }
    int len = r == 0 ? WideCharToMultiByte(CP_UTF8, 0, p, -1, NULL, 0, NULL, NULL) : 0;
    if (r == 0 && len <= 0) r = byn_win_error(GetLastError());
    char* s = r == 0 ? (char*)malloc((size_t)len) : NULL;
    if (r == 0 && !s) byn_panic("out of memory", NULL, 0);
    if (r == 0 && WideCharToMultiByte(CP_UTF8, 0, p, -1, s, len, NULL, NULL) != len) r = byn_win_error(GetLastError());
    free(w);
    if (r == 0 && out) *out = byn_str_copy((byn_str){(const uint8_t*)s, len - 1}, alloc);
    free(s);
    return r;
#else
    char* c = byn_cstr(path);
    char* resolved = realpath(c, NULL);
    int e = resolved ? 0 : errno;
    free(c);
    if (!resolved) return byn_io_error(e);
    if (!byn_utf8_valid((const uint8_t*)resolved, (int64_t)strlen(resolved))) {
        free(resolved);
        return BYN_IO_INVALID_UTF8;
    }
    if (out) *out = byn_str_copy((byn_str){(const uint8_t*)resolved, (int64_t)strlen(resolved)}, alloc);
    free(resolved);
    return 0;
#endif
}

bool byn_rt_executable_path(byn_str* out, byn_alloc* alloc) {
#ifdef _WIN32
    /* GetModuleFileNameW fills the whole buffer when the path is cut short, so grow until it does not. */
    DWORD n = 260;
    wchar_t* w = NULL;
    DWORD got = 0;
    for (;;) {
        w = (wchar_t*)malloc(sizeof(wchar_t) * (size_t)n);
        if (!w) byn_panic("out of memory", NULL, 0);
        got = GetModuleFileNameW(NULL, w, n);
        if (got == 0) {
            free(w);
            return false;
        }
        if (got < n) break;
        free(w);
        if (n >= 32768) return false;
        n *= 2;
    }
    int un = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, w, (int)got, NULL, 0, NULL, NULL);
    char* u = un > 0 ? (char*)malloc((size_t)un) : NULL;
    if (un > 0 && !u) byn_panic("out of memory", NULL, 0);
    bool ok = un > 0 && WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, w, (int)got, u, un, NULL, NULL) == un;
    free(w);
    if (ok && out) *out = byn_str_copy((byn_str){(const uint8_t*)u, un}, alloc);
    free(u);
    return ok;
#else
    char* resolved = NULL;
#ifdef __APPLE__
    uint32_t n = 0;
    _NSGetExecutablePath(NULL, &n);
    char* raw = (char*)malloc((size_t)n + 1);
    if (!raw) byn_panic("out of memory", NULL, 0);
    if (_NSGetExecutablePath(raw, &n) == 0) resolved = realpath(raw, NULL);
    free(raw);
#else
    size_t n = 256;
    for (;;) {
        char* raw = (char*)malloc(n);
        if (!raw) byn_panic("out of memory", NULL, 0);
        ssize_t got = readlink("/proc/self/exe", raw, n);
        if (got < 0) {
            free(raw);
            return false;
        }
        if ((size_t)got < n) {
            raw[got] = 0;
            resolved = raw;
            break;
        }
        free(raw);
        n *= 2;
    }
#endif
    if (!resolved) return false;
    int64_t len = (int64_t)strlen(resolved);
    bool ok = len > 0 && resolved[0] == '/' && byn_utf8_valid((const uint8_t*)resolved, len);
    if (ok && out) *out = byn_str_copy((byn_str){(const uint8_t*)resolved, len}, alloc);
    free(resolved);
    return ok;
#endif
}

int64_t byn_rt_cpu_count(void) {
#ifdef _WIN32
    int64_t n = (int64_t)GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
#else
    int64_t n = (int64_t)sysconf(_SC_NPROCESSORS_ONLN);
#endif
    return n < 1 ? 1 : n;
}

bool byn_rt_create_exclusive(byn_str path) {
    if (byn_has_nul(path)) return false;
#ifdef _WIN32
    wchar_t* w = byn_wide(path.ptr, path.len);
    HANDLE h = CreateFileW(w, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    free(w);
    if (h == INVALID_HANDLE_VALUE) return false;
    CloseHandle(h);
    return true;
#else
    char* c = byn_cstr(path);
    int fd = open(c, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0666);
    free(c);
    if (fd < 0) return false;
    close(fd);
    return true;
#endif
}

bool byn_rt_flock_holds_on(int64_t f_type) {
    switch (f_type) {
        case 0xEF53:     /* ext2, ext3, ext4 */
        case 0x01021994: /* tmpfs */
        case 0x858458F6: /* ramfs */
        case 0x9123683E: /* btrfs */
        case 0x58465342: /* xfs */
        case 0xF2F52010: /* f2fs */
        case 0x2FC12FC1: /* zfs */
        case 0x794C7630: /* overlayfs */
            return true;
        default:
            return false;
    }
}

int byn_rt_lock_file(byn_str path, bool wait) {
#ifdef _WIN32
    (void)path;
    (void)wait;
    return BYN_LOCK_NOT_HOLDING;
#else
    if (byn_has_nul(path)) return BYN_LOCK_NOT_HOLDING;
    char* c = byn_cstr(path);
    int fd = open(c, O_RDWR | O_CREAT | O_CLOEXEC, 0666);
    free(c);
    if (fd < 0) return BYN_LOCK_NOT_HOLDING;
#ifdef __linux__
    struct statfs fs;
    if (fstatfs(fd, &fs) != 0 || !byn_rt_flock_holds_on((int64_t)(uint32_t)fs.f_type)) { /* magics are 32-bit; f_type may be a signed long */
        close(fd);
        return BYN_LOCK_NOT_HOLDING;
    }
#endif
    int rc;
    do rc = flock(fd, wait ? LOCK_EX : LOCK_EX | LOCK_NB);
    while (rc != 0 && errno == EINTR);
    if (rc == 0) return BYN_LOCK_HELD; /* `fd` stays open: the lock lasts as long as the process */
    int e = errno;
    close(fd);
    return !wait && e == EWOULDBLOCK ? BYN_LOCK_REFUSED : BYN_LOCK_NOT_HOLDING;
#endif
}

int64_t byn_rt_process_id(void) {
#ifdef _WIN32
    return (int64_t)GetCurrentProcessId();
#else
    return (int64_t)getpid();
#endif
}

int byn_rt_interrupt_depth_of(const char* s) {
    if (!s || !s[0]) return 0;
    size_t n = strlen(s);
    for (size_t i = 0; i < n; i++)
        if (s[i] < '0' || s[i] > '9') return 0;
    size_t i = 0;
    while (i < n && s[i] == '0') i++;
    if (i == n) return 0;
    if (n - i > 1) return 6; /* compared as digits, never converted: no overflow */
    int d = s[i] - '0';
    return d > 6 ? 6 : d;
}

static int byn_interrupt_depth_read = -1;

int byn_rt_interrupt_depth(void) {
    if (byn_interrupt_depth_read < 0) byn_interrupt_depth_read = byn_rt_interrupt_depth_of(getenv("BAYAN_INTERRUPT_DEPTH"));
    return byn_interrupt_depth_read;
}

/* The `BAYAN_INTERRUPT_DEPTH` value every child gets: min(depth + 1, 6), one digit. */
static byn_str byn_interrupt_child_value(void) {
    static const char digits[7] = {'0', '1', '2', '3', '4', '5', '6'};
    int d = byn_rt_interrupt_depth() + 1;
    return (byn_str){(const uint8_t*)&digits[d > 6 ? 6 : d], 1};
}

#ifdef _WIN32
int byn_rt_interrupt_groups(void) {
    return 0; /* Windows lists nothing: a Job object per timed child (decision 2026-12-03-016 item 6) */
}
#endif

static bool byn_is_depth_name(byn_str k) {
    static const char name[] = "BAYAN_INTERRUPT_DEPTH";
    if (k.len != (int64_t)sizeof name - 1) return false;
    for (int64_t i = 0; i < k.len; i++) {
        uint8_t c = k.ptr[i];
#ifdef _WIN32
        if (c >= 'a' && c <= 'z') c = (uint8_t)(c - 32); /* Windows names match in any ASCII case */
#endif
        if (c != (uint8_t)name[i]) return false;
    }
    return true;
}

int64_t byn_test_index = -1;

void byn_test_temp_dir(byn_str* out, byn_alloc* alloc) {
    const char* id = getenv("BAYAN_TEST_RUN_ID");
    size_t n = id ? strlen(id) : 0;
    bool digits = n > 0 && n <= 32;
    for (size_t i = 0; digits && i < n; i++) digits = id[i] >= '0' && id[i] <= '9';
    if (!digits || byn_test_index < 0) byn_panic("Test.tempDir() runs only in a test block of a `bayan test` run", NULL, 0);
    char path[80];
    int len = snprintf(path, sizeof path, "tmp/test-%s-%lld/", id, (long long)byn_test_index);
    if (byn_io_create_directory((byn_str){(const uint8_t*)path, len}) != 0) byn_panic("Test.tempDir(): cannot create the directory", NULL, 0);
    *out = byn_str_copy((byn_str){(const uint8_t*)path, len}, alloc);
}

static void byn_bytes_add(byn_bytes* b, const void* p, int64_t n) {
    byn_bytes_reserve(b, n);
    memcpy(b->ptr + b->len, p, (size_t)n);
    b->len += n;
}

/* Whether `s` can be quoted for cmd.exe exactly: no NUL, CR or LF (they end the command), no `"`
 * (it would close the quotes) and no `%` (expanded even inside quotes). */
static bool byn_batch_safe(byn_str s) {
    for (int64_t i = 0; i < s.len; i++) {
        uint8_t c = s.ptr[i];
        if (c == 0 || c == '\r' || c == '\n' || c == '"' || c == '%') return false;
    }
    return true;
}

bool byn_batch_cmdline(byn_str path, const byn_str* args, int64_t nargs, byn_str* out) {
    if (path.len < 4 || !byn_batch_safe(path)) return false;
    char ext[4];
    for (int i = 0; i < 4; i++) {
        uint8_t c = path.ptr[path.len - 4 + i];
        ext[i] = (char)(c >= 'A' && c <= 'Z' ? c + 32 : c);
    }
    if (memcmp(ext, ".bat", 4) != 0 && memcmp(ext, ".cmd", 4) != 0) return false;
    /* A bare name would make cmd.exe search the current directory and PATH. */
    if (!memchr(path.ptr, '/', (size_t)path.len) && !memchr(path.ptr, '\\', (size_t)path.len)) return false;
    for (int64_t i = 0; i < nargs; i++)
        if (!byn_batch_safe(args[i])) return false;
    byn_bytes b = {NULL, 0, 0};
    const char* head = "cmd.exe /d /e:ON /v:OFF /s /c \"\"";
    byn_bytes_add(&b, head, (int64_t)strlen(head));
    byn_bytes_add(&b, path.ptr, path.len);
    byn_bytes_add(&b, "\"", 1);
    for (int64_t i = 0; i < nargs; i++) {
        byn_bytes_add(&b, " \"", 2);
        byn_bytes_add(&b, args[i].ptr, args[i].len);
        byn_bytes_add(&b, "\"", 1);
    }
    byn_bytes_add(&b, "\"", 1);
    *out = (byn_str){b.ptr, b.len};
    return true;
}

uint32_t byn_wait_status(int outcome, uint32_t raw, int32_t* code, int64_t* detail) {
    if (outcome == BYN_WAIT_FAILED || outcome == BYN_WAIT_QUERY_FAILED) return BYN_IO_OTHER;
    if (outcome == BYN_WAIT_TIMED_OUT) return BYN_IO_TIMEOUT;
#ifdef _WIN32
    (void)detail;
    *code = (int32_t)raw;
#else
    int status = (int)raw;
    if (WIFSIGNALED(status)) {
        if (detail) *detail = WTERMSIG(status);
        return BYN_IO_SIGNALED;
    }
    *code = WEXITSTATUS(status);
#endif
    return 0;
}

/* `Io.run(…, timeout:)`: how long a child has after SIGTERM before SIGKILL (Q-b), and how long its streams are still
 * drained after the kill (a Job object's drain threads are joined) before they are given up, as the C# test runner does. */
#define BYN_RUN_GRACE_MS 2000
#define BYN_RUN_DRAIN_MS 5000
/* `Io.run(…, timeout:)` keeps each stream's first and last BYN_RUN_KEEP bytes (BoundedCapture.cs `Keep`, Q1227). */
#define BYN_RUN_KEEP 65536

/* One captured stream, from malloc. With `keep` >= 0 only the first `keep` bytes (`head`) and the last `keep` (`tail`, a
 * ring once the head is full) are stored; `total` counts every byte. With `keep` < 0 every byte goes to `head`. */
typedef struct byn_capture {
    byn_bytes head;
    uint8_t* tail;
    int64_t tail_start, tail_len, total, keep;
} byn_capture;

/* BoundedCapture.cs `Append`. */
static void byn_capture_add(byn_capture* c, const uint8_t* p, int64_t n) {
    c->total += n;
    int64_t take = c->keep < 0 || n <= c->keep - c->head.len ? n : c->keep - c->head.len;
    if (take > 0) byn_bytes_add(&c->head, p, take);
    p += take;
    n -= take;
    if (n == 0) return;
    if (!c->tail) {
        c->tail = (uint8_t*)malloc((size_t)c->keep);
        if (!c->tail) byn_panic("out of memory", NULL, 0);
    }
    if (n >= c->keep) {
        memcpy(c->tail, p + n - c->keep, (size_t)c->keep);
        c->tail_start = 0;
        c->tail_len = c->keep;
        return;
    }
    while (n > 0) {
        int64_t end = (c->tail_start + c->tail_len) % c->keep;
        int64_t k = n < c->keep - end ? n : c->keep - end;
        memcpy(c->tail + end, p, (size_t)k);
        p += k;
        n -= k;
        int64_t overflow = c->tail_len + k - c->keep;
        if (overflow > 0) {
            c->tail_start = (c->tail_start + overflow) % c->keep;
            c->tail_len = c->keep;
        } else c->tail_len += k;
    }
}

/* Appends `n` bytes decoded with U+FFFD for each invalid sequence (`Encoding.UTF8.GetString`). */
static void byn_bytes_add_replaced(byn_bytes* b, const uint8_t* p, int64_t n) {
    if (n == 0) return;
    byn_str s = byn_utf8_decode_replace(p, n, &byn_general);
    byn_bytes_add(b, s.ptr, s.len);
    free((void*)s.ptr);
}

/* BoundedCapture.cs `Snapshot` as bytes from malloc, freeing the capture: the stream as read when nothing was dropped,
 * else its head and its tail, each decoded with U+FFFD, around one `\n… N bytes omitted …\n` line. */
static byn_bytes byn_capture_take(byn_capture* c) {
    int64_t omitted = c->total - c->head.len - c->tail_len;
    byn_bytes last = {NULL, 0, 0};
    if (c->tail_len > 0) {
        int64_t first = c->keep - c->tail_start < c->tail_len ? c->keep - c->tail_start : c->tail_len;
        byn_bytes_add(&last, c->tail + c->tail_start, first);
        if (c->tail_len > first) byn_bytes_add(&last, c->tail, c->tail_len - first);
    }
    free(c->tail);
    if (omitted == 0) {
        byn_bytes whole = c->head;
        if (last.len > 0) byn_bytes_add(&whole, last.ptr, last.len);
        free(last.ptr);
        return whole;
    }
    byn_bytes b = {NULL, 0, 0};
    byn_bytes_add_replaced(&b, c->head.ptr, c->head.len);
    char marker[64];
    int m = snprintf(marker, sizeof marker, "\n\xE2\x80\xA6 %lld bytes omitted \xE2\x80\xA6\n", (long long)omitted);
    byn_bytes_add(&b, marker, m);
    byn_bytes_add_replaced(&b, last.ptr, last.len);
    free(c->head.ptr);
    free(last.ptr);
    return b;
}

/* Maps the wait first (byn_wait_status), then takes both captures (byn_capture_take), checks they are UTF-8 and copies
 * them into `alloc`, for an exited child and for a signal-killed or timed-out one (which keeps its streams; non-UTF-8
 * ones are dropped, not `invalidUtf8`); frees them on every path. */
static uint32_t byn_process_finish(byn_capture* captures, int outcome, uint32_t raw, byn_process* out, int64_t* detail, byn_alloc* alloc) {
    int32_t code = 0;
    uint32_t result = byn_wait_status(outcome, raw, &code, detail);
    byn_bytes streams[2] = {byn_capture_take(&captures[0]), byn_capture_take(&captures[1])};
    bool valid = byn_utf8_valid(streams[0].ptr, streams[0].len) && byn_utf8_valid(streams[1].ptr, streams[1].len);
    if (result == 0 && !valid)
        result = BYN_IO_INVALID_UTF8;
    else if ((result == 0 || result == BYN_IO_SIGNALED || result == BYN_IO_TIMEOUT) && valid && out)
        *out = (byn_process){code, byn_str_copy((byn_str){streams[0].ptr, streams[0].len}, alloc),
                             byn_str_copy((byn_str){streams[1].ptr, streams[1].len}, alloc)};
    free(streams[0].ptr);
    free(streams[1].ptr);
    return result;
}

#ifndef _WIN32
/* One expiry of a POSIX run's deadline moves `*stage` on: SIGTERM to the child's group and to the child itself (it may have
 * left the group, which a helper keeps alive), delivered when either succeeds, then SIGKILL after the grace period, then BYN_RUN_DRAIN_MS more to
 * drain and reap; a SIGTERM that fails moves on at once, and a SIGKILL that fails ends the drain and the reap at once
 * (nothing was killed, so waiting longer would not help). Returns the new deadline. */
static int64_t byn_run_expire(pid_t pid, int* stage, int64_t now) {
    if (*stage == 0) {
        *stage = 1;
        int group = kill(-pid, SIGTERM), self = kill(pid, SIGTERM);
        if (group == 0 || self == 0) return now + (int64_t)BYN_RUN_GRACE_MS * 1000000;
    }
    *stage = 2;
    int group = kill(-pid, SIGKILL), self = kill(pid, SIGKILL);
    if (group != 0 && self != 0) return now;
    return now + (int64_t)BYN_RUN_DRAIN_MS * 1000000;
}
#endif

#ifdef _WIN32

/* Appends one argument quoted so that CommandLineToArgvW and the MSVC runtime read it back unchanged. */
static void byn_quote_arg(byn_bytes* b, byn_str s) {
    if (b->len > 0) byn_bytes_add(b, " ", 1);
    bool plain = s.len > 0;
    for (int64_t i = 0; i < s.len && plain; i++)
        if (s.ptr[i] == ' ' || s.ptr[i] == '\t' || s.ptr[i] == '\n' || s.ptr[i] == '\v' || s.ptr[i] == '"') plain = false;
    if (plain) {
        byn_bytes_add(b, s.ptr, s.len);
        return;
    }
    byn_bytes_add(b, "\"", 1);
    for (int64_t i = 0;; i++) {
        int64_t slashes = 0;
        while (i < s.len && s.ptr[i] == '\\') i++, slashes++;
        if (i == s.len) {
            for (int64_t k = 0; k < slashes * 2; k++) byn_bytes_add(b, "\\", 1);
            break;
        }
        int64_t count = s.ptr[i] == '"' ? slashes * 2 + 1 : slashes;
        for (int64_t k = 0; k < count; k++) byn_bytes_add(b, "\\", 1);
        byn_bytes_add(b, &s.ptr[i], 1);
    }
    byn_bytes_add(b, "\"", 1);
}

/* Whether a program name ends in `.bat` or `.cmd`; Windows ignores trailing dots and spaces. */
static bool byn_is_batch(const wchar_t* s, size_t n) {
    while (n > 0 && (s[n - 1] == L'.' || s[n - 1] == L' ')) n--;
    return n >= 4 && (_wcsnicmp(s + n - 4, L".bat", 4) == 0 || _wcsnicmp(s + n - 4, L".cmd", 4) == 0);
}

/* `dir` (`dn` units), a separator, `name` and `ext` as a file path from malloc if it is a file, else NULL. */
static wchar_t* byn_program_in(const wchar_t* dir, size_t dn, const wchar_t* name, size_t nn, const wchar_t* ext, size_t xn) {
    wchar_t* c = (wchar_t*)malloc(sizeof(wchar_t) * (dn + nn + xn + 2));
    if (!c) byn_panic("out of memory", NULL, 0);
    memcpy(c, dir, sizeof(wchar_t) * dn);
    size_t at = dn;
    if (c[at - 1] != L'\\' && c[at - 1] != L'/') c[at++] = L'\\';
    memcpy(c + at, name, sizeof(wchar_t) * nn);
    memcpy(c + at + nn, ext, sizeof(wchar_t) * xn);
    c[at + nn + xn] = 0;
    DWORD attrs = GetFileAttributesW(c);
    if (attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY)) return c;
    free(c);
    return NULL;
}

/* `program` itself if it names a path, else the first PATH entry holding it as given or with a
 * PATHEXT extension; `.BAT` and `.CMD` are never appended. */
static wchar_t* byn_find_program(byn_str program) {
    wchar_t* name = byn_wide(program.ptr, program.len);
    if (memchr(program.ptr, '/', (size_t)program.len) || memchr(program.ptr, '\\', (size_t)program.len)) return name;
    wchar_t path[32767];
    wchar_t exts[1024];
    DWORD pn = GetEnvironmentVariableW(L"PATH", path, 32767);
    if (pn == 0 || pn >= 32767) path[0] = 0;
    DWORD en = GetEnvironmentVariableW(L"PATHEXT", exts, 1024);
    if (en == 0 || en >= 1024) wcscpy(exts, L".COM;.EXE;.BAT;.CMD");
    size_t nn = wcslen(name);
    /* Like CreateProcess, the bare name is tried only when its final component already has an extension. */
    wchar_t* base = wcsrchr(name, L'.');
    int bare = base != NULL;
    wchar_t* found = NULL;
    for (wchar_t* dir = path; *dir && !found;) {
        wchar_t* dend = wcschr(dir, L';');
        size_t dn = dend ? (size_t)(dend - dir) : wcslen(dir);
        if (dn > 0 && bare) found = byn_program_in(dir, dn, name, nn, L"", 0);
        for (wchar_t* ext = exts; *ext && dn > 0 && !found;) {
            wchar_t* eend = wcschr(ext, L';');
            size_t xn = eend ? (size_t)(eend - ext) : wcslen(ext);
            if (xn > 0 && !byn_is_batch(ext, xn)) found = byn_program_in(dir, dn, name, nn, ext, xn);
            ext = eend ? eend + 1 : ext + xn;
        }
        dir = dend ? dend + 1 : dir + dn;
    }
    free(name);
    return found;
}

typedef struct byn_drain {
    HANDLE h;
    byn_capture capture;
} byn_drain;

static DWORD WINAPI byn_drain_pipe(LPVOID arg) {
    byn_drain* d = (byn_drain*)arg;
    uint8_t buffer[4096];
    for (;;) {
        DWORD got = 0;
        if (!ReadFile(d->h, buffer, sizeof buffer, &got, NULL) || got == 0) break;
        byn_capture_add(&d->capture, buffer, got);
    }
    return 0;
}

typedef struct byn_feed {
    HANDLE h;
    const uint8_t* ptr;
    int64_t len;
} byn_feed;

/* Writes the input to the child's stdin, then closes it; stops early when the child closes its end. */
static DWORD WINAPI byn_feed_pipe(LPVOID arg) {
    byn_feed* f = (byn_feed*)arg;
    while (f->len > 0) {
        DWORD put = 0;
        if (!WriteFile(f->h, f->ptr, f->len > 65536 ? 65536 : (DWORD)f->len, &put, NULL)) break;
        f->ptr += put;
        f->len -= put;
    }
    CloseHandle(f->h);
    return 0;
}

/* Orders `NAME=value` entries by name, case-insensitively, as an environment block wants; a leading `=` is part of the name. */
static int byn_env_order(const void* a, const void* b) {
    const wchar_t* x = *(const wchar_t* const*)a;
    const wchar_t* y = *(const wchar_t* const*)b;
    const wchar_t* xe = wcschr(x + 1, L'=');
    const wchar_t* ye = wcschr(y + 1, L'=');
    int xn = xe ? (int)(xe - x) : (int)wcslen(x);
    int yn = ye ? (int)(ye - y) : (int)wcslen(y);
    return CompareStringOrdinal(x, xn, y, yn, TRUE) - CSTR_EQUAL;
}

/* The inherited environment with each `keys[i]` replacing the variable of its name: set to `vals[i]`, or dropped when
 * `unset[i]` is set, as a sorted CREATE_UNICODE_ENVIRONMENT block from malloc. */
static wchar_t* byn_env_block(const byn_str* keys, const byn_str* vals, const bool* unset, int64_t n) {
    wchar_t* inherited = GetEnvironmentStringsW();
    size_t count = 0;
    for (wchar_t* p = inherited; p && *p; p += wcslen(p) + 1) count++;
    wchar_t** made = (wchar_t**)malloc(sizeof(wchar_t*) * (size_t)(n + 1));
    wchar_t** list = (wchar_t**)malloc(sizeof(wchar_t*) * (count + (size_t)n + 1));
    if (!made || !list) byn_panic("out of memory", NULL, 0);
    /* An unset entry is `NAME=`: it matches its name but is not added. */
    size_t nmade = 0;
    for (int64_t i = 0; i < n; i++) {
        byn_bytes kv = {NULL, 0, 0};
        byn_bytes_add(&kv, keys[i].ptr, keys[i].len);
        byn_bytes_add(&kv, "=", 1);
        if (!(unset && unset[i])) byn_bytes_add(&kv, vals[i].ptr, vals[i].len);
        made[nmade++] = byn_wide(kv.ptr, kv.len);
        free(kv.ptr);
    }
    size_t len = 0;
    for (wchar_t* p = inherited; p && *p; p += wcslen(p) + 1) {
        bool replaced = false;
        for (size_t k = 0; k < nmade && !replaced; k++) replaced = byn_env_order(&p, &made[k]) == 0;
        if (!replaced) list[len++] = p;
    }
    for (size_t k = 0; k < nmade; k++)
        if (!(unset && unset[k])) list[len++] = made[k];
    qsort(list, len, sizeof *list, byn_env_order);
    size_t total = 1;
    for (size_t i = 0; i < len; i++) total += wcslen(list[i]) + 1;
    wchar_t* block = (wchar_t*)malloc(sizeof(wchar_t) * (total + 1));
    if (!block) byn_panic("out of memory", NULL, 0);
    size_t at = 0;
    for (size_t i = 0; i < len; i++) {
        size_t k = wcslen(list[i]) + 1;
        memcpy(block + at, list[i], sizeof(wchar_t) * k);
        at += k;
    }
    block[at++] = 0;
    if (len == 0) block[at] = 0;
    for (size_t k = 0; k < nmade; k++) free(made[k]);
    free(made);
    free(list);
    if (inherited) FreeEnvironmentStringsW(inherited);
    return block;
}

/* Runs `app` with the command line `wline` (both freed here), capturing both streams into `streams` (their `keep` set by
 * the caller). `dir` (NULL: ours)
 * is its working directory, `env` (NULL: ours) its environment block, and `input` (`ninput` < 0: our stdin) its stdin.
 * With `timeout_ms` >= 0 the child starts suspended inside a Job object, which is terminated once the timeout passes
 * with the process or a drain still running; the process is waited for before the drain threads are joined, and after
 * the timeout the joins wait BYN_RUN_DRAIN_MS at most (a thread still running then keeps its block, which is leaked). `*outcome` and `*raw` (the exit code) are
 * for byn_process_finish. */
static uint32_t byn_win_spawn(wchar_t* app, wchar_t* wline, const wchar_t* dir, wchar_t* env, const uint8_t* input, int64_t ninput,
                              int64_t timeout_ms, byn_capture* streams, int* outcome, uint32_t* raw) {
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
    HANDLE reads[3] = {NULL, NULL, NULL};
    HANDLE writes[3] = {NULL, NULL, NULL};
    int npipes = ninput >= 0 ? 3 : 2;
    HANDLE job = NULL;
    if (timeout_ms >= 0) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits;
        memset(&limits, 0, sizeof limits);
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        job = CreateJobObjectW(NULL, NULL);
        if (!job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof limits)) {
            DWORD e = GetLastError();
            if (job) CloseHandle(job);
            free(app);
            free(wline);
            return byn_win_error(e);
        }
    }
    for (int i = 0; i < npipes; i++) {
        if (!CreatePipe(&reads[i], &writes[i], &sa, 0)) {
            DWORD e = GetLastError();
            for (int k = 0; k < i; k++) {
                CloseHandle(reads[k]);
                CloseHandle(writes[k]);
            }
            if (job) CloseHandle(job);
            free(app);
            free(wline);
            return byn_win_error(e);
        }
    }
    /* Our ends are not inherited: the read ends of stdout and stderr, the write end of stdin. */
    SetHandleInformation(reads[0], HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(reads[1], HANDLE_FLAG_INHERIT, 0);
    if (npipes == 3) SetHandleInformation(writes[2], HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si;
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = npipes == 3 ? reads[2] : GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = writes[0];
    si.hStdError = writes[1];
    PROCESS_INFORMATION pi;
    DWORD flags = (env ? CREATE_UNICODE_ENVIRONMENT : 0) | (job ? CREATE_SUSPENDED : 0);
    /* A child inheriting our synchronous stdin pipe would block on GetFileType while the reader thread sits in ReadFile;
     * aborting the pending read lets the child run uncontested, and a parked parent reader restarts once Io.run returns. */
    if (npipes == 2) byn_stdin_win_cancel();
    BOOL started = CreateProcessW(app, wline, NULL, NULL, TRUE, flags, env, dir, &si, &pi);
    DWORD e = GetLastError();
    free(app);
    free(wline);
    CloseHandle(writes[0]);
    CloseHandle(writes[1]);
    if (npipes == 3) CloseHandle(reads[2]);
    /* A suspended child is in the job before it runs, so everything it starts is in the job too. */
    if (started && job) {
        BOOL assigned = AssignProcessToJobObject(job, pi.hProcess);
        if (!assigned || ResumeThread(pi.hThread) == (DWORD)-1) {
            e = GetLastError();
            /* Still suspended: killed through the job once it is in it, else directly; if that fails too, closing the
             * job below is all that is left. */
            if (assigned ? TerminateJobObject(job, 1) : TerminateProcess(pi.hProcess, 1))
                if (WaitForSingleObject(pi.hProcess, INFINITE) != WAIT_OBJECT_0) e = GetLastError();
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            started = FALSE;
        }
    }
    if (!started) {
        CloseHandle(reads[0]);
        CloseHandle(reads[1]);
        if (npipes == 3) CloseHandle(writes[2]);
        if (job) CloseHandle(job);
        return byn_win_error(e);
    }
    CloseHandle(pi.hThread);
    /* From malloc: after a timeout a thread that outlives its bounded join keeps using it. */
    struct {
        byn_feed feed;
        byn_drain drains[2];
    }* io = malloc(sizeof *io);
    if (!io) byn_panic("out of memory", NULL, 0);
    io->feed = (byn_feed){writes[2], input, ninput};
    io->drains[0] = (byn_drain){reads[0], streams[0]};
    io->drains[1] = (byn_drain){reads[1], streams[1]};
    HANDLE ft = NULL;
    if (npipes == 3) {
        ft = CreateThread(NULL, 0, byn_feed_pipe, &io->feed, 0, NULL);
        if (!ft) byn_feed_pipe(&io->feed);
    }
    HANDLE threads[2] = {NULL, NULL};
    threads[1] = CreateThread(NULL, 0, byn_drain_pipe, &io->drains[1], 0, NULL);
    if (!threads[1]) byn_drain_pipe(&io->drains[1]);
    /* Without a timeout we drain stdout ourselves; with one a thread does, so that we can wait on the process. */
    if (job) threads[0] = CreateThread(NULL, 0, byn_drain_pipe, &io->drains[0], 0, NULL);
    if (!threads[0]) byn_drain_pipe(&io->drains[0]);
    DWORD status = 0;
    *outcome = BYN_WAIT_DONE;
    DWORD limit = job ? (timeout_ms >= (int64_t)INFINITE ? INFINITE - 1 : (DWORD)timeout_ms) : INFINITE;
    int64_t start = byn_io_monotonic_nanos();
    DWORD waited = WaitForSingleObject(pi.hProcess, limit);
    bool expired = waited == WAIT_TIMEOUT;
    if (!expired && waited != WAIT_OBJECT_0) {
        *outcome = BYN_WAIT_FAILED;
        byn_io_trace("spawn_wait", GetLastError());
    } else if (!expired && !GetExitCodeProcess(pi.hProcess, &status)) {
        *outcome = BYN_WAIT_QUERY_FAILED;
        byn_io_trace("spawn_query", GetLastError());
    }
    HANDLE joins[3] = {threads[0], threads[1], ft};
    /* A descendant in the job can hold the pipes after the child ended in time, so the joins get what is left of the
     * timeout; once it passes the job is terminated as if the child had run on. */
    for (int i = 0; i < 3 && job && waited == WAIT_OBJECT_0 && !expired; i++) {
        if (!joins[i]) continue;
        int64_t spent = (byn_io_monotonic_nanos() - start) / 1000000;
        expired = WaitForSingleObject(joins[i], spent >= (int64_t)limit ? 0 : (DWORD)(limit - spent)) == WAIT_TIMEOUT;
    }
    if (expired) {
        *outcome = BYN_WAIT_TIMED_OUT;
        if (!TerminateJobObject(job, 1) || WaitForSingleObject(pi.hProcess, INFINITE) != WAIT_OBJECT_0) {
            *outcome = BYN_WAIT_FAILED;
            byn_io_trace("spawn_terminate", GetLastError());
        }
    }
    CloseHandle(pi.hProcess);
    /* After the deadline the job's kill closed every holder of the pipes, so the joins end; the bound is for one that
     * did not, and for a terminate that failed. */
    DWORD bound = expired ? BYN_RUN_DRAIN_MS : INFINITE;
    bool abandoned = false;
    DWORD drain_error = 0;
    for (int i = 0; i < 3; i++) {
        if (!joins[i]) continue;
        if (WaitForSingleObject(joins[i], bound) != WAIT_OBJECT_0) {
            abandoned = true;
            drain_error = GetLastError();
        }
        CloseHandle(joins[i]);
    }
    *raw = (uint32_t)status;
    if (abandoned) {
        if (*outcome != BYN_WAIT_TIMED_OUT) {
            *outcome = BYN_WAIT_FAILED;
            byn_io_trace("spawn_drain", drain_error);
        }
    } else {
        CloseHandle(reads[0]);
        CloseHandle(reads[1]);
        streams[0] = io->drains[0].capture;
        streams[1] = io->drains[1].capture;
        free(io);
    }
    if (job) CloseHandle(job);
    return 0;
}
#endif

#ifndef _WIN32
/* `environ` with each `keys[i]` replacing the variable of that name: set to `vals[i]`, or dropped when `unset[i]` is set,
 * as a NULL-terminated array from malloc; the strings from index `*kept` on are from malloc too. */
static char** byn_env_with(const byn_str* keys, const byn_str* vals, const bool* unset, int64_t n, int64_t* kept) {
    int64_t count = 0;
    while (environ[count]) count++;
    char** envp = (char**)malloc(sizeof(char*) * (size_t)(count + n + 1));
    if (!envp) byn_panic("out of memory", NULL, 0);
    int64_t len = 0;
    for (int64_t e = 0; e < count; e++) {
        const char* eq = strchr(environ[e], '=');
        int64_t nn = eq ? (int64_t)(eq - environ[e]) : (int64_t)strlen(environ[e]);
        bool replaced = false;
        for (int64_t i = 0; i < n && !replaced; i++)
            replaced = keys[i].len == nn && memcmp(keys[i].ptr, environ[e], (size_t)nn) == 0;
        if (!replaced) envp[len++] = environ[e];
    }
    *kept = len;
    for (int64_t i = 0; i < n; i++) {
        if (unset && unset[i]) continue;
        char* kv = (char*)malloc((size_t)(keys[i].len + vals[i].len + 2));
        if (!kv) byn_panic("out of memory", NULL, 0);
        memcpy(kv, keys[i].ptr, (size_t)keys[i].len);
        kv[keys[i].len] = '=';
        memcpy(kv + keys[i].len + 1, vals[i].ptr, (size_t)vals[i].len);
        kv[keys[i].len + vals[i].len + 1] = 0;
        envp[len++] = kv;
    }
    envp[len] = NULL;
    return envp;
}

/* The file `name` runs, found the way `posix_spawnp` finds it from here, so a child that changes directory or gets its own
 * PATH runs the same program: a name with a `/` against our directory, a bare name in our PATH (an empty entry is our
 * directory; without PATH, /usr/bin:/bin). Returns 0 (`*path` set, from malloc) or an errno value. */
static int byn_resolve_program(const char* name, char** path) {
    size_t nlen = strlen(name);
    if (name[0] == '/') {
        char* full = (char*)malloc(nlen + 1);
        if (!full) byn_panic("out of memory", NULL, 0);
        memcpy(full, name, nlen + 1);
        *path = full;
        return 0;
    }
    /* Our directory only when a relative name or PATH entry needs it, so a deleted one fails only those. */
    char* cwd = NULL;
    size_t clen = 0;
    if (strchr(name, '/')) {
        cwd = getcwd(NULL, 0);
        if (!cwd) return errno;
        clen = strlen(cwd);
        char* full = (char*)malloc(clen + nlen + 2);
        if (!full) byn_panic("out of memory", NULL, 0);
        memcpy(full, cwd, clen);
        full[clen] = '/';
        memcpy(full + clen + 1, name, nlen + 1);
        free(cwd);
        *path = full;
        return 0;
    }
    const char* search = getenv("PATH");
    if (!search) search = "/usr/bin:/bin";
    int found = ENOENT;
    for (const char* entry = search;; entry++) {
        const char* end = strchr(entry, ':');
        size_t elen = end ? (size_t)(end - entry) : strlen(entry);
        bool relative = elen == 0 || entry[0] != '/';
        if (relative && !cwd) {
            cwd = getcwd(NULL, 0);
            if (cwd) clen = strlen(cwd);
        }
        if (relative && !cwd) {
            /* execvp skips an entry it cannot resolve; the errno is the result only when no entry finds the program. */
            if (found == ENOENT) found = errno;
            if (!end) break;
            entry = end;
            continue;
        }
        char* full = (char*)malloc(clen + elen + nlen + 3);
        if (!full) byn_panic("out of memory", NULL, 0);
        size_t at = 0;
        if (relative) {
            memcpy(full, cwd, clen);
            full[clen] = '/';
            at = clen + 1;
        }
        memcpy(full + at, entry, elen);
        at += elen;
        full[at++] = '/';
        memcpy(full + at, name, nlen + 1);
        struct stat st;
        if (stat(full, &st) == 0 && !S_ISDIR(st.st_mode)) {
            if (access(full, X_OK) == 0) {
                free(cwd);
                *path = full;
                return 0;
            }
            found = EACCES;
        }
        free(full);
        if (!end) break;
        entry = end;
    }
    free(cwd);
    return found;
}

/* One past the highest signal number; NSIG is not POSIX and macOS hides it under _POSIX_C_SOURCE. */
#ifdef NSIG
#define BYN_NSIG NSIG
#else
#define BYN_NSIG 65
#endif

/* ── Interrupt forwarding (spec 029 R6, decisions 2026-12-03-016 and -017) ──
 * The process groups this process created and has not reaped (timed children, `Rt.Internal.runGroup` children), each
 * entry written with the forwarded signals blocked from before the start, and removed, again blocked, with the reap.
 * The handler forwards a signal to every listed group, waits for them (SIGKILL after the grace of this depth, or at once on
 * a second signal), then exits by that signal. 0.x runs one child at a time, plus a `runGroup` child. */
#define BYN_GROUPS_MAX 8
typedef struct byn_group_entry {
    pid_t group; /* 0: free */
    bool run_group;
    bool reaped;
} byn_group_entry;
static volatile byn_group_entry byn_groups[BYN_GROUPS_MAX];
static const int byn_forwarded[4] = {SIGINT, SIGTERM, SIGHUP, SIGQUIT};
static bool byn_forward_installed = false;

static void byn_forward_set(sigset_t* set) {
    sigemptyset(set);
    for (int i = 0; i < 4; i++) sigaddset(set, byn_forwarded[i]);
}

static int64_t byn_handler_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/* Step 2 of the handler, one pass: reaps what it can (ECHILD counts as reaped) and probes reaped groups; true when every
 * entry's leader is reaped and its group empty. `done` marks the entries finished. */
static bool byn_handler_poll(bool* done) {
    bool all = true;
    for (int i = 0; i < BYN_GROUPS_MAX; i++) {
        pid_t g = byn_groups[i].group;
        if (g == 0 || done[i]) continue;
        if (!byn_groups[i].reaped) {
            int status;
            pid_t r = waitpid(g, &status, WNOHANG);
            if (r == g || (r < 0 && errno == ECHILD)) byn_groups[i].reaped = true;
        }
        if (byn_groups[i].reaped && kill(-g, 0) != 0 && errno == ESRCH) done[i] = true;
        else all = false;
    }
    return all;
}

/* Polls every 10 ms until every entry is done, `until_ms` passes, or (when `second`) a forwarded signal is pending. */
static bool byn_handler_wait(bool* done, int64_t until_ms, bool second) {
    for (;;) {
        if (byn_handler_poll(done)) return true;
        if (byn_handler_ms() >= until_ms) return false;
        if (second) {
            sigset_t pending;
            sigpending(&pending);
            for (int i = 0; i < 4; i++)
                if (sigismember(&pending, byn_forwarded[i])) return false;
        }
        struct timespec tick = {0, 10000000};
        nanosleep(&tick, NULL);
    }
}

static void byn_forward_handler(int sig) {
    int saved = errno;
    bool done[BYN_GROUPS_MAX] = {false};
    bool any = false;
    for (int i = 0; i < BYN_GROUPS_MAX; i++) {
        pid_t g = byn_groups[i].group;
        if (g == 0) continue;
        any = true;
        kill(-g, byn_groups[i].run_group ? SIGTERM : sig);
    }
    if (any) {
        int depth = byn_rt_interrupt_depth();
        int64_t grace = depth >= 6 ? 0 : 1500 - 250 * (int64_t)depth;
        if (depth < 6 && grace < 150) grace = 150;
        if (!byn_handler_wait(done, byn_handler_ms() + grace, true)) {
            for (int i = 0; i < BYN_GROUPS_MAX; i++)
                if (byn_groups[i].group != 0 && !done[i]) kill(-byn_groups[i].group, SIGKILL);
            byn_handler_wait(done, byn_handler_ms() + 100, false);
        }
    }
    struct sigaction dfl;
    memset(&dfl, 0, sizeof dfl);
    dfl.sa_handler = SIG_DFL;
    sigemptyset(&dfl.sa_mask);
    sigaction(sig, &dfl, NULL);
    sigset_t one;
    sigemptyset(&one);
    sigaddset(&one, sig);
    sigprocmask(SIG_UNBLOCK, &one, NULL);
    raise(sig);
    errno = saved;
    _exit(128 + sig);
}

/* Installs the handler for each forwarded signal whose disposition is not SIG_IGN (an inherited ignore stays), once. */
static void byn_forward_install(void) {
    if (byn_forward_installed) return;
    byn_forward_installed = true;
    (void)byn_rt_interrupt_depth(); /* read before the handler can need it */
    for (int i = 0; i < 4; i++) {
        struct sigaction old;
        if (sigaction(byn_forwarded[i], NULL, &old) != 0 || old.sa_handler == SIG_IGN) continue;
        struct sigaction sa;
        memset(&sa, 0, sizeof sa);
        sa.sa_handler = byn_forward_handler;
        byn_forward_set(&sa.sa_mask);
        sigaction(byn_forwarded[i], &sa, NULL);
    }
}

/* Called with the forwarded signals blocked. A free slot's index, or -1 when the list is full (the spawn is refused). */
static int byn_group_free(void) {
    for (int i = 0; i < BYN_GROUPS_MAX; i++)
        if (byn_groups[i].group == 0) return i;
    return -1;
}

/* Called with the forwarded signals blocked. */
static void byn_group_add(int slot, pid_t group, bool run_group) {
    byn_groups[slot].run_group = run_group;
    byn_groups[slot].reaped = false;
    byn_groups[slot].group = group;
    byn_forward_install();
}

/* Called with the forwarded signals blocked. */
static void byn_group_remove(pid_t group) {
    for (int i = 0; i < BYN_GROUPS_MAX; i++)
        if (byn_groups[i].group == group) byn_groups[i].group = 0;
}

int byn_rt_interrupt_groups(void) {
    int n = 0;
    for (int i = 0; i < BYN_GROUPS_MAX; i++)
        if (byn_groups[i].group != 0) n++;
    return n;
}

/* posix_spawn has no portable working-directory action (`addchdir_np` is missing under -std=c11 on macOS and before
 * glibc 2.29), so a child with a directory is forked: the program is resolved here first (byn_resolve_program), then
 * the child moves its streams into place, changes directory (when `dir` is not NULL) and execs the resolved path,
 * reporting a failure before exec through a close-on-exec pipe; with `group` it first starts its own process group.
 * With `defaults` (`Io.start`, spec 027 R10) every signal is blocked across the fork, and the child sets each
 * disposition to SIG_DFL and empties its mask before exec, whatever we ignore, handle or block.
 * The child first puts a forwarded signal this process handles back to SIG_DFL; with `pdeath` (Linux) it asks for SIGKILL
 * when this process dies and exits 127 if it already has; with `mask` it restores that signal mask just before exec.
 * Returns 0 (`*pid` set) or an errno value. */
static int byn_fork_exec(char** argv, char** envp, const char* dir, bool group, bool defaults, bool pdeath, const sigset_t* mask, int in,
                         int out, int err, pid_t* pid) {
    char* file = NULL;
    int resolved = byn_resolve_program(argv[0], &file);
    if (resolved != 0) return resolved;
    int report[2];
    if (pipe(report) != 0) {
        int e = errno;
        free(file);
        return e;
    }
    fcntl(report[0], F_SETFD, FD_CLOEXEC);
    fcntl(report[1], F_SETFD, FD_CLOEXEC);
    /* Blocked across the fork, so no handler of ours runs in the child before its dispositions are reset. */
    sigset_t all, none, old;
    sigfillset(&all);
    sigemptyset(&none);
    if (defaults) sigprocmask(SIG_SETMASK, &all, &old);
    pid_t parent = getpid();
    pid_t p = fork();
    if (p < 0) {
        int e = errno;
        if (defaults) sigprocmask(SIG_SETMASK, &old, NULL);
        close(report[0]);
        close(report[1]);
        free(file);
        return e;
    }
    if (p == 0) {
        if (defaults) {
            struct sigaction dfl;
            memset(&dfl, 0, sizeof dfl);
            dfl.sa_handler = SIG_DFL;
            sigemptyset(&dfl.sa_mask);
            for (int sig = 1; sig < BYN_NSIG; sig++)
                if (sig != SIGKILL && sig != SIGSTOP) sigaction(sig, &dfl, NULL); /* EINVAL past the last: harmless */
        }
        for (int i = 0; i < 4 && byn_forward_installed && !defaults; i++) {
            struct sigaction old;
            if (sigaction(byn_forwarded[i], NULL, &old) == 0 && old.sa_handler == byn_forward_handler) {
                struct sigaction dfl;
                memset(&dfl, 0, sizeof dfl);
                dfl.sa_handler = SIG_DFL;
                sigemptyset(&dfl.sa_mask);
                sigaction(byn_forwarded[i], &dfl, NULL);
            }
        }
#ifdef __linux__
        if (pdeath) {
            if (prctl(PR_SET_PDEATHSIG, SIGKILL) != 0 || getppid() != parent) _exit(127);
        }
#else
        (void)pdeath;
        (void)parent;
#endif
        if ((!group || setpgid(0, 0) == 0) && (in < 0 || dup2(in, 0) >= 0) && dup2(out, 1) >= 0 && dup2(err, 2) >= 0
            && (!dir || chdir(dir) == 0) && (!mask || sigprocmask(SIG_SETMASK, mask, NULL) == 0)) {
            environ = envp;
            if (defaults) sigprocmask(SIG_SETMASK, &none, NULL);
            /* `file` has a `/`, so execvp searches nothing; it still runs a script without `#!` through sh. */
            execvp(file, argv);
        }
        int e = errno;
        ssize_t put = write(report[1], &e, sizeof e);
        (void)put;
        _exit(127);
    }
    if (defaults) sigprocmask(SIG_SETMASK, &old, NULL);
    close(report[1]);
    free(file);
    int e = 0;
    ssize_t got;
    while ((got = read(report[0], &e, sizeof e)) < 0 && errno == EINTR) {}
    close(report[0]);
    if (got == (ssize_t)sizeof e) {
        int status;
        while (waitpid(p, &status, 0) < 0 && errno == EINTR) {}
        return e;
    }
    *pid = p;
    return 0;
}
#endif

/* `env_keys` … `nenv` as given, less any entry named BAYAN_INTERRUPT_DEPTH, plus that variable set to the child's depth
 * (decision 2026-12-03-017 item 2), in three arrays from malloc (`*keys` owns them; free each). */
static int64_t byn_env_with_depth(const byn_str* env_keys, const byn_str* env_vals, const bool* env_unset, int64_t nenv, byn_str** keys,
                                  byn_str** vals, bool** unset) {
    *keys = (byn_str*)malloc(sizeof(byn_str) * (size_t)(nenv + 1));
    *vals = (byn_str*)malloc(sizeof(byn_str) * (size_t)(nenv + 1));
    *unset = (bool*)malloc(sizeof(bool) * (size_t)(nenv + 1));
    if (!*keys || !*vals || !*unset) byn_panic("out of memory", NULL, 0);
    int64_t m = 0;
    for (int64_t i = 0; env_keys && i < nenv; i++) {
        if (byn_is_depth_name(env_keys[i])) continue;
        (*keys)[m] = env_keys[i];
        (*unset)[m] = env_unset && env_unset[i];
        (*vals)[m] = (*unset)[m] ? (byn_str){NULL, 0} : env_vals[i];
        m++;
    }
    (*keys)[m] = (byn_str){(const uint8_t*)"BAYAN_INTERRUPT_DEPTH", 21};
    (*vals)[m] = byn_interrupt_child_value();
    (*unset)[m] = false;
    return m + 1;
}

/* `Io.run`'s and `Io.start`'s refusals before any lookup: an empty program or one with a NUL is `notFound`, a NUL in an
 * argument `other`; a directory or variable that cannot be passed exactly is `invalidInput` (an empty name, `=` in a
 * name, NUL in a name or set value). Returns 0 or the code. */
static uint32_t byn_spawn_refuse(byn_str program, const byn_str* args, int64_t nargs, const byn_str* directory,
                                 const byn_str* env_keys, const byn_str* env_vals, const bool* env_unset, int64_t nenv) {
    if (program.len == 0 || memchr(program.ptr, 0, (size_t)program.len)) return BYN_IO_NOT_FOUND;
    for (int64_t i = 0; i < nargs; i++)
        if (memchr(args[i].ptr, 0, (size_t)args[i].len)) return BYN_IO_OTHER;
    /* A directory or variable that cannot be passed exactly starts nothing. */
    if (directory && memchr(directory->ptr, 0, (size_t)directory->len)) return BYN_IO_INVALID_INPUT;
    for (int64_t i = 0; env_keys && i < nenv; i++) {
        bool set = !(env_unset && env_unset[i]);
        if (env_keys[i].len == 0 || memchr(env_keys[i].ptr, '=', (size_t)env_keys[i].len) || memchr(env_keys[i].ptr, 0, (size_t)env_keys[i].len)
            || (set && memchr(env_vals[i].ptr, 0, (size_t)env_vals[i].len)))
            return BYN_IO_INVALID_INPUT;
    }
    return 0;
}

#ifdef _WIN32
/* What CreateProcessW needs for `Io.run` and `Io.start`, each from malloc: the program found by byn_find_program, its
 * quoted command line, the working directory (NULL: ours) and the environment block (NULL: ours). */
typedef struct byn_spawn_args {
    wchar_t* app;
    wchar_t* line;
    wchar_t* dir;
    wchar_t* env;
} byn_spawn_args;

/* Checks the directory (missing, or `notADirectory`), finds the program (`notFound`; a batch file is
 * `permissionDenied`, since cmd.exe would re-parse the arguments) and builds the rest. Returns 0 or the code, with
 * nothing left allocated. */
static uint32_t byn_spawn_prepare(byn_str program, const byn_str* args, int64_t nargs, const byn_str* directory,
                                  const byn_str* env_keys, const byn_str* env_vals, const bool* env_unset, int64_t nenv,
                                  byn_spawn_args* a) {
    *a = (byn_spawn_args){NULL, NULL, NULL, NULL};
    if (directory) {
        a->dir = byn_wide(directory->ptr, directory->len);
        DWORD attrs = GetFileAttributesW(a->dir);
        uint32_t bad = attrs == INVALID_FILE_ATTRIBUTES ? byn_win_error(GetLastError())
            : !(attrs & FILE_ATTRIBUTE_DIRECTORY) ? BYN_IO_NOT_A_DIRECTORY : 0;
        if (bad != 0) {
            free(a->dir);
            return bad;
        }
    }
    a->app = byn_find_program(program);
    /* CreateProcessW runs a batch file through cmd.exe, which re-parses the arguments (BatBadBut). */
    if (!a->app || byn_is_batch(a->app, wcslen(a->app))) {
        uint32_t bad = a->app ? BYN_IO_PERMISSION_DENIED : BYN_IO_NOT_FOUND;
        free(a->dir);
        free(a->app);
        return bad;
    }
    byn_bytes line = {NULL, 0, 0};
    byn_quote_arg(&line, program);
    for (int64_t i = 0; i < nargs; i++) byn_quote_arg(&line, args[i]);
    a->line = byn_wide(line.ptr, line.len);
    free(line.ptr);
    byn_str* dkeys;
    byn_str* dvals;
    bool* dunset;
    int64_t dn = byn_env_with_depth(env_keys, env_vals, env_unset, nenv, &dkeys, &dvals, &dunset);
    a->env = byn_env_block(dkeys, dvals, dunset, dn);
    free(dkeys);
    free(dvals);
    free(dunset);
    return 0;
}
#else
/* What a POSIX start needs for `Io.run` and `Io.start`: the working directory (NULL: ours), argv, and envp (environ, or
 * from malloc with its strings from `kept` on from malloc too). */
typedef struct byn_spawn_args {
    char* dir;
    char** argv;
    int64_t nargs;
    char** envp;
    int64_t kept;
} byn_spawn_args;

/* Checks the directory (missing, or `notADirectory`) and builds argv and envp. Returns 0 or the code, with nothing left
 * allocated. */
static uint32_t byn_spawn_prepare(byn_str program, const byn_str* args, int64_t nargs, const byn_str* directory,
                                  const byn_str* env_keys, const byn_str* env_vals, const bool* env_unset, int64_t nenv,
                                  byn_spawn_args* a) {
    *a = (byn_spawn_args){NULL, NULL, nargs, environ, 0};
    if (directory) {
        a->dir = byn_cstr(*directory);
        struct stat st;
        uint32_t bad = stat(a->dir, &st) != 0 ? byn_io_error(errno) : !S_ISDIR(st.st_mode) ? BYN_IO_NOT_A_DIRECTORY : 0;
        if (bad != 0) {
            free(a->dir);
            return bad;
        }
    }
    a->argv = (char**)malloc(sizeof(char*) * (size_t)(nargs + 2));
    if (!a->argv) byn_panic("out of memory", NULL, 0);
    a->argv[0] = byn_cstr(program);
    for (int64_t i = 0; i < nargs; i++) a->argv[i + 1] = byn_cstr(args[i]);
    a->argv[nargs + 1] = NULL;
    /* Every child gets BAYAN_INTERRUPT_DEPTH (decision 2026-12-03-017 item 2), so envp is always built. */
    byn_str* dkeys;
    byn_str* dvals;
    bool* dunset;
    int64_t dn = byn_env_with_depth(env_keys, env_vals, env_unset, nenv, &dkeys, &dvals, &dunset);
    a->envp = byn_env_with(dkeys, dvals, dunset, dn, &a->kept);
    free(dkeys);
    free(dvals);
    free(dunset);
    return 0;
}

static void byn_spawn_free(byn_spawn_args* a) {
    for (int64_t i = 0; i <= a->nargs; i++) free(a->argv[i]);
    free(a->argv);
    if (a->envp != environ) {
        for (int64_t i = a->kept; a->envp[i]; i++) free(a->envp[i]);
        free(a->envp);
    }
    free(a->dir);
}

/* Starts the prepared program with `in` (< 0: our stdin), `out` and `err` as its streams: through byn_fork_exec when it
 * has a directory or `fork_path` is set, else posix_spawnp (which looks the program up in our PATH). With `group` the
 * child leads a new process group; with `defaults` it starts with every signal at SIG_DFL and an empty mask
 * (POSIX_SPAWN_SETSIGDEF over a full set, POSIX_SPAWN_SETSIGMASK with an empty one); with `mask` (and no `defaults`)
 * it starts with that mask; `pdeath` is byn_fork_exec's (fork path only). Returns 0 (`*pid` set) or an errno value. */
static int byn_spawn_posix(const byn_spawn_args* a, bool fork_path, bool group, bool defaults, bool pdeath, const sigset_t* mask, int in,
                           int out, int err, pid_t* pid) {
    if (a->dir || fork_path) return byn_fork_exec(a->argv, a->envp, a->dir, group, defaults, pdeath, mask, in, out, err, pid);
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    if (in >= 0) posix_spawn_file_actions_adddup2(&actions, in, 0);
    posix_spawn_file_actions_adddup2(&actions, out, 1);
    posix_spawn_file_actions_adddup2(&actions, err, 2);
    posix_spawnattr_t attr;
    bool use = group || defaults || mask;
    int rc = use ? posix_spawnattr_init(&attr) : 0;
    if (use && rc == 0) {
        rc = posix_spawnattr_setflags(&attr, (short)((group ? POSIX_SPAWN_SETPGROUP : 0) | (defaults ? POSIX_SPAWN_SETSIGDEF : 0)
                                                  | (defaults || mask ? POSIX_SPAWN_SETSIGMASK : 0)));
        if (rc == 0 && group) rc = posix_spawnattr_setpgroup(&attr, 0);
        if (rc == 0 && defaults) {
            sigset_t all, none;
            sigfillset(&all);
            sigemptyset(&none);
            rc = posix_spawnattr_setsigdefault(&attr, &all);
            if (rc == 0) rc = posix_spawnattr_setsigmask(&attr, &none);
        } else if (rc == 0 && mask) rc = posix_spawnattr_setsigmask(&attr, mask);
        if (rc == 0) rc = posix_spawnp(pid, a->argv[0], &actions, &attr, a->argv, a->envp);
        int destroyed = posix_spawnattr_destroy(&attr);
        /* A started child must still be waited for, so a failed destroy is an error only when nothing started. */
        if (destroyed != 0 && rc == 0 && *pid == 0) rc = destroyed;
    } else if (rc == 0) rc = posix_spawnp(pid, a->argv[0], &actions, NULL, a->argv, a->envp);
    posix_spawn_file_actions_destroy(&actions);
    return rc;
}
#endif

uint32_t byn_io_run(byn_str program, const byn_str* args, int64_t nargs, byn_process* out, int64_t* detail, byn_alloc* alloc) {
    return byn_io_run_with(program, args, nargs, NULL, NULL, -1, NULL, NULL, NULL, 0, -1, out, detail, alloc);
}

static uint32_t byn_io_run_impl(byn_str program, const byn_str* args, int64_t nargs, const byn_str* directory, const uint8_t* input,
                                int64_t ninput, const byn_str* env_keys, const byn_str* env_vals, const bool* env_unset, int64_t nenv,
                                int64_t timeout_ms, bool run_group, byn_process* out, int64_t* detail, byn_alloc* alloc);

uint32_t byn_io_run_with(byn_str program, const byn_str* args, int64_t nargs, const byn_str* directory, const uint8_t* input,
                         int64_t ninput, const byn_str* env_keys, const byn_str* env_vals, const bool* env_unset, int64_t nenv,
                         int64_t timeout_ms, byn_process* out, int64_t* detail, byn_alloc* alloc) {
    return byn_io_run_impl(program, args, nargs, directory, input, ninput, env_keys, env_vals, env_unset, nenv, timeout_ms, false, out, detail,
                           alloc);
}

bool byn_rt_run_group(byn_str program, const byn_str* args, int64_t nargs, int32_t* code) {
    byn_process out = {0, {NULL, 0}, {NULL, 0}};
    uint32_t r = byn_io_run_impl(program, args, nargs, NULL, NULL, -1, NULL, NULL, NULL, 0, -1, true, &out, NULL, &byn_general);
    byn_release(&byn_general, (void*)out.out.ptr);
    byn_release(&byn_general, (void*)out.err.ptr);
    if (r != 0) return false;
    if (code) *code = out.exit_code;
    return true;
}

static uint32_t byn_io_run_impl(byn_str program, const byn_str* args, int64_t nargs, const byn_str* directory, const uint8_t* input,
                                int64_t ninput, const byn_str* env_keys, const byn_str* env_vals, const bool* env_unset, int64_t nenv,
                                int64_t timeout_ms, bool run_group, byn_process* out, int64_t* detail, byn_alloc* alloc) {
    uint32_t refused = byn_spawn_refuse(program, args, nargs, directory, env_keys, env_vals, env_unset, nenv);
    if (refused != 0) return refused;
    int64_t keep = timeout_ms >= 0 ? BYN_RUN_KEEP : -1;
    byn_capture streams[2] = {{{NULL, 0, 0}, NULL, 0, 0, 0, keep}, {{NULL, 0, 0}, NULL, 0, 0, 0, keep}};
    int outcome = BYN_WAIT_DONE;
    uint32_t raw = 0;
    byn_spawn_args a;
    uint32_t err = byn_spawn_prepare(program, args, nargs, directory, env_keys, env_vals, env_unset, nenv, &a);
    if (err != 0) return err;
#ifdef _WIN32
    (void)run_group; /* Windows runs are serial (spec 029 R3): an untimed child, as Io.run */
    err = byn_win_spawn(a.app, a.line, a.dir, a.env, input, ninput, timeout_ms, streams, &outcome, &raw);
    free(a.dir);
    free(a.env);
    if (err != 0) return err;
#else
    /* stdout, stderr, and with `input` stdin; [i][0] reads, [i][1] writes. */
    int npipes = ninput >= 0 ? 3 : 2;
    int pipes[3][2];
    int made = 0;
    for (; made < npipes; made++)
        if (pipe(pipes[made]) != 0) {
            err = byn_io_error(errno);
            break;
        }
    if (err != 0)
        for (int i = 0; i < made; i++) {
            close(pipes[i][0]);
            close(pipes[i][1]);
        }
    pid_t pid = 0;
    if (err == 0) {
        for (int i = 0; i < npipes; i++) {
            fcntl(pipes[i][0], F_SETFD, FD_CLOEXEC);
            fcntl(pipes[i][1], F_SETFD, FD_CLOEXEC);
        }
        int in = npipes == 3 ? pipes[2][0] : -1;
        /* With a timeout the child leads its own process group, so the kill reaches its children too; without one it
         * stays in ours, where it keeps terminal job control (a new group reading a shared terminal would get SIGTTIN).
         * A `runGroup` child leads its own group too, with no timeout. Either group is listed for forwarding: the
         * forwarded signals are blocked from before the start until the entry is written, and the child gets the mask
         * back (fork path: before exec; spawn path: POSIX_SPAWN_SETSIGMASK). A full list refuses the start. */
        bool group = timeout_ms >= 0 || run_group;
        sigset_t forward;
        sigset_t mask;
        byn_forward_set(&forward);
        int slot = 0;
        if (group) {
            sigprocmask(SIG_BLOCK, &forward, &mask);
            slot = byn_group_free();
        }
        int rc;
#ifdef __linux__
        /* Linux: a timed child always forks, for PR_SET_PDEATHSIG (decision 2026-12-03-016 item 4). */
        bool fork_path = group;
#else
        bool fork_path = run_group;
#endif
        if (slot < 0) rc = EAGAIN;
        else rc = byn_spawn_posix(&a, fork_path, group, false, timeout_ms >= 0, group ? &mask : NULL, in, pipes[0][1], pipes[1][1], &pid);
        if (group) {
            if (rc == 0) byn_group_add(slot, pid, run_group);
            sigprocmask(SIG_SETMASK, &mask, NULL);
        }
        close(pipes[0][1]);
        close(pipes[1][1]);
        if (in >= 0) close(in);
        if (rc != 0) {
            err = byn_io_error(rc);
            close(pipes[0][0]);
            close(pipes[1][0]);
            if (npipes == 3) close(pipes[2][1]);
        }
    }
    byn_spawn_free(&a);
    if (err != 0) return err;
    /* Drain both pipes and feed stdin together, so a child that fills one while we block on another cannot deadlock.
     * A child that exits without reading all its input must not kill us with SIGPIPE: the write fails instead. */
    struct pollfd fds[3] = {{pipes[0][0], POLLIN, 0}, {pipes[1][0], POLLIN, 0}, {-1, POLLOUT, 0}};
    struct sigaction ignore;
    struct sigaction previous;
    int64_t sent = 0;
    if (npipes == 3) {
        if (ninput == 0) close(pipes[2][1]);
        else {
            fds[2].fd = pipes[2][1];
            fcntl(fds[2].fd, F_SETFL, fcntl(fds[2].fd, F_GETFL) | O_NONBLOCK);
            memset(&ignore, 0, sizeof ignore);
            ignore.sa_handler = SIG_IGN;
            sigemptyset(&ignore.sa_mask);
            sigaction(SIGPIPE, &ignore, &previous);
        }
    }
    /* With a timeout, each expiry of the deadline moves one stage on (byn_run_expire); after the last we stop draining,
     * so a process that escaped the group cannot hold us. */
    int stage = 0;
    int64_t deadline = 0;
    if (timeout_ms >= 0) {
        /* Saturated: a timeout too long to count in nanoseconds never passes. */
        int64_t now = byn_io_monotonic_nanos();
        deadline = timeout_ms > (INT64_MAX - now) / 1000000 ? INT64_MAX : now + timeout_ms * 1000000;
    }
    int open = 2;
    while (open > 0 || fds[2].fd >= 0) {
        int wait = -1;
        if (timeout_ms >= 0) {
            int64_t left = deadline - byn_io_monotonic_nanos();
            int64_t ms = left <= 0 ? 0 : (left - 1) / 1000000 + 1;
            wait = ms > INT_MAX ? INT_MAX : (int)ms;
        }
        int ready = wait == 0 ? 0 : poll(fds, 3, wait);
        if (ready < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (ready == 0) {
            if (stage == 2) break;
            deadline = byn_run_expire(pid, &stage, byn_io_monotonic_nanos());
            continue;
        }
        for (int i = 0; i < 2; i++) {
            if (fds[i].fd < 0 || !(fds[i].revents & (POLLIN | POLLHUP | POLLERR))) continue;
            uint8_t buffer[4096];
            ssize_t got = read(fds[i].fd, buffer, sizeof buffer);
            if (got > 0) byn_capture_add(&streams[i], buffer, got);
            else if (got == 0 || errno != EINTR) {
                close(fds[i].fd);
                fds[i].fd = -1;
                open--;
            }
        }
        if (fds[2].fd >= 0 && (fds[2].revents & (POLLOUT | POLLHUP | POLLERR))) {
            int64_t want = ninput - sent > 65536 ? 65536 : ninput - sent;
            ssize_t put = write(fds[2].fd, input + sent, (size_t)want);
            if (put > 0) sent += put;
            if (sent == ninput || (put < 0 && errno != EINTR && errno != EAGAIN)) {
                close(fds[2].fd);
                fds[2].fd = -1;
            }
        }
    }
    for (int i = 0; i < 3; i++)
        if (fds[i].fd >= 0) close(fds[i].fd);
    if (npipes == 3 && ninput > 0) sigaction(SIGPIPE, &previous, NULL);
    /* A child can close both streams and run on, so with a timeout the reap keeps the same deadline: poll for its exit
     * every few milliseconds, expiring as above; once the last deadline passes the child is left unreaped (it could not
     * be killed) and the call is still `timeout`. Without a timeout a blocking wait reaps it. */
    int status = 0;
    sigset_t forward;
    sigset_t mask;
    byn_forward_set(&forward);
    /* The reap and the removal of the group's entry are one step with the forwarded signals blocked, so the handler never
     * sees an entry whose leader is reaped and whose id may be free. */
    while (timeout_ms >= 0) {
        sigprocmask(SIG_BLOCK, &forward, &mask);
        pid_t done = waitpid(pid, &status, WNOHANG);
        int e = errno;
        if (done == pid) byn_group_remove(pid);
        sigprocmask(SIG_SETMASK, &mask, NULL);
        if (done == pid) break;
        if (done < 0 && e != EINTR) {
            outcome = BYN_WAIT_FAILED;
            break;
        }
        int64_t now = byn_io_monotonic_nanos();
        if (now >= deadline) {
            if (stage == 2) break;
            deadline = byn_run_expire(pid, &stage, now);
            continue;
        }
        int64_t ms = (deadline - now - 1) / 1000000 + 1;
        /* A sleep: no descriptors, so it returns 0 when the time is up or -1 (EINTR) earlier, and either way we look again. */
        (void)poll(NULL, 0, ms > 10 ? 10 : (int)ms);
    }
    if (timeout_ms >= 0) {
        /* Left unreaped (it could not be killed) or a failed wait: the entry goes all the same. */
        sigprocmask(SIG_BLOCK, &forward, &mask);
        byn_group_remove(pid);
        sigprocmask(SIG_SETMASK, &mask, NULL);
    }
    if (stage > 0 && outcome != BYN_WAIT_FAILED) outcome = BYN_WAIT_TIMED_OUT;
    if (timeout_ms < 0 && run_group) {
        /* The leader stays a zombie (holding its id) until the entry is removed, blocked, with the reap. */
        siginfo_t info;
        bool failed = false;
        while (waitid(P_PID, (id_t)pid, &info, WEXITED | WNOWAIT) != 0)
            if (errno != EINTR) {
                failed = true;
                break;
            }
        sigprocmask(SIG_BLOCK, &forward, &mask);
        byn_group_remove(pid);
        while (!failed && waitpid(pid, &status, 0) < 0)
            if (errno != EINTR) failed = true;
        sigprocmask(SIG_SETMASK, &mask, NULL);
        if (failed) outcome = BYN_WAIT_FAILED;
    }
    while (timeout_ms < 0 && !run_group && waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            outcome = BYN_WAIT_FAILED;
            break;
        }
    }
    raw = (uint32_t)status;
#endif
    return byn_process_finish(streams, outcome, raw, out, detail, alloc);
}

uint32_t byn_io_run_batch(byn_str path, const byn_str* args, int64_t nargs, byn_process* out, byn_alloc* alloc) {
#ifdef _WIN32
    byn_str line;
    if (!byn_batch_cmdline(path, args, nargs, &line)) return BYN_IO_INVALID_INPUT;
    /* cmd.exe from the system directory: neither PATH nor %ComSpec% can redirect it. */
    wchar_t sys[MAX_PATH];
    UINT sn = GetSystemDirectoryW(sys, MAX_PATH);
    if (sn == 0 || sn >= MAX_PATH - 9) {
        free((void*)line.ptr);
        return byn_win_error(GetLastError());
    }
    wchar_t* app = (wchar_t*)malloc(sizeof(wchar_t) * (sn + 9));
    if (!app) byn_panic("out of memory", NULL, 0);
    memcpy(app, sys, sizeof(wchar_t) * sn);
    wcscpy(app + sn, L"\\cmd.exe");
    wchar_t* wline = byn_wide(line.ptr, line.len);
    free((void*)line.ptr);
    byn_capture streams[2] = {{{NULL, 0, 0}, NULL, 0, 0, 0, -1}, {{NULL, 0, 0}, NULL, 0, 0, 0, -1}};
    int outcome;
    uint32_t raw;
    uint32_t err = byn_win_spawn(app, wline, NULL, NULL, NULL, -1, -1, streams, &outcome, &raw);
    if (err != 0) return err;
    return byn_process_finish(streams, outcome, raw, out, NULL, alloc);
#else
    (void)path, (void)args, (void)nargs, (void)out, (void)alloc;
    return BYN_IO_UNSUPPORTED;
#endif
}

void byn_io_write(int32_t fd, byn_str s) {
    if (fd == 1) {
        byn_out(s.ptr, s.len);
        return;
    }
    byn_stdout_flush();
    fwrite(s.ptr, 1, (size_t)s.len, stderr);
    fflush(stderr);
}

int64_t byn_io_monotonic_nanos(void) {
#ifdef _WIN32
    LARGE_INTEGER count;
    LARGE_INTEGER freq;
    QueryPerformanceCounter(&count);
    QueryPerformanceFrequency(&freq);
    int64_t c = count.QuadPart;
    int64_t f = freq.QuadPart;
    return c / f * 1000000000 + c % f * 1000000000 / f;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000 + ts.tv_nsec;
#endif
}

#if defined(__linux__)
static int64_t byn_uptime_os(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_BOOTTIME, &ts) != 0) byn_panic("cannot read the uptime clock", NULL, 0);
    return (int64_t)ts.tv_sec * 1000000000 + ts.tv_nsec;
}
#elif defined(__APPLE__)
static int64_t byn_uptime_os(void) {
    /* The timebase is read on each call, so there is no shared state to initialize. */
    mach_timebase_info_data_t tb;
    if (mach_timebase_info(&tb) != KERN_SUCCESS || tb.denom == 0) byn_panic("cannot read the uptime clock", NULL, 0);
    uint64_t t = mach_continuous_time();
    return (int64_t)(t / tb.denom * tb.numer + t % tb.denom * tb.numer / tb.denom);
}
#elif defined(_WIN32)
static int64_t byn_uptime_os(void) {
    /* Looked up at run time from System32: x86_64-windows-gnu links it only with -lapi-ms-win-core-realtime-l1-1-1. */
    typedef VOID WINAPI byn_interrupt_time_fn(PULONGLONG t);
    HMODULE realtime = LoadLibraryExW(L"api-ms-win-core-realtime-l1-1-1.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    byn_interrupt_time_fn* byn_query_interrupt_time = realtime ? (byn_interrupt_time_fn*)(void (*)(void))GetProcAddress(realtime, "QueryInterruptTimePrecise") : NULL;
    if (!byn_query_interrupt_time) byn_panic("cannot read the uptime clock", NULL, 0);
    ULONGLONG t;
    byn_query_interrupt_time(&t);
    return (int64_t)t * 100;
}
#endif

#if defined(__linux__) || defined(__APPLE__) || defined(_WIN32)
static int64_t byn_sched_virtual_uptime(bool* simulated);

/* Under Io.Simulated the scheduler's virtual clock (spec 027 R12b), so `scope(until: Uptime.now() + d)` and
 * `Fiber.sleep` read one clock. */
int64_t byn_uptime_now(void) {
    bool simulated;
    int64_t t = byn_sched_virtual_uptime(&simulated);
    return simulated ? t : byn_uptime_os();
}
#endif

byn_time byn_time_now(void) {
#ifdef _WIN32
    FILETIME ft;
    GetSystemTimePreciseAsFileTime(&ft);
    int64_t ticks = (int64_t)(((uint64_t)ft.dwHighDateTime << 32) | ft.dwLowDateTime);
    return (byn_time){(ticks - BYN_FILETIME_EPOCH) * 100};
#else
    struct timespec ts;
    if (clock_gettime(CLOCK_REALTIME, &ts) != 0) byn_panic("the wall clock cannot be read", NULL, 0);
    return (byn_time){(int64_t)ts.tv_sec * 1000000000 + ts.tv_nsec};
#endif
}

/* ── Fibers ──────────────────────────────────────────────────────────────── */

#define BYN_FIBER_STACK ((size_t)1 << 20)
/* The main fiber's least stack, also when the thread's own size is unknown or unlimited: reserved, not committed, so a
   deep recursion (the checker on a type that expands without end, BYN2745) reaches its own limit before the guard page. */
#define BYN_FIBER_MAIN_STACK ((size_t)64 << 20)

#if defined(_WIN32)
#define BYN_FIBER_WINDOWS
#elif (defined(__x86_64__) || defined(__aarch64__)) && !defined(__FILC__)
/* Fil-C rejects inline assembly and has no ucontext: under it the runtime falls to the stub below, so the Fil-C gate
   (scripts/hardening/filc.sh) builds every case and lists the fiber cases as unchecked until a Fil-C backend exists. */
#define BYN_FIBER_ASM
#include <sys/mman.h>
#include <sys/resource.h>
#ifndef MAP_ANON
#define MAP_ANON 0x1000 /* <sys/mman.h> hides it under _POSIX_C_SOURCE on macOS; the value is the macOS header's */
#endif
#endif

/* The 027 T24 per-fiber items, kept in a fiber (or the thread) while it is switched out. The panic text is copied
 * only while a panic is in flight, as nothing reads it otherwise. */
typedef struct byn_fiber_saved {
    bool panicking;
    char panic_text[sizeof byn_panic_text];
    byn_panic_info panic_now;
    const char* panic_file;
    int panic_line;
    byn_panic_handler* panic_handlers;
    byn_alloc* context;
} byn_fiber_saved;

/* What the scheduler keeps in each fiber: its per-fiber items, its link in the ready queue, its wake time and
 * sleep sequence number while it is in the timer heap, where it is parked (BYN_PARK_*), its pending cancel's target
 * (NULL when none) and its innermost open scope, else the scope it was spawned into. */
#define BYN_FIBER_SCHED_FIELDS \
    byn_fiber_saved saved; \
    byn_fiber* queued; \
    byn_timer timer; \
    int parked; \
    byn_scope* cancel; \
    byn_scope* scope; \
    byn_shield* shield; \
    byn_channel* chan; \
    void* chan_wait; \
    struct byn_sched_state* sched; /* the scheduler whose queue it is made ready on, NULL for the current one */ \
    const char* site_name; /* the deadlock panic's fiber name and source location (spec 027 D7), NULL when unnamed */ \
    const char* site_file; \
    int site_line; \
    const char* waits_on; /* the operation it is parked on, for that panic */ \
    byn_fiber* live_prev; /* its scheduler's live list */ \
    byn_fiber* live_next; \
    uint64_t id; /* unique in the process, never 0; set by byn_sched_spawn (spec 027 P1) */ \
    struct byn_worker* home; /* the worker it was placed on and never leaves (L065), NULL outside a worker set */ \
    uint64_t park_seq; /* counts its parks, so a cross-worker wake applies only to the park it settled */ \
    uint64_t wake_seq; /* atomic: the park a cross-worker wake settled (byn_sched_wake_at) */ \
    int64_t wake_posted; /* atomic: a wake message for it is in its home's inbox, so no second one is posted */

#if defined(BYN_FIBER_WINDOWS)

struct byn_fiber {
    void* handle;
    byn_fiber* creator;
    byn_fiber_fn* fn;
    void* arg;
    bool done;
    size_t size; /* its stack size: BYN_FIBER_STACK, or byn_fiber_main_stack() for main */
    byn_fiber* next; /* the next cached fiber */
    BYN_FIBER_SCHED_FIELDS
};

/* A cached Windows fiber is the whole fiber, as one cannot be given a new entry: its entry loops, each pass running
 * the fn it was given last. A fiber destroyed before it is done is deleted, never cached. */
static _Thread_local byn_fiber* byn_fiber_cache;
static _Thread_local int byn_fiber_cached;

#elif defined(BYN_FIBER_ASM)

/* A fiber lives at the top of its mapping: one guard page, then `size` bytes of stack with this struct at their top.
 * mmap reserves the stack; its pages are committed as the fiber first touches them. */
struct byn_fiber {
    void* sp; /* the saved stack pointer, with the callee-saved registers pushed below the return address */
    byn_fiber* creator;
    byn_fiber_fn* fn;
    void* arg;
    bool done;
    char* base;
    size_t size; /* its stack size: BYN_FIBER_STACK, or byn_fiber_main_stack() for main */
    BYN_FIBER_SCHED_FIELDS
};

static _Thread_local char* byn_fiber_cache[BYN_FIBER_CACHE_MAX];
static _Thread_local int byn_fiber_cached;

/* byn_fiber_swap(&from->sp, to->sp) saves the callee-saved registers on the running stack, stores its stack pointer
 * and resumes the stack `to`, which either byn_fiber_swap or byn_fiber_create left. A new fiber's frame returns into
 * byn_fiber_entry, which calls its start function (x86-64 r13, AArch64 x20) with the fiber (r12, x19). */
void byn_fiber_swap(void** save, void* to);
void byn_fiber_entry(void);

#ifdef __APPLE__
#define BYN_ASM_FN(name) ".globl _" #name "\n.p2align 4\n_" #name ":\n"
#else
#define BYN_ASM_FN(name) ".globl " #name "\n.type " #name ", %function\n.p2align 4\n" #name ":\n"
#endif

#if defined(__x86_64__)
/* SysV: rbx, rbp, r12-r15 and rsp, the MXCSR control bits and the x87 control word are callee-saved. */
__asm__(".text\n" BYN_ASM_FN(byn_fiber_swap) /* x86-64 */
        "pushq %rbp\n"
        "pushq %rbx\n"
        "pushq %r12\n"
        "pushq %r13\n"
        "pushq %r14\n"
        "pushq %r15\n"
        "subq $8, %rsp\n"
        "stmxcsr (%rsp)\n"
        "fnstcw 4(%rsp)\n"
        "movq %rsp, (%rdi)\n"
        "movq %rsi, %rsp\n"
        "ldmxcsr (%rsp)\n"
        "fldcw 4(%rsp)\n"
        "addq $8, %rsp\n"
        "popq %r15\n"
        "popq %r14\n"
        "popq %r13\n"
        "popq %r12\n"
        "popq %rbx\n"
        "popq %rbp\n"
        "ret\n"
        BYN_ASM_FN(byn_fiber_entry)
        "movq %r12, %rdi\n"
        "callq *%r13\n"
        "ud2\n");
#define BYN_FIBER_FRAME 80 /* the 64 bytes byn_fiber_swap pops, then 16 so the call in byn_fiber_entry is aligned */
#else
/* AAPCS64: x19-x28, fp (x29), lr (x30), sp and the low halves of v8-v15 (d8-d15) are callee-saved. */
__asm__(".text\n" BYN_ASM_FN(byn_fiber_swap) /* AArch64 */
        "sub sp, sp, #160\n"
        "stp x19, x20, [sp, #0]\n"
        "stp x21, x22, [sp, #16]\n"
        "stp x23, x24, [sp, #32]\n"
        "stp x25, x26, [sp, #48]\n"
        "stp x27, x28, [sp, #64]\n"
        "stp x29, x30, [sp, #80]\n"
        "stp d8, d9, [sp, #96]\n"
        "stp d10, d11, [sp, #112]\n"
        "stp d12, d13, [sp, #128]\n"
        "stp d14, d15, [sp, #144]\n"
        "mov x9, sp\n"
        "str x9, [x0]\n"
        "mov sp, x1\n"
        "ldp x19, x20, [sp, #0]\n"
        "ldp x21, x22, [sp, #16]\n"
        "ldp x23, x24, [sp, #32]\n"
        "ldp x25, x26, [sp, #48]\n"
        "ldp x27, x28, [sp, #64]\n"
        "ldp x29, x30, [sp, #80]\n"
        "ldp d8, d9, [sp, #96]\n"
        "ldp d10, d11, [sp, #112]\n"
        "ldp d12, d13, [sp, #128]\n"
        "ldp d14, d15, [sp, #144]\n"
        "add sp, sp, #160\n"
        "ret\n"
        BYN_ASM_FN(byn_fiber_entry)
        "mov x0, x19\n"
        "blr x20\n"
        "brk #0\n");
#define BYN_FIBER_FRAME 160
#endif

static size_t byn_fiber_page(void) {
    static size_t page; /* every thread stores the same value, so a relaxed race is harmless (spec 027 P7) */
    size_t got = __atomic_load_n(&page, __ATOMIC_RELAXED);
    if (!got) {
        long n = sysconf(_SC_PAGESIZE);
        got = n > 0 ? (size_t)n : 4096;
        __atomic_store_n(&page, got, __ATOMIC_RELAXED);
    }
    return got;
}

#else

struct byn_fiber {
    byn_fiber* creator;
    bool done;
    BYN_FIBER_SCHED_FIELDS
};

#endif

/* The thread itself, as the creator of the fibers it creates; byn_fiber_now is NULL while it runs. */
static _Thread_local byn_fiber byn_fiber_thread;
static _Thread_local byn_fiber* byn_fiber_now;

static byn_fiber* byn_fiber_self(void) {
    return byn_fiber_now ? byn_fiber_now : &byn_fiber_thread;
}

/* Saves the per-fiber items into `from` and restores them from `to`; every switch calls it just before it moves. */
static void byn_fiber_swap_state(byn_fiber* from, byn_fiber* to) {
    byn_fiber_saved* s = &from->saved;
    s->panicking = byn_panicking;
    /* A message kept whole (byn_panic_raise_as `owned`) is not in byn_panic_text: its pointer is saved as it is. */
    if (byn_panicking && byn_panic_now.message.ptr == (const uint8_t*)byn_panic_text)
        memcpy(s->panic_text, byn_panic_text, (size_t)byn_panic_now.message.len);
    s->panic_now = byn_panic_now;
    s->panic_file = byn_panic_file;
    s->panic_line = byn_panic_line;
    s->panic_handlers = byn_panic_handlers;
    s->context = byn_context;
    s = &to->saved;
    byn_panicking = s->panicking;
    if (s->panicking && s->panic_now.message.ptr == (const uint8_t*)byn_panic_text)
        memcpy(byn_panic_text, s->panic_text, (size_t)s->panic_now.message.len);
    byn_panic_now = s->panic_now;
    byn_panic_file = s->panic_file;
    byn_panic_line = s->panic_line;
    byn_panic_handlers = s->panic_handlers;
    byn_context = s->context;
}

void byn_fiber_return(void) {
    byn_fiber* f = byn_fiber_self();
    if (!f->creator) byn_panic("fiber return outside a fiber", NULL, 0);
    byn_fiber_switch(f->creator);
}

bool byn_fiber_done(const byn_fiber* f) {
    return f->done;
}

int byn_fiber_cache_count(void) {
#if defined(BYN_FIBER_WINDOWS) || defined(BYN_FIBER_ASM)
    return byn_fiber_cached;
#else
    return 0;
#endif
}

#if defined(BYN_FIBER_WINDOWS)

static void WINAPI byn_fiber_main(void* p) {
    byn_fiber* f = p;
    for (;;) {
        f->fn(f->arg);
        f->done = true;
        byn_fiber_return();
    }
}

size_t byn_fiber_main_stack(void) {
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)GetModuleHandleW(NULL);
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)((char*)dos + dos->e_lfanew);
    size_t reserve = (size_t)nt->OptionalHeader.SizeOfStackReserve;
    return reserve > BYN_FIBER_MAIN_STACK ? reserve : BYN_FIBER_MAIN_STACK;
}

byn_fiber* byn_fiber_create_sized(byn_fiber_fn* fn, void* arg, size_t size) {
    if (!byn_fiber_thread.handle) {
        byn_fiber_thread.handle = IsThreadAFiber() ? GetCurrentFiber() : ConvertThreadToFiberEx(NULL, FIBER_FLAG_FLOAT_SWITCH);
        if (!byn_fiber_thread.handle) byn_panic("cannot make the thread a fiber", NULL, 0);
    }
    byn_fiber* f = size == BYN_FIBER_STACK ? byn_fiber_cache : NULL;
    if (f) {
        byn_fiber_cache = f->next;
        byn_fiber_cached--;
    } else {
        f = calloc(1, sizeof *f);
        if (!f) byn_panic("out of memory", NULL, 0);
        f->handle = CreateFiberEx(0, size, FIBER_FLAG_FLOAT_SWITCH, byn_fiber_main, f);
        if (!f->handle) byn_panic("out of memory", NULL, 0);
        f->size = size;
    }
    f->creator = byn_fiber_self();
    f->fn = fn;
    f->arg = arg;
    f->done = false;
    f->next = NULL;
    f->saved = (byn_fiber_saved){.context = byn_context};
    f->queued = NULL;
    f->parked = 0;
    f->cancel = NULL;
    f->scope = NULL;
    return f;
}

void byn_fiber_switch(byn_fiber* to) {
    byn_fiber* from = byn_fiber_self();
    if (to == from) return;
    if (to->done) byn_panic("switch to a finished fiber", NULL, 0);
    byn_fiber_swap_state(from, to);
    byn_fiber_now = to == &byn_fiber_thread ? NULL : to;
    SwitchToFiber(to->handle);
}

void byn_fiber_destroy(byn_fiber* f) {
    if (f == byn_fiber_self()) byn_panic("destroy of the running fiber", NULL, 0);
    if (f->done && f->size == BYN_FIBER_STACK && byn_fiber_cached < BYN_FIBER_CACHE_MAX) {
        f->next = byn_fiber_cache;
        byn_fiber_cache = f;
        byn_fiber_cached++;
        return;
    }
    DeleteFiber(f->handle);
    free(f);
}

void* byn_fiber_guard(const byn_fiber* f) {
    (void)f;
    return NULL;
}

#elif defined(BYN_FIBER_ASM)

static void byn_fiber_start(byn_fiber* f) {
    f->fn(f->arg);
    f->done = true;
    byn_fiber_return();
    abort(); /* a done fiber is never resumed */
}

size_t byn_fiber_main_stack(void) {
    struct rlimit rl;
    if (getrlimit(RLIMIT_STACK, &rl) == 0 && rl.rlim_cur != RLIM_INFINITY && rl.rlim_cur > BYN_FIBER_MAIN_STACK)
        return ((size_t)rl.rlim_cur + byn_fiber_page() - 1) & ~(byn_fiber_page() - 1);
    return BYN_FIBER_MAIN_STACK;
}

byn_fiber* byn_fiber_create_sized(byn_fiber_fn* fn, void* arg, size_t size) {
    size_t page = byn_fiber_page();
    char* base;
    if (size == BYN_FIBER_STACK && byn_fiber_cached > 0) base = byn_fiber_cache[--byn_fiber_cached];
    else {
        base = mmap(NULL, page + size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
        if (base == MAP_FAILED) byn_panic("out of memory", NULL, 0);
        if (mprotect(base, page, PROT_NONE) != 0) byn_panic("cannot protect a fiber stack", NULL, 0);
    }
    byn_fiber* f = (byn_fiber*)(base + page + size - ((sizeof(byn_fiber) + 15) & ~(size_t)15));
    *f = (byn_fiber){.creator = byn_fiber_self(), .fn = fn, .arg = arg, .base = base, .size = size, .saved.context = byn_context};
    uint64_t* sp = (uint64_t*)((char*)f - BYN_FIBER_FRAME);
    memset(sp, 0, BYN_FIBER_FRAME);
#if defined(__x86_64__)
    sp[0] = 0x1F80 | (uint64_t)0x037F << 32; /* the default MXCSR, then the default x87 control word */
    sp[3] = (uint64_t)(uintptr_t)byn_fiber_start; /* r13 */
    sp[4] = (uint64_t)(uintptr_t)f; /* r12 */
    sp[7] = (uint64_t)(uintptr_t)byn_fiber_entry; /* the return address */
#else
    sp[0] = (uint64_t)(uintptr_t)f; /* x19 */
    sp[1] = (uint64_t)(uintptr_t)byn_fiber_start; /* x20 */
    sp[11] = (uint64_t)(uintptr_t)byn_fiber_entry; /* x30 */
#endif
    f->sp = sp;
    return f;
}

void byn_fiber_switch(byn_fiber* to) {
    byn_fiber* from = byn_fiber_self();
    if (to == from) return;
    if (to->done) byn_panic("switch to a finished fiber", NULL, 0);
    byn_fiber_swap_state(from, to);
    byn_fiber_now = to == &byn_fiber_thread ? NULL : to;
    byn_fiber_swap(&from->sp, to->sp);
}

void byn_fiber_destroy(byn_fiber* f) {
    if (f == byn_fiber_self()) byn_panic("destroy of the running fiber", NULL, 0);
    if (f->size == BYN_FIBER_STACK && byn_fiber_cached < BYN_FIBER_CACHE_MAX) byn_fiber_cache[byn_fiber_cached++] = f->base;
    else munmap(f->base, byn_fiber_page() + f->size);
}

void* byn_fiber_guard(const byn_fiber* f) {
    return f->base;
}

#else

size_t byn_fiber_main_stack(void) {
    return BYN_FIBER_MAIN_STACK;
}

byn_fiber* byn_fiber_create_sized(byn_fiber_fn* fn, void* arg, size_t size) {
    (void)fn;
    (void)arg;
    (void)size;
    byn_panic("fibers are not supported on this target", NULL, 0);
}

void byn_fiber_switch(byn_fiber* to) {
    (void)to;
    byn_panic("fibers are not supported on this target", NULL, 0);
}

void byn_fiber_destroy(byn_fiber* f) {
    (void)f;
}

void* byn_fiber_guard(const byn_fiber* f) {
    (void)f;
    return NULL;
}

#endif

byn_fiber* byn_fiber_create(byn_fiber_fn* fn, void* arg) {
    return byn_fiber_create_sized(fn, arg, BYN_FIBER_STACK);
}

/* ── Scheduler ───────────────────────────────────────────────────────────── */

/* One scheduler's state. A thread has its outermost one; `provide io: X { … }` (spec 027 R12b, T95) swaps in a new one
 * for its block and the outer one back after it, so the outer scheduler's fibers, timers and clock wait meanwhile. */
typedef struct byn_sched_state {
    /* The fiber running the scheduler loop, NULL when none runs; each scheduled fiber is switched to from it and back. */
    byn_fiber* home;
    byn_fiber* head;
    byn_fiber* tail;
    /* A binary min-heap by (wake, seq) of sleeping fibers and armed scope deadlines. */
    byn_timer** timers;
    int64_t ntimers;
    int64_t cap;
    uint64_t seq;
    /* The clock hook (byn_sched_set_clock). */
    int64_t (*now)(void);
    void (*wait)(int64_t until);
    /* BYN_IO_EVENTED, BYN_IO_BLOCKING or BYN_IO_SIMULATED. */
    int kind;
    /* Io.Simulated's virtual clock, in nanoseconds from 0 when the scheduler starts. */
    int64_t virtual_now;
    /* Every fiber of this scheduler that has not ended, oldest first, for the deadlock panic. */
    byn_fiber* live_first;
    byn_fiber* live_last;
    /* A `provide io:` block's scheduler: the scheduler current before it, else NULL. */
    struct byn_sched_state* outer;
    /* The block's entering fiber, parked at the block's exit until every other fiber of the block has ended. */
    byn_fiber* exit_waiter;
} byn_sched_state;

static _Thread_local byn_sched_state byn_sched_outermost;
static _Thread_local byn_sched_state* byn_sched_current;

static byn_sched_state* byn_sched_state_now(void) {
    return byn_sched_current ? byn_sched_current : &byn_sched_outermost;
}

#define byn_sched_home (byn_sched_state_now()->home)
#define byn_sched_head (byn_sched_state_now()->head)
#define byn_sched_tail (byn_sched_state_now()->tail)
#define byn_sched_timers (byn_sched_state_now()->timers)
#define byn_sched_ntimers (byn_sched_state_now()->ntimers)
#define byn_sched_cap (byn_sched_state_now()->cap)
#define byn_sched_seq (byn_sched_state_now()->seq)

/* Where a fiber is parked, so a cancel can wake it. */
#define BYN_PARK_NONE 0
#define BYN_PARK_TIMER 1
#define BYN_PARK_FD 2
#define BYN_PARK_CHILD 3
#define BYN_PARK_SCOPE 4
#define BYN_PARK_CHANNEL 5
/* A shielded child wait with a time bound (a dropped child's kill-wait, T111): on the timer heap and the live list at
 * once; a cancel leaves it parked. */
#define BYN_PARK_SHIELD 6
/* Waiting its turn to read stdin (T104). */
#define BYN_PARK_STDIN 7

/* Where a fiber waits on another fiber: the operation the deadlock panic names (spec 027 D7). */
#define BYN_PARK_INLINE 8 /* Io.Blocking: a parent waiting for the child its `spawn` runs inline */
#define BYN_PARK_PROVIDE 9 /* the end of a `provide io:` block, waiting for the block's other fibers (T95) */
#define BYN_PARK_POST 10 /* byn_sched_await_post: a wake message from another worker (spec 027 P1) */

static int64_t byn_sched_now(void) {
    byn_sched_state* st = byn_sched_state_now();
    return st->now ? st->now() : byn_io_monotonic_nanos();
}

static void byn_loop_poll(int timeout_ms);
static bool byn_loop_busy(void);
static void byn_scope_expire(byn_scope* s);
static void byn_shield_expire(byn_shield* sh);
static bool byn_shield_hold(byn_fiber* f, byn_scope* target);
static void byn_channel_unpark(byn_fiber* f);
static void byn_loop_unpark(byn_fiber* f);
static void byn_stdin_unpark(byn_fiber* f);
static void byn_stdin_release(void);

/* The one wait while no fiber is runnable: until the earliest wake, or INT64_MAX when no fiber sleeps. It is the
 * event loop's wait (poll on POSIX, T27; the completion port on Windows, T28), which also returns when a parked
 * descriptor or child is ready. */
static void byn_sched_os_wait(int64_t until) {
    int timeout = -1;
    if (until != INT64_MAX) {
        int64_t d = until - byn_sched_now();
        int64_t ms = d <= 0 ? 0 : d / 1000000 + (d % 1000000 != 0); /* rounded up, so the wait never ends early */
        timeout = ms > INT_MAX ? INT_MAX : (int)ms;
    }
    byn_loop_poll(timeout);
}

static void byn_sched_wait(int64_t until) {
    byn_sched_state* st = byn_sched_state_now();
    if (st->wait) st->wait(until);
    else byn_sched_os_wait(until);
}

void byn_sched_set_clock(int64_t (*now)(void), void (*wait)(int64_t until)) {
    byn_sched_state* st = byn_sched_state_now();
    st->now = now;
    st->wait = wait;
}

/* ── Workers: records and residents (spec 027 P1) ────────────────────────── */

/* An inbox message. WAKE: a structure settled the park numbered `seq` of fiber `id` (byn_sched_wake_at). POST:
 * byn_sched_post. SPAWN: create fiber `id` running fn(arg). STOP: the worker ends once nothing is left to run. */
#define BYN_MSG_WAKE 1
#define BYN_MSG_POST 2
#define BYN_MSG_SPAWN 3
#define BYN_MSG_STOP 4
#define BYN_MSG_CANCEL_CELL 5 /* p: a shared handle of a cancel cell; cancel this worker's scopes on it (P4) */
#define BYN_MSG_CANCEL_CHILD 6 /* p: the target scope; cancel fiber `id` with it (P4) */
typedef struct byn_msg {
    int kind;
    uint64_t id;
    byn_fiber_fn* fn;
    void* arg;
    void* p;
    struct byn_msg* next;
} byn_msg;

struct byn_worker_set;

struct byn_worker {
    int64_t index; /* its place in its pool: 0 is the thread that started the set */
    bool compute;
    bool own; /* a thread this runtime started (worker 0 is the thread that started a set) */
    struct byn_worker_set* set; /* the set that started it (for worker 0: the first one started on its thread) */
    byn_lock lock; /* the inbox and the start */
    byn_msg* head; /* the inbox, oldest first, under lock */
    byn_msg* tail;
    int64_t pending; /* atomic: the inbox may hold messages */
    int64_t stop; /* atomic: the stop message was posted */
    int64_t started; /* atomic: its thread runs (worker 0: always) */
    int64_t resident; /* atomic: fibers placed here and not yet ended */
    int64_t delivered; /* atomic, for tests */
    int64_t dropped;
#ifndef _WIN32
    pthread_t thread;
    int wake[2]; /* its wake pipe; worker 0's is its thread's byn_loop_wake */
#endif
    /* Owner thread only: its resident fibers by id, open addressing with linear probing (NULL empty). */
    byn_fiber** table;
    int64_t tcap;
    int64_t tcount;
};

/* This thread's worker (NULL outside any set) and its innermost set. */
static _Thread_local byn_worker* byn_worker_now;
static _Thread_local struct byn_worker_set* byn_worker_set_now;
static uint64_t byn_fiber_next_id;
static int64_t byn_worker_alive;
void (*byn_worker_exit_hook)(int64_t index, bool compute, int cached_before, int cached_after);

static int64_t byn_worker_slot(const byn_worker* w, uint64_t id) {
    return (int64_t)((id * UINT64_C(0x9E3779B97F4A7C15)) >> 17) & (w->tcap - 1);
}

static byn_fiber* byn_worker_find(const byn_worker* w, uint64_t id) {
    if (w->tcap == 0) return NULL;
    for (int64_t i = byn_worker_slot(w, id);; i = (i + 1) & (w->tcap - 1)) {
        byn_fiber* f = w->table[i];
        if (!f) return NULL;
        if (f->id == id) return f;
    }
}

static void byn_worker_table_put(byn_worker* w, byn_fiber* f) {
    if ((w->tcount + 1) * 2 > w->tcap) {
        int64_t cap = w->tcap ? w->tcap * 2 : 64;
        byn_fiber** old = w->table;
        int64_t oldcap = w->tcap;
        w->table = calloc((size_t)cap, sizeof *w->table);
        if (!w->table) byn_panic("out of memory", NULL, 0);
        w->tcap = cap;
        for (int64_t i = 0; i < oldcap; i++)
            if (old[i]) {
                int64_t j = byn_worker_slot(w, old[i]->id);
                while (w->table[j]) j = (j + 1) & (cap - 1);
                w->table[j] = old[i];
            }
        free(old);
    }
    int64_t i = byn_worker_slot(w, f->id);
    while (w->table[i]) i = (i + 1) & (w->tcap - 1);
    w->table[i] = f;
    w->tcount++;
}

/* Removes f, shifting later entries of its probe run back so no tombstone is left. */
static void byn_worker_table_drop(byn_worker* w, const byn_fiber* f) {
    if (w->tcap == 0) return;
    int64_t i = byn_worker_slot(w, f->id), mask = w->tcap - 1;
    while (w->table[i] && w->table[i] != f) i = (i + 1) & mask;
    if (!w->table[i]) return;
    w->table[i] = NULL;
    w->tcount--;
    for (int64_t j = (i + 1) & mask; w->table[j]; j = (j + 1) & mask) {
        int64_t home = byn_worker_slot(w, w->table[j]->id);
        /* the entry at j may move to the hole at i when its home is not cyclically within (i, j] */
        bool stays = i <= j ? (home > i && home <= j) : (home > i || home <= j);
        if (stays) continue;
        w->table[i] = w->table[j];
        w->table[j] = NULL;
        i = j;
    }
}

/* A fiber made by byn_sched_spawn on this thread: its id unless the placing worker gave one, its home and its entry in
 * the home's resident table. A remote placement counted it already (byn_worker_spawn). */
static void byn_worker_adopt(byn_fiber* f, uint64_t id, bool counted) {
    f->id = id ? id : (uint64_t)byn_atomic_add((int64_t*)&byn_fiber_next_id, 1);
    f->home = byn_worker_now;
    f->park_seq = 0;
    f->wake_seq = 0;
    f->wake_posted = 0;
    if (!f->home) return;
    if (!counted) byn_atomic_add(&f->home->resident, 1);
    byn_worker_table_put(f->home, f);
}

/* A fiber of this thread ended: it leaves its home's table and count, so a later message for its id is dropped. */
static void byn_worker_forget(byn_fiber* f) {
    if (!f->home) return;
    byn_worker_table_drop(f->home, f);
    byn_atomic_add(&f->home->resident, -1);
    f->home = NULL;
}

/* Makes f ready on its own scheduler's queue: an outer scheduler's fiber woken while a `provide io:` block runs waits
 * in the outer queue until the block ends. */
static void byn_sched_push(byn_fiber* f) {
#ifdef BYN_DEBUG
    if (f->home && f->home != byn_worker_now) byn_panic("a fiber was made ready off its home worker (L065)", NULL, 0);
#endif
    byn_sched_state* st = f->sched ? f->sched : byn_sched_state_now();
    f->parked = BYN_PARK_NONE;
    f->queued = NULL;
    if (st->tail) st->tail->queued = f;
    else st->head = f;
    st->tail = f;
}

/* The interleaving fuzz's schedule seed (spec 027, tools/fuzz/region-gen-check.sh): BAYAN_SCHED_SEED, read when the
 * outermost scheduler starts (byn_sched_run_io). Set, byn_sched_pop takes a ready fiber picked by splitmix64 from it
 * instead of the queue head, so one seed replays one order; unset or empty, the queue stays FIFO. */
static _Thread_local bool byn_sched_seeded;
static _Thread_local uint64_t byn_sched_rng;

static uint64_t byn_sched_rng_next(void) {
    uint64_t z = (byn_sched_rng += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

static void byn_sched_seed_read(void) {
    const char* v = getenv("BAYAN_SCHED_SEED");
    byn_sched_seeded = false;
    if (!v || !*v) return;
    uint64_t n = 0;
    for (const char* c = v; *c; c++) {
        if (*c < '0' || *c > '9') return; /* not a decimal u64: FIFO */
        n = n * 10 + (uint64_t)(*c - '0');
    }
    byn_sched_rng = n;
    byn_sched_seeded = true;
}

static byn_fiber* byn_sched_pop(void) {
    byn_fiber* f = byn_sched_head;
    if (f && byn_sched_seeded && f->queued) {
        int64_t n = 0;
        for (byn_fiber* g = f; g; g = g->queued) n++;
        int64_t k = (int64_t)(byn_sched_rng_next() % (uint64_t)n);
        if (k > 0) {
            byn_fiber* prev = f;
            while (--k > 0) prev = prev->queued;
            f = prev->queued;
            prev->queued = f->queued;
            if (byn_sched_tail == f) byn_sched_tail = prev;
            f->queued = NULL;
            return f;
        }
    }
    if (f) {
        byn_sched_head = f->queued;
        if (!byn_sched_head) byn_sched_tail = NULL;
    }
    return f;
}

static bool byn_sched_before(const byn_timer* a, const byn_timer* b) {
    return a->wake < b->wake || (a->wake == b->wake && a->seq < b->seq);
}

static void byn_sched_heap_swap(int64_t i, int64_t j) {
    byn_timer* t = byn_sched_timers[i];
    byn_sched_timers[i] = byn_sched_timers[j];
    byn_sched_timers[j] = t;
    byn_sched_timers[i]->index = i;
    byn_sched_timers[j]->index = j;
}

static void byn_sched_heap_up(int64_t i) {
    while (i > 0 && byn_sched_before(byn_sched_timers[i], byn_sched_timers[(i - 1) / 2])) {
        byn_sched_heap_swap(i, (i - 1) / 2);
        i = (i - 1) / 2;
    }
}

static void byn_sched_heap_down(int64_t i) {
    for (;;) {
        int64_t l = 2 * i + 1, r = l + 1, m = i;
        if (l < byn_sched_ntimers && byn_sched_before(byn_sched_timers[l], byn_sched_timers[m])) m = l;
        if (r < byn_sched_ntimers && byn_sched_before(byn_sched_timers[r], byn_sched_timers[m])) m = r;
        if (m == i) break;
        byn_sched_heap_swap(i, m);
        i = m;
    }
}

static void byn_sched_heap_push(byn_timer* f) {
    if (byn_sched_ntimers == byn_sched_cap) {
        int64_t cap = byn_sched_cap ? byn_sched_cap * 2 : 16;
        byn_timer** t = realloc(byn_sched_timers, (size_t)cap * sizeof *t);
        if (!t) byn_panic("out of memory", NULL, 0);
        byn_sched_timers = t;
        byn_sched_cap = cap;
    }
    f->index = byn_sched_ntimers;
    f->heap = byn_sched_state_now();
    byn_sched_timers[byn_sched_ntimers++] = f;
    byn_sched_heap_up(byn_sched_ntimers - 1);
}

/* Takes the entry at i out of the heap. */
static byn_timer* byn_sched_heap_take(int64_t i) {
    byn_timer* f = byn_sched_timers[i];
    byn_sched_timers[i] = byn_sched_timers[--byn_sched_ntimers];
    f->index = -1;
    if (i < byn_sched_ntimers) {
        byn_sched_timers[i]->index = i;
        byn_sched_heap_up(i);
        byn_sched_heap_down(i);
    }
    return f;
}

static byn_timer* byn_sched_heap_pop(void) {
    return byn_sched_heap_take(0);
}

/* Takes t off the heap it is on, if any: its own scheduler's, which during a `provide io:` block is not the current
 * one for an outer fiber's sleep or kill-wait, or an outer scope's deadline. */
static void byn_sched_timer_take(byn_timer* t) {
    if (t->index < 0) return;
    byn_sched_state* cur = byn_sched_current;
    if (t->heap) byn_sched_current = t->heap;
    byn_sched_heap_take(t->index);
    byn_sched_current = cur;
}

/* Makes a fiber parked on a child ready; a shielded kill-wait also leaves the timer heap. */
static void byn_sched_wake_child_waiter(byn_fiber* f) {
    if (f->parked == BYN_PARK_SHIELD) byn_sched_timer_take(&f->timer);
    byn_sched_push(f);
}

/* Whether the running code is a fiber byn_sched_run switched to, whose waits park; elsewhere they block the thread. */
static bool byn_sched_in_fiber(void) {
    return byn_sched_home && byn_fiber_self() != byn_sched_home;
}

static void byn_sched_check(const char* what) {
    if (!byn_sched_home || byn_fiber_self() == byn_sched_home) byn_panic(what, NULL, 0);
}

/* Puts f at the end of the current scheduler's live list. */
static void byn_sched_live_link(byn_fiber* f) {
    byn_sched_state* st = byn_sched_state_now();
    f->live_next = NULL;
    f->live_prev = st->live_last;
    if (st->live_last) st->live_last->live_next = f;
    else st->live_first = f;
    st->live_last = f;
}

static void byn_sched_live_unlink(byn_fiber* f) {
    byn_sched_state* st = f->sched ? f->sched : byn_sched_state_now();
    if (f->live_prev) f->live_prev->live_next = f->live_next;
    else if (st->live_first == f) st->live_first = f->live_next;
    if (f->live_next) f->live_next->live_prev = f->live_prev;
    else if (st->live_last == f) st->live_last = f->live_prev;
    f->live_prev = f->live_next = NULL;
}

static byn_fiber* byn_sched_spawn_id(byn_fiber_fn* fn, void* arg, size_t size, uint64_t id) {
    byn_fiber* f = byn_fiber_create_sized(fn, arg, size);
    byn_worker_adopt(f, id, id != 0);
    f->sched = byn_sched_state_now();
    f->site_name = f->site_file = NULL;
    f->site_line = 0;
    f->waits_on = NULL;
    byn_sched_live_link(f);
    byn_sched_push(f);
    return f;
}

byn_fiber* byn_sched_spawn(byn_fiber_fn* fn, void* arg) {
    return byn_sched_spawn_id(fn, arg, BYN_FIBER_STACK, 0);
}

byn_fiber* byn_sched_spawn_main(byn_fiber_fn* fn, void* arg) {
    return byn_sched_spawn_id(fn, arg, byn_fiber_main_stack(), 0);
}

uint64_t byn_fiber_id(const byn_fiber* f) {
    return f->id;
}

void byn_sched_site(byn_fiber* f, const char* name, const char* file, int line) {
    f->site_name = name;
    f->site_file = file;
    f->site_line = line;
}

/* Appends `fiber `name` (file:line)` for f to text at *len, never past cap. */
static void byn_sched_fiber_label(char* text, size_t cap, size_t* len, const byn_fiber* f) {
    if (*len >= cap) return;
    const char* name = f->site_name ? f->site_name : "?";
    int n = f->site_file ? snprintf(text + *len, cap - *len, "fiber `%s` (%s:%d)", name, f->site_file, f->site_line)
                         : snprintf(text + *len, cap - *len, "fiber `%s`", name);
    if (n > 0) *len += (size_t)n < cap - *len ? (size_t)n : cap - *len - 1;
}

/* The deadlock panic (spec 027 D7, §13.1): f waits on its operation and no running fiber can complete it. Below that
 * line, every other parked fiber of the scheduler and where it waits, oldest first, at most 16 (decision 7A). The
 * text is sized to the panic buffer: a line that would not fit, and every one after it, counts toward the `more` line,
 * for which room is kept. */
static BYN_NORETURN void byn_sched_deadlock(const byn_fiber* f) {
    char text[sizeof byn_panic_text];
    enum { more_room = 48 };
    size_t len = 0;
    byn_sched_fiber_label(text, sizeof text - more_room, &len, f);
    int n = snprintf(text + len, sizeof text - more_room - len, " waits on `%s`, which no running fiber can complete",
                     f->waits_on ? f->waits_on : "?");
    if (n > 0) len += (size_t)n < sizeof text - more_room - len ? (size_t)n : sizeof text - more_room - len - 1;
    int shown = 0, more = 0;
    for (const byn_fiber* p = byn_sched_state_now()->live_first; p; p = p->live_next) {
        if (p == f || p->parked == BYN_PARK_NONE) continue;
        char line[sizeof byn_panic_text];
        size_t ll = 0;
        n = snprintf(line, sizeof line, "\n  also parked: ");
        if (n > 0) ll = (size_t)n;
        byn_sched_fiber_label(line, sizeof line, &ll, p);
        n = snprintf(line + ll, sizeof line - ll, " on `%s`", p->waits_on ? p->waits_on : "?");
        if (n > 0) ll += (size_t)n < sizeof line - ll ? (size_t)n : sizeof line - ll - 1;
        if (more > 0 || shown == 16 || len + ll + more_room >= sizeof text) {
            more++;
            continue;
        }
        memcpy(text + len, line, ll);
        len += ll;
        text[len] = '\0';
        shown++;
    }
    if (more > 0) snprintf(text + len, sizeof text - len, "\n  and %d more parked", more);
    byn_panic(text, NULL, 0);
}

/* Parks the running fiber at `where` and runs the scheduler until something wakes it; then its cancel status.
 * `op` names the operation for the deadlock panic. Under Io.Blocking every other fiber of the scheduler is either
 * done or an ancestor waiting for this one's inline `spawn` to end, so a wait on another fiber (a channel, `join`, the
 * `limit:` cap, a scope's end, another stdin reader) panics at once (R12). */
static uint32_t byn_sched_park_on(int where, const char* op) {
    byn_fiber* f = byn_fiber_self();
    f->waits_on = op;
    if (byn_sched_state_now()->kind == BYN_IO_BLOCKING
        && (where == BYN_PARK_SCOPE || where == BYN_PARK_CHANNEL || where == BYN_PARK_STDIN))
        byn_sched_deadlock(f);
    f->park_seq++;
    f->parked = where;
    byn_fiber_switch(byn_sched_home);
    f->waits_on = NULL;
    return f->cancel ? BYN_STATUS_CANCELED : 0;
}

static uint32_t byn_sched_park(int where) {
    return byn_sched_park_on(where, NULL);
}

uint32_t byn_sched_yield(void) {
    byn_sched_check("yield outside a scheduled fiber");
    if (byn_fiber_self()->cancel) return BYN_STATUS_CANCELED;
    if (byn_sched_state_now()->kind == BYN_IO_BLOCKING) return 0; /* nothing else runs: Fiber.yieldNow does nothing */
    byn_sched_push(byn_fiber_self());
    return byn_sched_park(BYN_PARK_NONE);
}

uint32_t byn_sched_sleep(int64_t nanos) {
    byn_sched_check("sleep outside a scheduled fiber");
    byn_fiber* f = byn_fiber_self();
    if (f->cancel) return BYN_STATUS_CANCELED;
    int64_t now = byn_sched_now();
    if (nanos < 0) nanos = 0;
    f->timer = (byn_timer){.wake = nanos > INT64_MAX - now ? INT64_MAX : now + nanos, .seq = byn_sched_seq++, .fiber = f};
    byn_sched_heap_push(&f->timer);
    return byn_sched_park_on(BYN_PARK_TIMER, "Fiber.sleep");
}

/* ── Event loop (POSIX poll, spec 027 T27) ───────────────────────────────── */

#ifndef _WIN32

/* A fiber parked on a descriptor, and where its result goes. */
typedef struct byn_loop_wait {
    byn_fiber* f;
    int* result;
} byn_loop_wait;

/* A child on the live list: a registered pid, its raw status once reaped, and the fiber parked on it if any. */
typedef struct byn_loop_child {
    int pid;
    bool exited;
    bool orphan; /* given up by its owner (byn_sched_child_forget): the sweep that reaps it also drops it */
    int status;
    byn_fiber* f;
} byn_loop_child;

/* byn_loop_pfds[0] is the wake pipe's read end (-1, which poll skips, until it exists); byn_loop_pfds[i + 1] is the
 * descriptor byn_loop_waits[i] is parked on. */
static _Thread_local struct pollfd* byn_loop_pfds;
static _Thread_local byn_loop_wait* byn_loop_waits;
static _Thread_local int64_t byn_loop_nfds;
static _Thread_local int64_t byn_loop_fdcap;
static _Thread_local byn_loop_child* byn_loop_children;
static _Thread_local int64_t byn_loop_nchildren;
static _Thread_local int64_t byn_loop_childcap;
static _Thread_local int64_t byn_loop_child_waiters;
/* Each thread's wake pipe (spec 027 P3): a worker's loop polls its own, and another thread wakes it by writing one
 * byte. Opened on the thread's first need, or handed over from a stopped worker's (byn_wake_pool): a wake pipe is never
 * closed, so the SIGCHLD handler, which writes every one ever opened, never writes to a reused descriptor. */
static _Thread_local int byn_loop_wake[2] = {-1, -1};
static bool byn_loop_sigchld;

/* Every wake pipe's write end, in chunks that are never freed; a slot is written once (release) before the handler can
 * read it, and a reader sees -1 or the whole descriptor. Bounded by the most worker threads alive at once plus one per
 * thread that waited on its own (memory-leaks rule 6). */
#define BYN_WAKE_CHUNK 64
typedef struct byn_wake_chunk {
    int fds[BYN_WAKE_CHUNK];
    int used;
    struct byn_wake_chunk* next;
} byn_wake_chunk;
static byn_wake_chunk byn_wake_first = {.used = 0};
static pthread_mutex_t byn_wake_lock = PTHREAD_MUTEX_INITIALIZER;
/* Pipes of stopped workers, for the next worker to start: read end, write end, next free entry. */
typedef struct byn_wake_free {
    int fds[2];
    struct byn_wake_free* next;
} byn_wake_free;
static byn_wake_free* byn_wake_pool;

/* Only async-signal-safe calls: one byte to every wake pipe, so whichever worker reaps a child is woken (P7). EAGAIN
 * means a pipe is full, so a wake is pending there. */
static void byn_loop_on_sigchld(int sig) {
    (void)sig;
    int e = errno;
    char b = 0;
    for (byn_wake_chunk* c = &byn_wake_first; c; c = __atomic_load_n(&c->next, __ATOMIC_ACQUIRE)) {
        int n = __atomic_load_n(&c->used, __ATOMIC_ACQUIRE);
        for (int i = 0; i < n; i++) {
            ssize_t put = write(c->fds[i], &b, 1);
            (void)put;
        }
    }
    errno = e;
}

/* A wake pipe for the calling thread: a pooled one, else a new one, registered for the handler. */
static void byn_wake_take(int fds[2]) {
    pthread_mutex_lock(&byn_wake_lock);
    byn_wake_free* f = byn_wake_pool;
    if (f) {
        byn_wake_pool = f->next;
        pthread_mutex_unlock(&byn_wake_lock);
        fds[0] = f->fds[0];
        fds[1] = f->fds[1];
        free(f);
        char buf[64];
        while (read(fds[0], buf, sizeof buf) > 0) {} /* bytes the handler wrote while it was idle */
        return;
    }
    int p[2];
    if (pipe(p) != 0) {
        pthread_mutex_unlock(&byn_wake_lock);
        byn_panic("cannot create the wake pipe", NULL, 0);
    }
    for (int i = 0; i < 2; i++) {
        fcntl(p[i], F_SETFD, FD_CLOEXEC);
        fcntl(p[i], F_SETFL, fcntl(p[i], F_GETFL) | O_NONBLOCK);
    }
    byn_wake_chunk* c = &byn_wake_first;
    while (c->used == BYN_WAKE_CHUNK) {
        if (!c->next) {
            byn_wake_chunk* n = calloc(1, sizeof *n);
            if (!n) {
                pthread_mutex_unlock(&byn_wake_lock);
                byn_panic("out of memory", NULL, 0);
            }
            __atomic_store_n(&c->next, n, __ATOMIC_RELEASE);
        }
        c = c->next;
    }
    c->fds[c->used] = p[1];
    __atomic_store_n(&c->used, c->used + 1, __ATOMIC_RELEASE);
    pthread_mutex_unlock(&byn_wake_lock);
    fds[0] = p[0];
    fds[1] = p[1];
}

/* Hands a stopped worker's pipe to the pool; it stays open and registered. */
static void byn_wake_give(const int fds[2]) {
    byn_wake_free* f = malloc(sizeof *f);
    if (!f) byn_panic("out of memory", NULL, 0);
    f->fds[0] = fds[0];
    f->fds[1] = fds[1];
    pthread_mutex_lock(&byn_wake_lock);
    f->next = byn_wake_pool;
    byn_wake_pool = f;
    pthread_mutex_unlock(&byn_wake_lock);
}

static void byn_loop_wake_open(void) {
    if (byn_loop_wake[0] >= 0) return;
    byn_wake_take(byn_loop_wake);
}

static bool byn_loop_busy(void) {
    return byn_loop_nfds > 0 || byn_loop_child_waiters > 0;
}

static void byn_child_mark_reaped(int pid);

static const int byn_child_fatal_signals[] = {SIGINT, SIGTERM, SIGHUP, SIGQUIT};

static void byn_child_fatal_mask(sigset_t* set) {
    sigemptyset(set);
    for (size_t i = 0; i < sizeof byn_child_fatal_signals / sizeof byn_child_fatal_signals[0]; i++)
        sigaddset(set, byn_child_fatal_signals[i]);
}

/* pthread_sigmask, not sigprocmask: on macOS sigprocmask sets every thread's mask, so a worker restoring its own
 * (all blocked) would block every signal on worker 0 too. */
static void byn_child_fatal_block(sigset_t* old) {
    sigset_t set;
    byn_child_fatal_mask(&set);
    pthread_sigmask(SIG_BLOCK, &set, old);
}

static void byn_child_fatal_restore(const sigset_t* old) {
    pthread_sigmask(SIG_SETMASK, old, NULL);
}

/* waitpid(pid, WNOHANG) for each pid on the live list that has not exited, never for any other pid. */
static void byn_loop_reap(void) {
    for (int64_t i = 0; i < byn_loop_nchildren; i++) {
        byn_loop_child* c = &byn_loop_children[i];
        if (c->exited) continue;
        int status;
        pid_t r;
        sigset_t old;
        byn_child_fatal_block(&old);
        while ((r = waitpid(c->pid, &status, WNOHANG)) < 0 && errno == EINTR) {}
        if (r == 0) {
            byn_child_fatal_restore(&old);
            continue;
        }
        c->exited = true;
        c->status = r < 0 ? -1 : status; /* -1: the pid is no longer this process's child */
        byn_child_mark_reaped(c->pid);
        byn_child_fatal_restore(&old);
        if (c->orphan) {
            byn_loop_children[i--] = byn_loop_children[--byn_loop_nchildren];
            continue;
        }
        if (c->f) {
            byn_fiber* f = c->f;
            c->f = NULL;
            byn_loop_child_waiters--;
            byn_sched_wake_child_waiter(f);
        }
    }
}

/* One poll over the wake pipe and the parked descriptors; wakes each ready descriptor's fiber, drains the wake pipe
 * and reaps the live children. The fds are only polled: no flag of theirs is changed. */
static void byn_loop_poll(int timeout_ms) {
    if (byn_loop_pfds) {
        byn_loop_pfds[0] = (struct pollfd){.fd = byn_loop_wake[0], .events = POLLIN};
        if (poll(byn_loop_pfds, (nfds_t)(byn_loop_nfds + 1), timeout_ms) > 0) {
            if (byn_loop_pfds[0].revents & POLLIN) {
                char buf[64];
                while (read(byn_loop_wake[0], buf, sizeof buf) > 0) {}
            }
            /* A fiber may wait on several descriptors (byn_loop_wait_fds): the first ready one wakes it, each ready one
             * stores its bits, and then every entry of a woken fiber leaves the list. */
            for (int64_t i = 0; i < byn_loop_nfds; i++) {
                short ev = byn_loop_pfds[i + 1].revents;
                if (!ev) continue;
                *byn_loop_waits[i].result = (ev & POLLIN ? BYN_WAIT_READ : 0) | (ev & POLLOUT ? BYN_WAIT_WRITE : 0) |
                    (ev & POLLHUP ? BYN_WAIT_HUP : 0) | (ev & (POLLERR | POLLNVAL) ? BYN_WAIT_ERR : 0);
                if (byn_loop_waits[i].f->parked == BYN_PARK_FD) byn_sched_push(byn_loop_waits[i].f);
            }
            int64_t kept = 0;
            for (int64_t i = 0; i < byn_loop_nfds; i++) {
                if (byn_loop_waits[i].f->parked != BYN_PARK_FD) continue;
                byn_loop_pfds[kept + 1] = byn_loop_pfds[i + 1];
                byn_loop_waits[kept++] = byn_loop_waits[i];
            }
            byn_loop_nfds = kept;
        }
    } else if (timeout_ms != 0) {
        poll(NULL, 0, timeout_ms); /* only a timer: the scheduler never waits with nothing to wait for */
    }
    if (byn_loop_nchildren > 0) byn_loop_reap();
}

/* Room for n more parked descriptors; the first call also makes the slot of the wake pipe. */
static void byn_loop_grow_by(int64_t n) {
    if (byn_loop_nfds + 1 + n <= byn_loop_fdcap) return;
    int64_t cap = byn_loop_fdcap ? byn_loop_fdcap * 2 : 16;
    while (cap < byn_loop_nfds + 1 + n) cap *= 2;
    struct pollfd* p = realloc(byn_loop_pfds, (size_t)cap * sizeof *p);
    if (!p) byn_panic("out of memory", NULL, 0);
    byn_loop_pfds = p;
    byn_loop_wait* w = realloc(byn_loop_waits, (size_t)(cap - 1) * sizeof *w);
    if (!w) byn_panic("out of memory", NULL, 0);
    byn_loop_waits = w;
    byn_loop_fdcap = cap;
}

static void byn_loop_grow(void) {
    byn_loop_grow_by(1);
}

/* Parks the running fiber until one of the n descriptors is ready for `events`, hung up or in error; ready[i] gets the
 * BYN_WAIT_* bits of fds[i] (0 for one that was not ready). Returns 0, or BYN_STATUS_CANCELED (all 0). */
static uint32_t byn_loop_wait_fds(const int* fds, int n, int events, int* ready) {
    byn_sched_check("descriptor wait outside a scheduled fiber");
    for (int i = 0; i < n; i++) ready[i] = 0;
    if (byn_fiber_self()->cancel) return BYN_STATUS_CANCELED;
    /* poll(2) ignores negative descriptors, so waiting on one would park forever */
    int bad = 0;
    for (int i = 0; i < n; i++)
        if (fds[i] < 0) { ready[i] = BYN_WAIT_ERR; bad = 1; }
    if (bad) return 0;
    byn_loop_grow_by(n);
    short ev = (short)((events & BYN_WAIT_READ ? POLLIN : 0) | (events & BYN_WAIT_WRITE ? POLLOUT : 0));
    for (int i = 0; i < n; i++) {
        byn_loop_pfds[byn_loop_nfds + 1] = (struct pollfd){.fd = fds[i], .events = ev};
        byn_loop_waits[byn_loop_nfds++] = (byn_loop_wait){byn_fiber_self(), &ready[i]};
    }
    uint32_t st = byn_sched_park_on(BYN_PARK_FD, "a descriptor");
    if (st)
        for (int i = 0; i < n; i++) ready[i] = 0;
    return st;
}

uint32_t byn_sched_wait_fd(int fd, int events, int* ready) {
    return byn_loop_wait_fds(&fd, 1, events, ready);
}

/* The wake pipe and the SIGCHLD handler, before the first streamed child starts (so a child that exits at once is not
 * reaped by a SIG_IGN disposition we inherited) and at the first registration. */
static void byn_loop_sigchld_on(void) {
    byn_loop_wake_open();
    if (!__atomic_load_n(&byn_loop_sigchld, __ATOMIC_ACQUIRE)) {
        pthread_mutex_lock(&byn_wake_lock); /* two workers' first children: one installs it */
        if (!byn_loop_sigchld) {
            struct sigaction sa;
            memset(&sa, 0, sizeof sa);
            sa.sa_handler = byn_loop_on_sigchld;
            sigemptyset(&sa.sa_mask);
            sa.sa_flags = SA_RESTART | SA_NOCLDSTOP;
            if (sigaction(SIGCHLD, &sa, NULL) != 0) {
                pthread_mutex_unlock(&byn_wake_lock);
                byn_panic("cannot install the SIGCHLD handler", NULL, 0);
            }
            __atomic_store_n(&byn_loop_sigchld, true, __ATOMIC_RELEASE);
        }
        pthread_mutex_unlock(&byn_wake_lock);
    }
}

void byn_sched_child_register(int pid) {
    byn_loop_sigchld_on();
    byn_loop_grow();
    if (byn_loop_nchildren == byn_loop_childcap) {
        int64_t cap = byn_loop_childcap ? byn_loop_childcap * 2 : 8;
        byn_loop_child* c = realloc(byn_loop_children, (size_t)cap * sizeof *c);
        if (!c) byn_panic("out of memory", NULL, 0);
        byn_loop_children = c;
        byn_loop_childcap = cap;
    }
    byn_loop_children[byn_loop_nchildren++] = (byn_loop_child){.pid = pid};
    char b = 0; /* the child may have exited before the handler was there: the next poll reaps */
    ssize_t put = write(byn_loop_wake[1], &b, 1);
    (void)put;
}

static int64_t byn_loop_find_child(int pid) {
    for (int64_t i = 0; i < byn_loop_nchildren; i++)
        if (byn_loop_children[i].pid == pid) return i;
    byn_panic("wait for a child that is not registered", NULL, 0);
}

uint32_t byn_sched_wait_child(int pid, int* status) {
    byn_sched_check("child wait outside a scheduled fiber");
    if (byn_fiber_self()->cancel) return BYN_STATUS_CANCELED;
    int64_t i = byn_loop_find_child(pid);
    if (!byn_loop_children[i].exited) {
        if (byn_loop_children[i].f) byn_panic("two waits for one child", NULL, 0);
        byn_loop_children[i].f = byn_fiber_self();
        byn_loop_child_waiters++;
        if (byn_sched_park_on(BYN_PARK_CHILD, "a child")) return BYN_STATUS_CANCELED;
        i = byn_loop_find_child(pid);
    }
    *status = byn_loop_children[i].status;
    byn_loop_children[i] = byn_loop_children[--byn_loop_nchildren];
    return 0;
}

/* Takes a fiber parked on a descriptor or a child off the loop, for a cancel. */
static void byn_loop_unpark(byn_fiber* f) {
    if (f->parked == BYN_PARK_FD) {
        int64_t kept = 0;
        for (int64_t i = 0; i < byn_loop_nfds; i++) {
            if (byn_loop_waits[i].f == f) continue; /* every descriptor this fiber waits on */
            byn_loop_pfds[kept + 1] = byn_loop_pfds[i + 1];
            byn_loop_waits[kept++] = byn_loop_waits[i];
        }
        byn_loop_nfds = kept;
    } else {
        for (int64_t i = 0; i < byn_loop_nchildren; i++)
            if (byn_loop_children[i].f == f) {
                byn_loop_children[i].f = NULL;
                byn_loop_child_waiters--;
                break;
            }
    }
}

/* Gives up a registered child no fiber waits for: dropped now when already reaped, else marked so that the sweep that
 * reaps it drops it (027 plan Decision 4: past the kill-wait the event loop reaps the child later, which happens only
 * when byn_loop_poll runs again, i.e. while some fiber waits on a descriptor, a child or a timer). */
static void byn_sched_child_forget(int pid) {
    int64_t i = byn_loop_find_child(pid);
    if (byn_loop_children[i].exited) byn_loop_children[i] = byn_loop_children[--byn_loop_nchildren];
    else byn_loop_children[i].orphan = true;
}

/* Parks the running fiber, shielded from cancel, until the registered child pid has exited or the scheduler's clock
 * reaches `until`. When it exited, takes it off the live list, stores its raw status and returns true; else leaves it
 * registered and returns false. */
static bool byn_sched_child_wait_until(int pid, int64_t until, int* status) {
    byn_sched_check("child wait outside a scheduled fiber");
    int64_t i = byn_loop_find_child(pid);
    if (!byn_loop_children[i].exited && byn_sched_now() < until) {
        if (byn_loop_children[i].f) byn_panic("two waits for one child", NULL, 0);
        byn_fiber* f = byn_fiber_self();
        byn_loop_children[i].f = f;
        byn_loop_child_waiters++;
        f->timer = (byn_timer){.wake = until, .seq = byn_sched_seq++, .fiber = f};
        byn_sched_heap_push(&f->timer);
        f->parked = BYN_PARK_SHIELD;
        byn_fiber_switch(byn_sched_home);
        i = byn_loop_find_child(pid);
    }
    if (!byn_loop_children[i].exited) return false;
    *status = byn_loop_children[i].status;
    byn_loop_children[i] = byn_loop_children[--byn_loop_nchildren];
    return true;
}

#else

/* ── Event loop (Windows I/O completion port, spec 027 T28) ──────────────── */

/* One completion port per process, created on first use (phase 1 runs one worker, so one thread waits on it). Its
 * packets carry one of these keys: a wake (no OVERLAPPED), a child exit (the OVERLAPPED pointer is the child's
 * record, posted by the RegisterWaitForSingleObject callback), a handle's zero-byte read (the OVERLAPPED is the
 * first field of the parked fiber's wait record) or a stdin read the reader thread finished (no OVERLAPPED). */
#define BYN_LOOP_KEY_WAKE 1
#define BYN_LOOP_KEY_CHILD 2
#define BYN_LOOP_KEY_IO 3
/* The stdin reader thread finished a read (T105; no OVERLAPPED). */
#define BYN_LOOP_KEY_STDIN 4

static void byn_stdin_win_dispatch(void);
static bool byn_stdin_win_busy(void);

/* A pending overlapped operation on a handle, on its caller's stack: the OVERLAPPED, the handle, where the
 * BYN_WAIT_* result goes, whether its packet has been dequeued, and that packet's outcome (ok, err, bytes moved). f is
 * the fiber parked on it, NULL once a cancel took the fiber back or when nothing parks (a child pipe's read of bytes
 * already there, T123). A fiber may wait on several (byn_child_wait_io): the first packet wakes it. */
typedef struct byn_loop_io {
    OVERLAPPED ov;
    HANDLE h;
    byn_fiber* f;
    int* result;
    bool done;
    bool ok;
    DWORD err;
    DWORD bytes;
    struct byn_loop_io* next;
} byn_loop_io;

/* A registered child: its pid and process handle, the exit-wait registration while a fiber waits (NULL otherwise),
 * whether the callback has posted its packet, its exit code once that packet is dequeued, and the fiber parked on
 * it if any. Each is its own allocation, as the callback holds its address. */
typedef struct byn_loop_child {
    int pid;
    HANDLE process;
    HANDLE wait;
    volatile LONG posted;
    bool exited;
    int status;
    byn_fiber* f;
} byn_loop_child;

static void* volatile byn_loop_iocp;
static _Thread_local byn_loop_io* byn_loop_ios;
static _Thread_local int64_t byn_loop_nios;
static _Thread_local byn_loop_child** byn_loop_children;
static _Thread_local int64_t byn_loop_nchildren;
static _Thread_local int64_t byn_loop_childcap;
static _Thread_local int64_t byn_loop_child_waiters;

static void byn_loop_port_close(void) {
    CloseHandle(byn_loop_iocp);
}

/* The port, created by the first caller on any thread; closed at exit. */
static HANDLE byn_loop_port(void) {
    HANDLE p = byn_loop_iocp;
    if (p) return p;
    p = CreateIoCompletionPort(INVALID_HANDLE_VALUE, NULL, 0, 1);
    if (!p) byn_panic("cannot create the completion port", NULL, 0);
    HANDLE had = InterlockedCompareExchangePointer((void* volatile*)&byn_loop_iocp, p, NULL);
    if (had) {
        CloseHandle(p);
        return had;
    }
    atexit(byn_loop_port_close);
    return p;
}

void byn_sched_wake(void) {
    if (!PostQueuedCompletionStatus(byn_loop_port(), 0, BYN_LOOP_KEY_WAKE, NULL)) byn_panic("cannot post a wake", NULL, 0);
}

static bool byn_loop_busy(void) {
    return byn_loop_nios > 0 || byn_loop_child_waiters > 0 || byn_stdin_win_busy();
}

/* The BYN_WAIT_* bits of a finished zero-byte read: data, end of stream, or an error. */
static int byn_loop_io_result(BOOL ok, DWORD err) {
    if (ok) return BYN_WAIT_READ;
    if (err == ERROR_BROKEN_PIPE || err == ERROR_HANDLE_EOF || err == ERROR_PIPE_NOT_CONNECTED) return BYN_WAIT_HUP;
    return BYN_WAIT_ERR;
}

/* Acts on one dequeued packet: a read's fiber gets its result, a child's exit code is read and its registration
 * released, a wake does nothing more. */
static void byn_loop_dispatch(ULONG_PTR key, OVERLAPPED* ov, BOOL ok, DWORD err, DWORD bytes) {
    if (key == BYN_LOOP_KEY_IO) {
        byn_loop_io* w = (byn_loop_io*)ov;
        for (byn_loop_io** p = &byn_loop_ios; *p; p = &(*p)->next)
            if (*p == w) {
                *p = w->next;
                byn_loop_nios--;
                break;
            }
        w->done = true;
        w->ok = ok != FALSE;
        w->err = ok ? 0 : err;
        w->bytes = bytes;
        if (w->f) {
            *w->result = byn_loop_io_result(ok, err);
            if (w->f->parked == BYN_PARK_FD) byn_sched_push(w->f); /* a second of its waits finished: already woken */
        }
    } else if (key == BYN_LOOP_KEY_CHILD) {
        byn_loop_child* c = (byn_loop_child*)ov;
        if (c->wait) UnregisterWaitEx(c->wait, INVALID_HANDLE_VALUE); /* returns once the callback has returned */
        c->wait = NULL;
        DWORD code;
        c->exited = true;
        c->status = GetExitCodeProcess(c->process, &code) ? (int)code : -1;
        if (c->f) {
            byn_fiber* f = c->f;
            c->f = NULL;
            byn_loop_child_waiters--;
            byn_sched_wake_child_waiter(f);
        }
    } else if (key == BYN_LOOP_KEY_STDIN) {
        byn_stdin_win_dispatch();
    }
}

/* Dequeues and dispatches packets: the first waiting up to `timeout` ms (INFINITE for no limit), then those already
 * queued. Returns how many. */
static int byn_loop_take(DWORD timeout) {
    HANDLE port = byn_loop_port();
    int n = 0;
    for (;;) {
        DWORD bytes;
        ULONG_PTR key = 0;
        OVERLAPPED* ov = NULL;
        BOOL ok = GetQueuedCompletionStatus(port, &bytes, &key, &ov, n == 0 ? timeout : 0);
        DWORD err = ok ? 0 : GetLastError();
        if (!ok && !ov) {
            if (err != WAIT_TIMEOUT) byn_panic("the completion port wait failed", NULL, 0);
            return n;
        }
        byn_loop_dispatch(key, ov, ok, err, bytes);
        n++;
    }
}

/* The scheduler's wait: GetQueuedCompletionStatus with the earliest sleeper's timeout (-1: INFINITE). A timeout of
 * 0 before the port exists has nothing to dequeue. */
static void byn_loop_poll(int timeout_ms) {
    if (timeout_ms == 0 && !byn_loop_iocp) return;
    byn_loop_take(timeout_ms < 0 ? INFINITE : (DWORD)timeout_ms);
}

int byn_sched_port_drain(void) {
    return byn_loop_iocp ? byn_loop_take(0) : 0;
}

/* NtQueryInformationFile (ntdll, documented with ZwQueryInformationFile), looked up at run time so nothing new is
 * linked; FileModeInformation is class 16 and its FILE_SYNCHRONOUS_IO_ALERT / _NONALERT bits (0x10, 0x20) mark a
 * handle opened without FILE_FLAG_OVERLAPPED. */
typedef LONG WINAPI byn_nt_query_fn(HANDLE h, void* iosb, void* info, ULONG len, int cls);

/* Whether h can be waited on: a pipe opened with FILE_FLAG_OVERLAPPED, then associated with the port (once: a
 * second association fails with ERROR_INVALID_PARAMETER, read as already done). A console, a file, or a handle opened
 * for synchronous I/O, on which the zero-byte read would block the loop thread, cannot; the inherited standard
 * handles are such: stdin is read by its own thread (T105), and the streamed child's named pipes are T116's. */
static bool byn_loop_associate(HANDLE h) {
    static byn_nt_query_fn* byn_nt_query;
    if (GetFileType(h) != FILE_TYPE_PIPE) return false;
    if (!byn_nt_query) byn_nt_query = (byn_nt_query_fn*)(void*)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationFile");
    if (!byn_nt_query) return false;
    struct {
        void* status;
        ULONG_PTR information;
    } iosb; /* IO_STATUS_BLOCK */
    ULONG mode = 0;
    if (byn_nt_query(h, &iosb, &mode, sizeof mode, 16) < 0 || (mode & 0x30)) return false;
    if (CreateIoCompletionPort(h, byn_loop_port(), BYN_LOOP_KEY_IO, 0)) return true;
    return GetLastError() == ERROR_INVALID_PARAMETER;
}

/* The CRT's invalid-parameter handler aborts by default, and _get_osfhandle hands a rejected descriptor — in UCRT a
 * closed in-range one included — to it. A no-op handler installed around the call turns such a call into an
 * INVALID_HANDLE_VALUE return, which byn_sched_wait_fd reports as BYN_WAIT_ERR. */
static void byn_rt_noop_invalid_parameter(const wchar_t* expression, const wchar_t* function, const wchar_t* file,
                                          unsigned int line, uintptr_t reserved) {
    (void)expression;
    (void)function;
    (void)file;
    (void)line;
    (void)reserved;
}

/* fd is a C runtime descriptor; its handle is waited on with a zero-byte overlapped ReadFile, whose packet comes when
 * data is there (BYN_WAIT_READ), at end of stream (BYN_WAIT_HUP) or on an error (BYN_WAIT_ERR). A pipe has no such
 * scheme for writing: a wait without BYN_WAIT_READ, or on a handle that cannot be associated, returns BYN_WAIT_ERR
 * at once (T116's stdin writes are overlapped and park on their own completion). */
uint32_t byn_sched_wait_fd(int fd, int events, int* ready) {
    byn_sched_check("descriptor wait outside a scheduled fiber");
    *ready = 0;
    if (byn_fiber_self()->cancel) return BYN_STATUS_CANCELED;
    if (fd < 0 || fd >= _getmaxstdio()) { /* out-of-range descriptors are rejected up front; closed in-range ones are caught below */
        *ready = BYN_WAIT_ERR;
        return 0;
    }
    _invalid_parameter_handler prev = _set_invalid_parameter_handler(byn_rt_noop_invalid_parameter);
    HANDLE h = (HANDLE)_get_osfhandle(fd);
    _set_invalid_parameter_handler(prev);
    if (!(events & BYN_WAIT_READ) || h == INVALID_HANDLE_VALUE || !byn_loop_associate(h)) {
        *ready = BYN_WAIT_ERR;
        return 0;
    }
    byn_loop_io w = {.h = h, .f = byn_fiber_self(), .result = ready};
    char none;
    if (!ReadFile(h, &none, 0, NULL, &w.ov)) {
        DWORD e = GetLastError();
        if (e != ERROR_IO_PENDING) { /* failed at once: no packet comes */
            *ready = byn_loop_io_result(FALSE, e);
            return 0;
        }
    }
    w.next = byn_loop_ios;
    byn_loop_ios = &w;
    byn_loop_nios++;
    uint32_t st = byn_sched_park_on(BYN_PARK_FD, "a descriptor");
    if (st) *ready = 0;
    return st;
}

void byn_sched_child_register(int pid) {
    HANDLE p = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)pid);
    if (!p) byn_panic("cannot open a registered child", NULL, 0);
    if (byn_loop_nchildren == byn_loop_childcap) {
        int64_t cap = byn_loop_childcap ? byn_loop_childcap * 2 : 8;
        byn_loop_child** c = realloc(byn_loop_children, (size_t)cap * sizeof *c);
        if (!c) byn_panic("out of memory", NULL, 0);
        byn_loop_children = c;
        byn_loop_childcap = cap;
    }
    byn_loop_child* c = calloc(1, sizeof *c);
    if (!c) byn_panic("out of memory", NULL, 0);
    c->pid = pid;
    c->process = p;
    byn_loop_children[byn_loop_nchildren++] = c;
}

static int64_t byn_loop_find_child(int pid) {
    for (int64_t i = 0; i < byn_loop_nchildren; i++)
        if (byn_loop_children[i]->pid == pid) return i;
    byn_panic("wait for a child that is not registered", NULL, 0);
}

/* Runs on a thread-pool thread once the process is signaled: only posts the packet naming the child. */
static void CALLBACK byn_loop_on_exit(void* ctx, BOOLEAN timed_out) {
    (void)timed_out;
    byn_loop_child* c = ctx;
    InterlockedExchange(&c->posted, 1);
    PostQueuedCompletionStatus(byn_loop_iocp, 0, BYN_LOOP_KEY_CHILD, (OVERLAPPED*)c);
}

uint32_t byn_sched_wait_child(int pid, int* status) {
    byn_sched_check("child wait outside a scheduled fiber");
    if (byn_fiber_self()->cancel) return BYN_STATUS_CANCELED;
    byn_loop_child* c = byn_loop_children[byn_loop_find_child(pid)];
    if (!c->exited) {
        if (c->f) byn_panic("two waits for one child", NULL, 0);
        byn_loop_port();
        c->posted = 0;
        if (!RegisterWaitForSingleObject(&c->wait, c->process, byn_loop_on_exit, c, INFINITE, WT_EXECUTEONLYONCE))
            byn_panic("cannot wait for a child", NULL, 0);
        c->f = byn_fiber_self();
        byn_loop_child_waiters++;
        if (byn_sched_park_on(BYN_PARK_CHILD, "a child")) return BYN_STATUS_CANCELED;
    }
    *status = c->status;
    int64_t i = byn_loop_find_child(pid);
    byn_loop_children[i] = byn_loop_children[--byn_loop_nchildren];
    CloseHandle(c->process);
    free(c);
    return 0;
}

/* Gives up a registered child no fiber waits for: its record and process handle are released (Windows keeps no zombie
 * to reap). */
static void byn_sched_child_forget(int pid) {
    int64_t i = byn_loop_find_child(pid);
    byn_loop_child* c = byn_loop_children[i];
    byn_loop_children[i] = byn_loop_children[--byn_loop_nchildren];
    CloseHandle(c->process);
    free(c);
}

/* The POSIX function of the same name on the port (T123, a Child's drop): parks the running fiber, shielded from
 * cancel, until the registered child pid has exited or the scheduler's clock reaches `until`. When it exited, releases
 * its record, stores its exit code and returns true; else leaves it registered and returns false. */
static bool byn_sched_child_wait_until(int pid, int64_t until, int* status) {
    byn_sched_check("child wait outside a scheduled fiber");
    byn_loop_child* c = byn_loop_children[byn_loop_find_child(pid)];
    if (!c->exited && WaitForSingleObject(c->process, 0) == WAIT_OBJECT_0) { /* already gone: no registration needed */
        DWORD code;
        c->exited = true;
        c->status = GetExitCodeProcess(c->process, &code) ? (int)code : -1;
    }
    if (!c->exited && byn_sched_now() < until) {
        if (c->f) byn_panic("two waits for one child", NULL, 0);
        byn_loop_port();
        c->posted = 0;
        if (!RegisterWaitForSingleObject(&c->wait, c->process, byn_loop_on_exit, c, INFINITE, WT_EXECUTEONLYONCE))
            byn_panic("cannot wait for a child", NULL, 0);
        byn_fiber* f = byn_fiber_self();
        c->f = f;
        byn_loop_child_waiters++;
        f->timer = (byn_timer){.wake = until, .seq = byn_sched_seq++, .fiber = f};
        byn_sched_heap_push(&f->timer);
        f->parked = BYN_PARK_SHIELD;
        byn_fiber_switch(byn_sched_home);
    }
    if (!c->exited) return false;
    *status = c->status;
    int64_t i = byn_loop_find_child(pid);
    byn_loop_children[i] = byn_loop_children[--byn_loop_nchildren];
    CloseHandle(c->process);
    free(c);
    return true;
}

/* Takes a fiber parked on a handle or a child off the loop, for a cancel, leaving no packet of its wait in the port:
 * a pending read is cancelled and its packet (aborted or completed) dequeued; a child's registration is released,
 * waiting out a running callback, and a packet it posted is dequeued, recording the exit for a later wait. */
static void byn_loop_unpark(byn_fiber* f) {
    if (f->parked == BYN_PARK_FD) {
        for (;;) { /* every wait of f (byn_child_wait_io waits on two handles); dispatch unlinks each, so look again */
            byn_loop_io* w = byn_loop_ios;
            while (w && w->f != f) w = w->next;
            if (!w) break;
            w->f = NULL;
            CancelIoEx(w->h, &w->ov);
            while (!w->done) byn_loop_take(INFINITE);
        }
    } else {
        for (int64_t i = 0; i < byn_loop_nchildren; i++) {
            byn_loop_child* c = byn_loop_children[i];
            if (c->f != f) continue;
            c->f = NULL;
            byn_loop_child_waiters--;
            HANDLE wait = c->wait;
            c->wait = NULL;
            if (wait) UnregisterWaitEx(wait, INVALID_HANDLE_VALUE);
            while (c->posted && !c->exited) byn_loop_take(INFINITE);
            break;
        }
    }
}
#endif

/* ── Workers: sets, threads, inboxes, placement (spec 027 P1, P2) ────────── */

static void byn_cancel_cell_local(byn_cancel_cell* c, byn_worker* w);
static void byn_fiber_cancel(byn_fiber* f, byn_scope* target);

typedef struct byn_worker_set {
    int64_t nio;
    int64_t ncompute;
    int64_t blocking;
    byn_worker** io; /* io[0] is the thread that started the set */
    byn_worker** compute;
    struct byn_worker_set* outer;
} byn_worker_set;

static byn_worker* byn_worker_new(int64_t index, bool compute, byn_worker_set* set) {
    byn_worker* w = calloc(1, sizeof *w);
    if (!w) byn_panic("out of memory", NULL, 0);
    w->index = index;
    w->compute = compute;
    w->set = set;
    byn_lock_init(&w->lock);
#ifndef _WIN32
    w->wake[0] = w->wake[1] = -1;
#endif
    return w;
}

/* Frees a record whose thread has been joined (or never started): its leftover messages and its table. */
static void byn_worker_free(byn_worker* w) {
    for (byn_msg* m = w->head; m;) {
        byn_msg* next = m->next;
        free(m);
        m = next;
    }
    free(w->table);
    byn_lock_fini(&w->lock);
    free(w);
}

/* Wakes w's loop: one byte to its wake pipe (EAGAIN: full, so a wake is pending), or a packet on Windows. */
static void byn_worker_wake(byn_worker* w) {
#ifdef _WIN32
    (void)w;
    byn_sched_wake();
#else
    char b = 0;
    ssize_t put = write(w->wake[1], &b, 1);
    (void)put;
#endif
}

#ifndef _WIN32
static void byn_sched_loop(void);

/* Frees the calling thread's stack cache and event-loop tables, as its thread ends. */
static void byn_worker_thread_release(void) {
#if defined(BYN_FIBER_ASM)
    while (byn_fiber_cached > 0) munmap(byn_fiber_cache[--byn_fiber_cached], byn_fiber_page() + BYN_FIBER_STACK);
#endif
    free(byn_loop_pfds);
    free(byn_loop_waits);
    free(byn_loop_children);
    byn_loop_pfds = NULL;
    byn_loop_waits = NULL;
    byn_loop_children = NULL;
    byn_loop_nfds = byn_loop_fdcap = byn_loop_nchildren = byn_loop_childcap = 0;
}

static void byn_sched_run_worker(void);

static void* byn_worker_main(void* p) {
    byn_worker* w = p;
    byn_worker_now = w;
    byn_worker_set_now = w->set;
    byn_loop_wake[0] = w->wake[0];
    byn_loop_wake[1] = w->wake[1];
    byn_loop_grow();
    byn_sched_run_worker();
    int cached = byn_fiber_cache_count();
    byn_worker_thread_release();
    if (byn_worker_exit_hook) byn_worker_exit_hook(w->index, w->compute, cached, byn_fiber_cache_count());
    return NULL;
}
#endif

/* Starts w's thread unless it runs; under w's lock, so two placements start it once. */
static void byn_worker_ensure(byn_worker* w) {
    if (byn_atomic_load(&w->started)) return;
    byn_lock_take(&w->lock);
    if (!w->started) {
#ifdef _WIN32
        byn_lock_give(&w->lock);
        byn_panic("worker threads beyond worker 0 are not supported on Windows yet (spec 027 phase 2)", NULL, 0);
#else
        byn_wake_take(w->wake);
        w->own = true;
        sigset_t all, old;
        sigfillset(&all);
        pthread_sigmask(SIG_SETMASK, &all, &old); /* signals go to threads that run user code (worker 0) */
        int e = pthread_create(&w->thread, NULL, byn_worker_main, w);
        pthread_sigmask(SIG_SETMASK, &old, NULL);
        if (e != 0) {
            byn_lock_give(&w->lock);
            byn_panic("cannot start a worker thread", NULL, 0);
        }
        byn_atomic_add(&byn_worker_alive, 1);
        byn_atomic_store(&w->started, 1);
#endif
    }
    byn_lock_give(&w->lock);
}

/* Appends m to w's inbox and wakes w. Callable from any thread; w's lock is held only around the append. */
static void byn_worker_post_msg(byn_worker* w, byn_msg* m) {
    byn_worker_ensure(w);
    m->next = NULL;
    byn_lock_take(&w->lock);
    if (w->tail) w->tail->next = m;
    else w->head = m;
    w->tail = m;
    byn_atomic_store(&w->pending, 1);
    byn_lock_give(&w->lock);
    if (w != byn_worker_now) byn_worker_wake(w);
}

static byn_msg* byn_msg_new(int kind, uint64_t id) {
    byn_msg* m = calloc(1, sizeof *m);
    if (!m) byn_panic("out of memory", NULL, 0);
    m->kind = kind;
    m->id = id;
    return m;
}

/* Makes f ready for the park numbered seq, from any thread, while the caller's lock keeps f parked (so alive): on its
 * home directly, else through one wake message (P1). A message that finds f in a later park is dropped. */
static void byn_sched_wake_at(byn_fiber* f, uint64_t seq) {
    if (!f->home || f->home == byn_worker_now) {
        if (f->parked != BYN_PARK_NONE && f->park_seq == seq) byn_sched_push(f);
        return;
    }
    __atomic_store_n(&f->wake_seq, seq, __ATOMIC_SEQ_CST);
    if (byn_atomic_exchange(&f->wake_posted, 1)) return; /* one in flight: its drain reads wake_seq afresh */
    byn_worker_post_msg(f->home, byn_msg_new(BYN_MSG_WAKE, f->id));
}

/* Acts on every message in this thread's inbox, oldest first. */
static void byn_worker_drain(void) {
    byn_worker* w = byn_worker_now;
    if (!w || !byn_atomic_load(&w->pending)) return;
    byn_lock_take(&w->lock);
    byn_msg* m = w->head;
    w->head = w->tail = NULL;
    byn_atomic_store(&w->pending, 0);
    byn_lock_give(&w->lock);
    while (m) {
        byn_msg* next = m->next;
        byn_fiber* f;
        switch (m->kind) {
        case BYN_MSG_SPAWN:
            (void)byn_sched_spawn_id(m->fn, m->arg, BYN_FIBER_STACK, m->id);
            break;
        case BYN_MSG_WAKE:
            f = byn_worker_find(w, m->id);
            if (!f) {
                byn_atomic_add(&w->dropped, 1);
                break;
            }
            byn_atomic_exchange(&f->wake_posted, 0); /* before wake_seq is read, so a later settle posts again */
            if (f->parked != BYN_PARK_NONE && f->park_seq == __atomic_load_n(&f->wake_seq, __ATOMIC_SEQ_CST)) {
                byn_atomic_add(&w->delivered, 1);
                byn_sched_push(f);
            } else {
                byn_atomic_add(&w->dropped, 1);
            }
            break;
        case BYN_MSG_POST:
            f = byn_worker_find(w, m->id);
            if (f && f->parked == BYN_PARK_POST) {
                byn_atomic_add(&w->delivered, 1);
                byn_sched_push(f);
            } else {
                byn_atomic_add(&w->dropped, 1);
            }
            break;
        case BYN_MSG_CANCEL_CELL:
            byn_cancel_cell_local(m->p, w);
            byn_cancel_source_drop(m->p);
            byn_atomic_add(&w->delivered, 1);
            break;
        case BYN_MSG_CANCEL_CHILD:
            f = byn_worker_find(w, m->id);
            if (f) {
                byn_atomic_add(&w->delivered, 1);
                byn_fiber_cancel(f, m->p);
            } else {
                byn_atomic_add(&w->dropped, 1);
            }
            break;
        default: /* BYN_MSG_STOP: w->stop is set; the loop ends once nothing is left */
            break;
        }
        free(m);
        m = next;
    }
}

/* Whether this thread's loop, with nothing runnable, timed or polled, waits for its inbox instead of ending (or
 * reporting a deadlock): a started worker until its stop; worker 0 while a fiber of st is parked and another worker
 * of its sets runs, which may wake it. */
static bool byn_worker_waits(const byn_sched_state* st) {
    byn_worker* w = byn_worker_now;
    if (!w) return false;
    if (w->own) return !byn_atomic_load(&w->stop) || byn_atomic_load(&w->pending);
    if (!st->live_first) return false;
    for (byn_worker_set* s = byn_worker_set_now; s; s = s->outer) {
        for (int64_t i = 1; i < s->nio; i++)
            if (byn_atomic_load(&s->io[i]->started)) return true;
        for (int64_t i = 0; i < s->ncompute; i++)
            if (byn_atomic_load(&s->compute[i]->started)) return true;
    }
    return false;
}

#ifndef _WIN32
static void byn_sched_run_worker(void) {
    byn_sched_run();
}
#endif

void byn_worker_start(int64_t io, int64_t compute, int64_t blocking) {
    if (io < 1) byn_panic("a worker set needs at least one I/O worker", NULL, 0);
    if (compute < 0) byn_panic("negative compute worker count", NULL, 0);
    byn_worker_set* s = calloc(1, sizeof *s);
    if (!s) byn_panic("out of memory", NULL, 0);
    s->nio = io;
    s->ncompute = compute;
    s->blocking = blocking;
    s->io = calloc((size_t)io, sizeof *s->io);
    s->compute = calloc(compute > 0 ? (size_t)compute : 1, sizeof *s->compute);
    if (!s->io || !s->compute) byn_panic("out of memory", NULL, 0);
    if (!byn_worker_now) { /* this thread becomes a worker: kept until it ends (one per thread that starts a set) */
        byn_worker_now = byn_worker_new(0, false, s);
        byn_worker_now->started = 1;
#ifndef _WIN32
        byn_loop_wake_open();
        byn_loop_grow();
        byn_worker_now->wake[0] = byn_loop_wake[0];
        byn_worker_now->wake[1] = byn_loop_wake[1];
#endif
    }
    s->io[0] = byn_worker_now;
    for (int64_t i = 1; i < io; i++) s->io[i] = byn_worker_new(i, false, s);
    for (int64_t i = 0; i < compute; i++) s->compute[i] = byn_worker_new(i, true, s);
    s->outer = byn_worker_set_now;
    byn_worker_set_now = s;
}

/* Stops and joins w if it started, then frees it. */
static void byn_worker_join(byn_worker* w) {
    if (byn_atomic_load(&w->started)) {
#ifndef _WIN32
        byn_atomic_store(&w->stop, 1);
        byn_worker_post_msg(w, byn_msg_new(BYN_MSG_STOP, 0));
        if (pthread_join(w->thread, NULL) != 0) byn_panic("cannot join a worker thread", NULL, 0);
        byn_atomic_add(&byn_worker_alive, -1);
        byn_wake_give(w->wake);
#endif
    }
    byn_worker_free(w);
}

void byn_worker_stop(void) {
    byn_worker_set* s = byn_worker_set_now;
    if (!s) byn_panic("byn_worker_stop with no worker set", NULL, 0);
    for (int64_t i = 1; i < s->nio; i++) byn_worker_join(s->io[i]);
    for (int64_t i = 0; i < s->ncompute; i++) byn_worker_join(s->compute[i]);
    byn_worker_set_now = s->outer;
    free(s->io);
    free(s->compute);
    free(s);
}

byn_worker* byn_worker_current(void) {
    return byn_worker_now;
}

byn_worker* byn_worker_io(int64_t k) {
    byn_worker_set* s = byn_worker_set_now;
    return s && k >= 0 && k < s->nio ? s->io[k] : NULL;
}

byn_worker* byn_worker_compute(int64_t k) {
    byn_worker_set* s = byn_worker_set_now;
    return s && k >= 0 && k < s->ncompute ? s->compute[k] : NULL;
}

byn_worker* byn_worker_place(bool compute) {
    byn_worker_set* s = byn_worker_set_now;
    if (!s) byn_panic("placement with no worker set", NULL, 0);
    int64_t n = compute ? s->ncompute : s->nio;
    byn_worker** pool = compute ? s->compute : s->io;
    if (n == 0) byn_panic("placement on an empty compute pool", NULL, 0);
    byn_worker* best = pool[0];
    int64_t least = byn_atomic_load(&best->resident);
    for (int64_t i = 1; i < n; i++) {
        int64_t r = byn_atomic_load(&pool[i]->resident);
        if (r < least) { /* strictly fewer: a tie keeps the lower index */
            least = r;
            best = pool[i];
        }
    }
    return best;
}

int64_t byn_worker_index(const byn_worker* w) {
    return w->index;
}

bool byn_worker_is_compute(const byn_worker* w) {
    return w->compute;
}

bool byn_worker_started(const byn_worker* w) {
    return byn_atomic_load((int64_t*)&w->started) != 0;
}

int64_t byn_worker_resident(const byn_worker* w) {
    return byn_atomic_load((int64_t*)&w->resident);
}

int64_t byn_worker_delivered(const byn_worker* w) {
    return byn_atomic_load((int64_t*)&w->delivered);
}

int64_t byn_worker_dropped(const byn_worker* w) {
    return byn_atomic_load((int64_t*)&w->dropped);
}

int64_t byn_worker_threads(void) {
    return byn_atomic_load(&byn_worker_alive);
}

uint64_t byn_worker_spawn(byn_worker* w, byn_fiber_fn* fn, void* arg) {
    uint64_t id = (uint64_t)byn_atomic_add((int64_t*)&byn_fiber_next_id, 1);
    byn_atomic_add(&w->resident, 1); /* counted now, so the next placement sees it */
    byn_msg* m = byn_msg_new(BYN_MSG_SPAWN, id);
    m->fn = fn;
    m->arg = arg;
    byn_worker_post_msg(w, m);
    return id;
}

uint64_t byn_fiber_current_id(void) {
    return byn_sched_in_fiber() ? byn_fiber_self()->id : 0;
}

void byn_sched_post(byn_worker* w, uint64_t fiber_id) {
    byn_worker_post_msg(w, byn_msg_new(BYN_MSG_POST, fiber_id));
}

uint32_t byn_sched_await_post(void) {
    byn_sched_check("await outside a scheduled fiber");
    if (byn_fiber_self()->cancel) return BYN_STATUS_CANCELED;
    return byn_sched_park_on(BYN_PARK_POST, "a worker message");
}

/* The fiber to name when every fiber of the scheduler is parked and nothing can wake one: the oldest parked on another
 * fiber's operation (a channel, stdin's turn), else the oldest parked at all. */
static byn_fiber* byn_sched_stuck(void) {
    byn_fiber* any = NULL;
    for (byn_fiber* f = byn_sched_state_now()->live_first; f; f = f->live_next) {
        if (f->parked == BYN_PARK_CHANNEL || f->parked == BYN_PARK_STDIN) return f;
        if (!any && f->parked != BYN_PARK_NONE) any = f;
    }
    return any;
}

/* Fires the due timers of st's heap on st's clock, with st current while they fire. */
static void byn_sched_fire(byn_sched_state* st) {
    if (st->ntimers == 0) return;
    byn_sched_state* cur = byn_sched_current;
    byn_sched_current = st;
    int64_t now = byn_sched_now();
    while (st->ntimers > 0 && st->timers[0]->wake <= now) {
        byn_timer* t = byn_sched_heap_pop();
        if (t->fiber && t->fiber->parked == BYN_PARK_SHIELD) byn_loop_unpark(t->fiber); /* off the live list */
        if (t->fiber) byn_sched_push(t->fiber);
        else if (t->shield) byn_shield_expire(t->shield);
        else byn_scope_expire(t->scope);
    }
    byn_sched_current = cur;
}

/* Whether the timers of a, a scheduler enclosing st through `provide io:` blocks, fire while st runs: when both read
 * the same clock (neither is Io.Simulated, whose virtual clock waits while a nested block runs). So a deadline armed
 * outside a block, such as an enclosing `scope(timeout:)`, still bounds the block (R5, R8; W3A-10). */
static bool byn_sched_shares_clock(const byn_sched_state* a, const byn_sched_state* st) {
    return a->kind != BYN_IO_SIMULATED && st->kind != BYN_IO_SIMULATED && a->now == st->now;
}

/* The earliest wake on st's heap and on those of the enclosing schedulers that share its clock; INT64_MAX for none. */
static int64_t byn_sched_next_wake(const byn_sched_state* st) {
    int64_t next = INT64_MAX;
    for (const byn_sched_state* a = st; a; a = a->outer) {
        if (a != st && !byn_sched_shares_clock(a, st)) continue;
        if (a->ntimers > 0 && a->timers[0]->wake < next) next = a->timers[0]->wake;
    }
    return next;
}

/* The scheduler loop: runs the ready fibers, fires the timers due and waits for the earliest, until no fiber is
 * runnable, sleeping or parked on the event loop. */
static void byn_sched_loop(void) {
    for (;;) {
        byn_worker_drain();
        byn_sched_state* st = byn_sched_state_now();
        if (st->head && st->kind != BYN_IO_SIMULATED && byn_loop_busy()) byn_loop_poll(0); /* parked fibers wake while others keep running */
        for (byn_sched_state* a = st; a; a = a->outer)
            if (a == st || byn_sched_shares_clock(a, st)) byn_sched_fire(a);
        byn_fiber* f = byn_sched_pop();
        if (!f) {
            int64_t next = byn_sched_next_wake(st);
            bool os = st->kind != BYN_IO_SIMULATED && byn_loop_busy();
            if (next == INT64_MAX && !os && byn_worker_waits(st)) {
                byn_sched_wait(INT64_MAX); /* until a message (spec 027 P1) */
                continue;
            }
            if (next == INT64_MAX && !os) {
                /* A fiber still parked can never wake: no fiber runs, no timer is pending and no stdin or child wait
                 * is registered with the event loop (R12, R12b; T168 for Io.Evented). */
                byn_fiber* stuck = byn_sched_stuck();
                if (stuck) byn_sched_deadlock(stuck);
                break;
            }
            byn_sched_wait(next);
            continue;
        }
        f->creator = st->home; /* so a fiber that finishes returns here, whoever spawned it */
        byn_fiber_switch(f);
        if (byn_fiber_done(f)) {
            byn_sched_live_unlink(f);
            byn_worker_forget(f);
            byn_fiber_destroy(f);
            byn_fiber* w = st->exit_waiter;
            if (w && st->live_first == w && st->live_last == w) { /* the block's last other fiber ended */
                st->exit_waiter = NULL;
                byn_sched_push(w);
            }
        }
    }
}

/* Io.Simulated's clock hook: the virtual clock, which a wait moves to the earliest wake at once. */
static int64_t byn_sched_virtual_now(void) {
    return byn_sched_state_now()->virtual_now;
}

static void byn_sched_virtual_wait(int64_t until) {
    byn_sched_state* st = byn_sched_state_now();
    if (until != INT64_MAX && until > st->virtual_now) st->virtual_now = until;
}

/* Sets the kind of the current scheduler, and Io.Simulated's clock hook with its virtual clock at 0. */
static void byn_sched_kind_set(int kind) {
    byn_sched_state* st = byn_sched_state_now();
    st->kind = kind;
    if (kind == BYN_IO_SIMULATED) {
        st->now = byn_sched_virtual_now;
        st->wait = byn_sched_virtual_wait;
        st->virtual_now = 0;
    }
}

bool byn_sched_simulated(void) {
    return byn_sched_state_now()->kind == BYN_IO_SIMULATED;
}

#if defined(__linux__) || defined(__APPLE__) || defined(_WIN32)
static int64_t byn_sched_virtual_uptime(bool* simulated) {
    byn_sched_state* st = byn_sched_state_now();
    *simulated = st->kind == BYN_IO_SIMULATED;
    return st->virtual_now;
}
#endif

void byn_sched_run_io(int kind) {
    if (byn_sched_home) byn_panic("scheduler already running", NULL, 0);
    if (kind < BYN_IO_EVENTED || kind > BYN_IO_SIMULATED) byn_panic("unknown Io kind", NULL, 0);
    byn_sched_state* st = byn_sched_state_now();
    int64_t (*now)(void) = st->now;
    void (*wait)(int64_t) = st->wait;
    byn_sched_kind_set(kind);
    byn_sched_seed_read();
    st->home = byn_fiber_self();
    byn_sched_loop();
    free(st->timers);
    st->timers = NULL;
    st->cap = 0;
    st->home = NULL;
    st->kind = BYN_IO_EVENTED;
    st->now = now;
    st->wait = wait;
}

void byn_sched_run(void) {
    byn_sched_run_io(BYN_IO_EVENTED);
}

/* ── `provide io:` (spec 027 R12b, T95) ──────────────────────────────────── */

/* The new scheduler's home: its loop, run on a fiber of its own once the entering fiber first parks. It never ends:
 * byn_io_provide_exit frees it while it waits for the next park. */
static void byn_io_provide_home(void* p) {
    (void)p;
    byn_sched_loop();
    /* Every fiber of the block is parked or ended and nothing can wake one: the entering fiber can never resume. */
    byn_fiber* stuck = byn_sched_stuck();
    if (stuck) byn_sched_deadlock(stuck);
    byn_panic("the fibers of a `provide io:` block stopped before the block ended", NULL, 0);
}

void byn_io_provide_enter(byn_io_frame* fr, int kind) {
    if (kind < BYN_IO_EVENTED || kind > BYN_IO_SIMULATED) byn_panic("unknown Io kind", NULL, 0);
    byn_fiber* f = byn_fiber_self();
    byn_sched_state* outer = byn_sched_state_now();
    fr->outer = outer;
    fr->entering = f;
    fr->entering_sched = f->sched;
    fr->converted = false;
#ifdef BYN_FIBER_WINDOWS
    fr->converted = f == &byn_fiber_thread && !IsThreadAFiber();
#endif
    fr->state = calloc(1, sizeof(byn_sched_state));
    if (!fr->state) byn_panic("out of memory", NULL, 0);
    byn_sched_state* inner = fr->state;
    inner->outer = outer;
    if (outer->kind != BYN_IO_SIMULATED) { /* the same clock, so the outer deadlines still bound the block */
        inner->now = outer->now;
        inner->wait = outer->wait;
    }
    byn_sched_current = inner;
    byn_sched_kind_set(kind);
    /* The block's code runs on the entering fiber (or the thread), now a fiber of the new scheduler; the new
     * scheduler's loop runs on a fiber of its own, created here (on Windows the thread becomes a fiber only when
     * IsThreadAFiber() is false, and turns back at the exit only if it did). */
    inner->home = byn_fiber_create(byn_io_provide_home, NULL);
    inner->home->sched = inner;
    if (f != &byn_fiber_thread) byn_sched_live_unlink(f);
    f->sched = inner;
    byn_sched_live_link(f);
}

void byn_io_provide_exit(byn_io_frame* fr) {
    byn_fiber* f = byn_fiber_self();
    byn_sched_state* inner = fr->state;
    if (f != fr->entering || byn_sched_current != inner) byn_panic("exit of a `provide io:` block from another fiber", NULL, 0);
    /* The block is a scope: the entering fiber waits until every other fiber the block started has ended (a `spawn`
     * in the block into a scope opened outside it runs on the block's scheduler too). A cancel meanwhile reaches those
     * fibers through the scopes; it does not end this wait. */
    while (inner->live_first != f || inner->live_last != f) {
        inner->exit_waiter = f;
        (void)byn_sched_park_on(BYN_PARK_PROVIDE, "provide io:");
    }
    byn_sched_live_unlink(f);
    if (inner->live_first || inner->head) byn_panic("a fiber of a `provide io:` block outlived it", NULL, 0);
    byn_fiber_destroy(inner->home);
    free(inner->timers);
    free(inner);
    fr->state = NULL;
    byn_sched_current = fr->outer == &byn_sched_outermost ? NULL : fr->outer;
    f->sched = fr->entering_sched;
    if (f != &byn_fiber_thread) {
        f->creator = fr->outer->home;
        byn_sched_live_link(f);
    }
#ifdef BYN_FIBER_WINDOWS
    if (fr->converted) {
        ConvertFiberToThread();
        byn_fiber_thread.handle = NULL;
    }
#endif
}

/* ── Streamed children (spec 027 T110, T111, R10, D4) ────────────────────── */

/* A started child: its pid (the leader of its own process group on POSIX), its Job object on Windows, the parent ends
 * of its three pipes not yet taken, and its link on the live list. A taken pipe is its own byn_child_pipe, which points
 * nowhere into this record (027 plan, Runtime). */
struct byn_child {
    int pid;
    bool sched; /* started in a scheduled fiber: registered with the event loop, and its waits park */
    bool eof[3]; /* the combined read saw the end of stdout (1) or stderr (2) */
    int next; /* the stream the combined read tries first, 1 or 2, alternating */
    bool reaped; /* the event loop reaped it (POSIX): its pid may name another process now, so nothing signals it */
    char* program; /* the program as given, NUL-terminated, for the fatal-signal notice (T167); NULL if it had a NUL */
    int64_t program_len;
#ifdef _WIN32
    HANDLE process;
    HANDLE job;
    HANDLE pipes[3]; /* our end of its stdin [0], stdout [1], stderr [2]; NULL once taken or closed */
#else
    int pipes[3]; /* the same as descriptors; -1 once taken or closed */
#endif
    byn_child* live_prev;
    byn_child* live_next;
#ifndef _WIN32
    struct byn_child_slot* slot; /* its slot in the process's table, for the abort and signal paths (P7) */
#endif
};

struct byn_child_pipe {
    int which; /* BYN_CHILD_STDIN, _STDOUT or _STDERR */
    bool sched;
    bool eof;
#ifdef _WIN32
    HANDLE h;
#else
    int fd;
#endif
    byn_bytes ahead; /* a reader's bytes read and not yet returned: at most limit + 2 of a readLine, else empty */
};

/* Every started child of this worker not yet waited for or dropped, newest first (spec 027 P7: each worker keeps its
 * own). The abort path and the fatal-signal handler, which may run on any thread and take no lock, read the process's
 * slot table instead (POSIX; Windows runs one worker, so its abort path walks this list). */
static _Thread_local byn_child* byn_children_live;

#ifndef _WIN32
/* The child slot table (P7): chunks of slots, never freed, so a reader in a signal handler never touches freed memory.
 * A slot is free (pid 0), claimed (-1, being filled) or live (the pid). It is claimed with a compare-exchange and
 * released by bumping gen, then storing pid 0; a reader copies a slot whole only when pid and gen read the same before
 * and after the copy, so it sees a whole slot or none. Bounded by the most children alive at once (rule 6). */
#define BYN_CHILD_SLOTS 64
#define BYN_CHILD_PROGRAM 120
typedef struct byn_child_slot {
    int pid;
    int reaped;
    int gen;
    int program_len;
    char program[BYN_CHILD_PROGRAM];
} byn_child_slot;
typedef struct byn_child_chunk {
    byn_child_slot slots[BYN_CHILD_SLOTS];
    struct byn_child_chunk* next;
} byn_child_chunk;
static byn_child_chunk byn_child_first;
static byn_lock byn_child_grow_lock = BYN_LOCK_INIT;

static byn_child_slot* byn_child_slot_claim(int pid, const char* program, int64_t len) {
    for (byn_child_chunk* k = &byn_child_first;; k = __atomic_load_n(&k->next, __ATOMIC_ACQUIRE)) {
        for (int i = 0; i < BYN_CHILD_SLOTS; i++) {
            byn_child_slot* sl = &k->slots[i];
            int free_pid = 0;
            if (!__atomic_compare_exchange_n(&sl->pid, &free_pid, -1, false, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) continue;
            int n = program && len > 0 ? (int)(len < BYN_CHILD_PROGRAM ? len : BYN_CHILD_PROGRAM) : 0;
            for (int j = 0; j < n; j++) __atomic_store_n(&sl->program[j], program[j], __ATOMIC_RELAXED);
            __atomic_store_n(&sl->program_len, n, __ATOMIC_RELAXED);
            __atomic_store_n(&sl->reaped, 0, __ATOMIC_RELAXED);
            __atomic_store_n(&sl->pid, pid, __ATOMIC_RELEASE);
            return sl;
        }
        if (!__atomic_load_n(&k->next, __ATOMIC_ACQUIRE)) {
            byn_lock_take(&byn_child_grow_lock);
            if (!k->next) {
                byn_child_chunk* n = calloc(1, sizeof *n);
                if (!n) {
                    byn_lock_give(&byn_child_grow_lock);
                    byn_panic("out of memory", NULL, 0);
                }
                __atomic_store_n(&k->next, n, __ATOMIC_RELEASE);
            }
            byn_lock_give(&byn_child_grow_lock);
        }
    }
}

static void byn_child_slot_release(byn_child_slot* sl) {
    __atomic_add_fetch(&sl->gen, 1, __ATOMIC_ACQ_REL);
    __atomic_store_n(&sl->pid, 0, __ATOMIC_RELEASE);
}

/* A whole copy of sl when it is live, else false. Async-signal-safe. */
static bool byn_child_slot_read(byn_child_slot* sl, byn_child_slot* out) {
    int pid = __atomic_load_n(&sl->pid, __ATOMIC_ACQUIRE);
    int gen = __atomic_load_n(&sl->gen, __ATOMIC_ACQUIRE);
    if (pid <= 0) return false;
    out->pid = pid;
    out->reaped = __atomic_load_n(&sl->reaped, __ATOMIC_ACQUIRE);
    out->program_len = __atomic_load_n(&sl->program_len, __ATOMIC_RELAXED);
    if (out->program_len < 0 || out->program_len > BYN_CHILD_PROGRAM) return false;
    for (int j = 0; j < out->program_len; j++) out->program[j] = __atomic_load_n(&sl->program[j], __ATOMIC_RELAXED);
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    return __atomic_load_n(&sl->gen, __ATOMIC_RELAXED) == gen && __atomic_load_n(&sl->pid, __ATOMIC_RELAXED) == pid;
}

/* Calls each(slot, copy) for every live slot of the process; each may mark the slot reaped. Async-signal-safe. */
#define BYN_CHILD_SLOTS_EACH(sl, copy) \
    for (byn_child_chunk* byn_k_ = &byn_child_first; byn_k_; byn_k_ = __atomic_load_n(&byn_k_->next, __ATOMIC_ACQUIRE)) \
        for (int byn_i_ = 0; byn_i_ < BYN_CHILD_SLOTS; byn_i_++) \
            for (byn_child_slot* sl = &byn_k_->slots[byn_i_]; sl; sl = NULL) \
                if (byn_child_slot_read(sl, &copy))

static void byn_child_slot_mark_reaped(byn_child_slot* sl, int pid) {
    if (__atomic_load_n(&sl->pid, __ATOMIC_ACQUIRE) == pid) __atomic_store_n(&sl->reaped, 1, __ATOMIC_RELEASE);
}

int64_t byn_child_slot_count(void) {
    int64_t n = 0;
    byn_child_slot copy;
    BYN_CHILD_SLOTS_EACH(sl, copy) n++;
    return n;
}
#endif

static void byn_child_link(byn_child* c) {
#ifndef _WIN32
    sigset_t old;
    byn_child_fatal_block(&old);
    c->slot = byn_child_slot_claim(c->pid, c->program, c->program_len);
#endif
    c->live_prev = NULL;
    c->live_next = byn_children_live;
    if (byn_children_live) byn_children_live->live_prev = c;
    byn_children_live = c;
#ifndef _WIN32
    byn_child_fatal_restore(&old);
#endif
}

static void byn_child_unlink(byn_child* c) {
#ifndef _WIN32
    sigset_t old;
    byn_child_fatal_block(&old);
    if (c->slot) byn_child_slot_release(c->slot);
    c->slot = NULL;
#endif
    if (c->live_prev) c->live_prev->live_next = c->live_next;
    else byn_children_live = c->live_next;
    if (c->live_next) c->live_next->live_prev = c->live_prev;
    c->live_prev = c->live_next = NULL;
#ifndef _WIN32
    byn_child_fatal_restore(&old);
#endif
}

#ifndef _WIN32
static void byn_child_fatal_on(void);

/* c was reaped by a blocking wait: its slot says so too, before the fatal signals are unblocked again. */
static void byn_child_set_reaped(byn_child* c) {
    c->reaped = true;
    if (c->slot) byn_child_slot_mark_reaped(c->slot, c->pid);
}

static void byn_child_mark_reaped(int pid) {
    for (byn_child* c = byn_children_live; c; c = c->live_next)
        if (c->sched && c->pid == pid) {
            c->reaped = true;
            if (c->slot) byn_child_slot_mark_reaped(c->slot, pid);
        }
}
#endif

int64_t byn_child_live_count(void) {
    int64_t n = 0;
    for (byn_child* c = byn_children_live; c; c = c->live_next) n++;
    return n;
}

int64_t byn_sched_child_count(void) {
    return byn_loop_nchildren;
}

int64_t byn_child_pid(const byn_child* c) {
    return c->pid;
}

#ifdef _WIN32
/* A Job object whose handle's close kills what is still in it; NULL with the error in GetLastError. */
static HANDLE byn_win_job(void) {
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits;
    memset(&limits, 0, sizeof limits);
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    HANDLE job = CreateJobObjectW(NULL, NULL);
    if (job && !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof limits)) {
        DWORD e = GetLastError();
        CloseHandle(job);
        SetLastError(e);
        return NULL;
    }
    return job;
}

/* Each child pipe's buffer size (a hint to the pipe file system), one chunk read. */
#define BYN_CHILD_PIPE_BUFFER 65536

/* One pipe to a child (T123): a named pipe whose server end, ours, is overlapped and not inheritable (inbound: we read
 * the child's output; else we write its stdin), and whose client end, theirs, is synchronous and inheritable, as a
 * child's standard handle should be. A scheduled child's end is associated with the completion port, its synchronous
 * successes queueing no packet, so a fiber waiting on it parks (byn_child_wait_io, byn_win_pipe_op). Returns 0 or the
 * error; on an error neither handle is left open. */
static DWORD byn_win_child_pipe(bool inbound, bool sched, HANDLE* ours, HANDLE* theirs) {
    static volatile LONG serial;
    char name[80];
    snprintf(name, sizeof name, "\\\\.\\pipe\\bayan-child-%lu-%ld", (unsigned long)GetCurrentProcessId(),
             (long)InterlockedIncrement(&serial));
    *ours = *theirs = NULL;
    HANDLE h = CreateNamedPipeA(name, (inbound ? PIPE_ACCESS_INBOUND : PIPE_ACCESS_OUTBOUND) | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
                                PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1,
                                BYN_CHILD_PIPE_BUFFER, BYN_CHILD_PIPE_BUFFER, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return GetLastError();
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
    HANDLE t = CreateFileA(name, inbound ? GENERIC_WRITE | FILE_READ_ATTRIBUTES : GENERIC_READ | FILE_WRITE_ATTRIBUTES, 0, &sa,
                           OPEN_EXISTING, 0, NULL);
    DWORD e = t == INVALID_HANDLE_VALUE ? GetLastError() : 0;
    if (e == 0 && sched
        && (!CreateIoCompletionPort(h, byn_loop_port(), BYN_LOOP_KEY_IO, 0)
            || !SetFileCompletionNotificationModes(h, FILE_SKIP_COMPLETION_PORT_ON_SUCCESS)))
        e = GetLastError();
    if (e != 0) {
        if (t != INVALID_HANDLE_VALUE) CloseHandle(t);
        CloseHandle(h);
        return e;
    }
    *ours = h;
    *theirs = t;
    return 0;
}

/* Starts the prepared program suspended inside a new Job object with three pipes (byn_win_child_pipe), then resumes
 * it. */
static uint32_t byn_child_spawn(byn_spawn_args* a, byn_child* c) {
    HANDLE reads[3] = {NULL, NULL, NULL}, writes[3] = {NULL, NULL, NULL};
    HANDLE job = byn_win_job();
    DWORD e = job ? 0 : GetLastError();
    /* Ours: the write end of stdin [0], the read ends of stdout [1] and stderr [2]. */
    for (int i = 0; i < 3 && e == 0; i++)
        e = i == 0 ? byn_win_child_pipe(false, c->sched, &writes[0], &reads[0])
                   : byn_win_child_pipe(true, c->sched, &reads[i], &writes[i]);
    if (e == 0) {
        STARTUPINFOW si;
        memset(&si, 0, sizeof si);
        si.cb = sizeof si;
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = reads[0];
        si.hStdOutput = writes[1];
        si.hStdError = writes[2];
        PROCESS_INFORMATION pi;
        DWORD flags = (a->env ? CREATE_UNICODE_ENVIRONMENT : 0) | CREATE_SUSPENDED;
        if (!CreateProcessW(a->app, a->line, NULL, NULL, TRUE, flags, a->env, a->dir, &si, &pi)) e = GetLastError();
        else if (!AssignProcessToJobObject(job, pi.hProcess) || ResumeThread(pi.hThread) == (DWORD)-1) {
            e = GetLastError();
            TerminateProcess(pi.hProcess, 1);
            WaitForSingleObject(pi.hProcess, INFINITE);
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        } else {
            CloseHandle(pi.hThread);
            c->process = pi.hProcess;
            c->pid = (int)pi.dwProcessId;
        }
    }
    for (int i = 0; i < 3; i++) {
        HANDLE theirs = i == 0 ? reads[0] : writes[i];
        HANDLE ours = i == 0 ? writes[0] : reads[i];
        if (theirs) CloseHandle(theirs);
        if (e != 0 && ours) CloseHandle(ours);
        c->pipes[i] = e == 0 ? ours : NULL;
    }
    free(a->app);
    free(a->line);
    free(a->dir);
    free(a->env);
    if (e != 0) {
        if (job) CloseHandle(job);
        return byn_win_error(e);
    }
    c->job = job;
    return 0;
}
#else
/* Starts the prepared program in this process's group (owner decision Q1311 (a), T166: a terminal's Ctrl-C reaches it
 * as it reaches us, and it never reads the terminal from a background group), every signal at SIG_DFL and an empty
 * mask, with three pipes whose parent ends are close-on-exec and non-blocking (the child's ends stay blocking: each end of a pipe
 * is its own open file description). */
static uint32_t byn_child_spawn(byn_spawn_args* a, byn_child* c) {
    int p[3][2]; /* [0] stdin, [1] stdout, [2] stderr; [i][0] reads, [i][1] writes */
    int made = 0;
    uint32_t err = 0;
    for (; made < 3; made++)
        if (pipe(p[made]) != 0) {
            err = byn_io_error(errno);
            break;
        }
    pid_t pid = 0;
    if (err == 0) {
        for (int i = 0; i < 3; i++) {
            fcntl(p[i][0], F_SETFD, FD_CLOEXEC);
            fcntl(p[i][1], F_SETFD, FD_CLOEXEC);
        }
        int rc = byn_spawn_posix(a, false, false, true, false, NULL, p[0][0], p[1][1], p[2][1], &pid);
        if (rc != 0) err = byn_io_error(rc);
    }
    for (int i = 0; i < made; i++) {
        int theirs = i == 0 ? p[0][0] : p[i][1];
        int ours = i == 0 ? p[0][1] : p[i][0];
        close(theirs);
        if (err != 0) close(ours);
        else fcntl(ours, F_SETFL, fcntl(ours, F_GETFL) | O_NONBLOCK);
        c->pipes[i] = err == 0 ? ours : -1;
    }
    byn_spawn_free(a);
    if (err != 0) return err;
    c->pid = (int)pid;
    return 0;
}
#endif

uint32_t byn_child_start(byn_str program, const byn_str* args, int64_t nargs, const byn_str* directory,
                         const byn_str* env_keys, const byn_str* env_vals, const bool* env_unset, int64_t nenv,
                         byn_child** out) {
    *out = NULL;
    if (byn_sched_simulated()) return BYN_IO_UNSUPPORTED; /* 027 plan Decision 7, T120: nothing started */
    bool sched = byn_sched_in_fiber();
    if (sched && byn_fiber_self()->cancel) return BYN_STATUS_CANCELED;
    uint32_t err = byn_spawn_refuse(program, args, nargs, directory, env_keys, env_vals, env_unset, nenv);
    if (err != 0) return err;
    byn_spawn_args a;
    err = byn_spawn_prepare(program, args, nargs, directory, env_keys, env_vals, env_unset, nenv, &a);
    if (err != 0) {
        return err;
    }
    byn_child* c = calloc(1, sizeof *c);
    if (!c) byn_panic("out of memory", NULL, 0);
    c->sched = sched;
    c->next = BYN_CHILD_STDOUT;
    c->program = malloc((size_t)program.len + 1);
    if (!c->program) byn_panic("out of memory", NULL, 0);
    memcpy(c->program, program.ptr, (size_t)program.len);
    c->program[program.len] = 0;
    c->program_len = program.len;
#ifndef _WIN32
    byn_loop_sigchld_on();
    byn_child_fatal_on();
#endif
    err = byn_child_spawn(&a, c);
    if (err != 0) {
        free(c->program);
        free(c);
        return err;
    }
    if (sched) byn_sched_child_register(c->pid);
    byn_child_link(c);
    *out = c;
    return 0;
}

static void byn_child_pipe_close_handle(byn_child* c, int which) {
#ifdef _WIN32
    if (c->pipes[which]) CloseHandle(c->pipes[which]);
    c->pipes[which] = NULL;
#else
    if (c->pipes[which] >= 0) close(c->pipes[which]);
    c->pipes[which] = -1;
#endif
}

byn_child_pipe* byn_child_take(byn_child* c, int which) {
#ifdef _WIN32
    if (!c->pipes[which]) return NULL;
#else
    if (c->pipes[which] < 0) return NULL;
#endif
    byn_child_pipe* p = calloc(1, sizeof *p);
    if (!p) byn_panic("out of memory", NULL, 0);
    p->which = which;
    p->sched = c->sched;
    p->eof = c->eof[which];
#ifdef _WIN32
    p->h = c->pipes[which];
    c->pipes[which] = NULL;
#else
    p->fd = c->pipes[which];
    c->pipes[which] = -1;
#endif
    return p;
}

void byn_child_pipe_drop(byn_child_pipe* p) {
    if (!p) return;
#ifdef _WIN32
    CloseHandle(p->h);
#else
    close(p->fd);
#endif
    free(p->ahead.ptr);
    free(p);
}

#ifdef _WIN32
int byn_child_pipe_fd(const byn_child_pipe* p) {
    (void)p;
    return -1;
}
#else
int byn_child_pipe_fd(const byn_child_pipe* p) {
    return p->fd;
}
#endif

/* Off the live list, every untaken pipe closed, the record freed. */
static void byn_child_free(byn_child* c) {
    byn_child_unlink(c);
    for (int i = 0; i < 3; i++) byn_child_pipe_close_handle(c, i);
#ifdef _WIN32
    CloseHandle(c->process);
    if (c->job) {
        /* What the child started runs on after wait(), as on POSIX: the job stops killing on close first. */
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits;
        memset(&limits, 0, sizeof limits);
        SetInformationJobObject(c->job, JobObjectExtendedLimitInformation, &limits, sizeof limits);
        CloseHandle(c->job);
    }
#endif
    free(c->program);
    free(c);
}

/* The wait's result from a raw status: 0 with *code, or BYN_IO_SIGNALED with *detail (the emitter gives
 * `IoError.signaled` two empty strings), or BYN_IO_OTHER when the status could not be read (-1). */
static uint32_t byn_child_result(int status, int32_t* code, int64_t* detail) {
    if (status == -1) return BYN_IO_OTHER;
    return byn_wait_status(BYN_WAIT_DONE, (uint32_t)status, code, detail);
}

uint32_t byn_child_wait(byn_child* c, int32_t* code, int64_t* detail) {
    *code = 0;
    /* A child reading its stdin sees its end now; a taken ChildStdin stays open until its own close. */
    byn_child_pipe_close_handle(c, BYN_CHILD_STDIN);
    int status = -1;
    if (c->sched) {
        uint32_t st = byn_sched_wait_child(c->pid, &status);
        if (st == BYN_STATUS_CANCELED) {
            byn_child_drop(c);
            return st;
        }
    } else {
#ifdef _WIN32
        DWORD exit_code;
        if (WaitForSingleObject(c->process, INFINITE) == WAIT_OBJECT_0 && GetExitCodeProcess(c->process, &exit_code))
            status = (int)exit_code;
#else
        pid_t r;
        for (;;) {
            sigset_t old;
            byn_child_fatal_block(&old);
            while ((r = waitpid(c->pid, &status, WNOHANG)) < 0 && errno == EINTR) {}
            if (r != 0) byn_child_set_reaped(c);
            byn_child_fatal_restore(&old);
            if (r != 0) break;
            (void)poll(NULL, 0, 5);
        }
        if (r < 0) status = -1;
#endif
    }
    byn_child_free(c);
    return byn_child_result(status, code, detail);
}

/* The dropped child's kill-wait (027 plan Decision 4): the signal sent to its group, and how long the dropping fiber
 * waits for the child's exit before it reports the pid and goes on. Settable for tests. */
static int byn_child_kill_signal_value = 0; /* 0: SIGKILL */
static int64_t byn_child_kill_wait_ms = 1000;

void byn_child_set_kill(int sig, int64_t wait_ms) {
    byn_child_kill_signal_value = sig;
    byn_child_kill_wait_ms = wait_ms < 0 ? 1000 : wait_ms;
}

/* Kills the child: SIGKILL to the child's pid (T166: it shares our process group, so the group is not signaled and
 * what the child started itself is left to it), or TerminateJobObject, which ends the tree on Windows. No allocation
 * and no wait, so the abort path can call it. A child the event loop already reaped gets no signal: its pid may have
 * been reused. */
static void byn_child_kill(byn_child* c) {
#ifdef _WIN32
    if (!byn_child_kill_signal_value) TerminateJobObject(c->job, 1);
#else
    if (c->reaped) return;
    kill((pid_t)c->pid, byn_child_kill_signal_value ? byn_child_kill_signal_value : SIGKILL);
#endif
}

void byn_kill_all_children(void) {
#ifdef _WIN32
    for (byn_child* c = byn_children_live; c; c = c->live_next) byn_child_kill(c);
#else
    /* Every worker's children, from the slot table: no lock, no allocation (P7). */
    byn_child_slot copy;
    BYN_CHILD_SLOTS_EACH(sl, copy)
        if (!copy.reaped) kill((pid_t)copy.pid, byn_child_kill_signal_value ? byn_child_kill_signal_value : SIGKILL);
#endif
}

#ifndef _WIN32
/* Streamed children share this process's group (T166), so a terminal's Ctrl-C, Ctrl-\ or hang-up reaches them as it
 * reaches us, while a signal sent to this process alone (kill <pid>, a supervisor's SIGTERM) does not. For each of
 * these signals still at SIG_DFL when the first child starts, a handler forwards a sent signal to every live child,
 * then re-raises it under SIG_DFL (SA_RESETHAND), so the process ends as it would have. A signal the program ignores
 * or handles itself is left alone (docs/bayan-questions.md, the R10 kill on a signal). */
bool byn_child_signal_sent(int sig, int code, int pid) {
    /* The terminal's SIGINT, SIGQUIT and SIGHUP come from the kernel to the whole foreground group (si_code SI_KERNEL
     * on Linux, 0 with si_pid 0 on macOS and the BSDs), so the children have theirs; a SIGTERM is always sent. On
     * macOS and the BSDs kill(2) delivers si_code=1 (not SI_USER=0x10001) with si_pid set, so si_pid != 0 marks a sent
     * signal there; Linux uses SI_USER or SI_QUEUE. */
    if (sig == SIGTERM) return true;
#if defined(__APPLE__) || defined(__FreeBSD__) || defined(__NetBSD__) || defined(__OpenBSD__) || defined(__DragonFly__)
    (void)code;
    return pid != 0;
#else
    (void)pid;
    return code == SI_USER || code == SI_QUEUE;
#endif
}

/* How long the handler waits for the children to exit before it lists those still running (T167), in steps of 5 ms.
 * Measured on Linux x86-64 (2026-12-06), from the signal to the reaped exit, 10-20 runs each: sleep 0.5 ms, cat
 * 0.1 ms, perl 2.6 ms, node 6.3 ms, ffmpeg (testsrc to null) 17 ms, python3 25 ms on SIGINT (KeyboardInterrupt) and
 * 1.3 ms on SIGTERM; 100 ms is four times the slowest, and P3's bound for a canceled child. Settable for tests. */
static int64_t byn_child_notice_wait_ms = 100;

void byn_child_set_notice_wait(int64_t ms) {
    byn_child_notice_wait_ms = ms < 0 ? 100 : ms;
}

/* write(2) of the whole of p to stderr, retried on EINTR; an error ends it (the process is ending anyway). */
static void byn_signal_write(const char* p, size_t n) {
    while (n > 0) {
        ssize_t w = write(2, p, n);
        if (w < 0 && errno == EINTR) continue;
        if (w <= 0) return;
        p += w;
        n -= (size_t)w;
    }
}

static void byn_signal_write_str(const char* p) {
    size_t n = 0;
    while (p[n]) n++;
    byn_signal_write(p, n);
}

static void byn_signal_write_int(long long v) {
    char b[24];
    int i = (int)sizeof b;
    bool neg = v < 0;
    unsigned long long u = neg ? 0ULL - (unsigned long long)v : (unsigned long long)v;
    do b[--i] = (char)('0' + u % 10);
    while ((u /= 10) && i > 1);
    if (neg) b[--i] = '-';
    byn_signal_write(b + i, sizeof b - (size_t)i);
}

/* " <pid>" for each child still running. */
static void byn_signal_write_pids(void) {
    byn_child_slot copy;
    BYN_CHILD_SLOTS_EACH(sl, copy)
        if (!copy.reaped) {
            byn_signal_write(" ", 1);
            byn_signal_write_int(copy.pid);
        }
}

/* Waits at most byn_child_notice_wait_ms for the live children to exit (waitpid WNOHANG, poll(2) between looks; a
 * child found gone is marked reaped), then writes one stderr line per child still running and the commands that stop
 * them. Nothing when none is left. Only async-signal-safe calls. */
static void byn_child_notice(int sig) {
    int64_t left = 0;
    byn_child_slot copy;
    for (int64_t waited = 0;; waited += 5) {
        left = 0;
        BYN_CHILD_SLOTS_EACH(sl, copy) {
            if (copy.reaped) continue;
            int status;
            pid_t r;
            while ((r = waitpid((pid_t)copy.pid, &status, WNOHANG)) < 0 && errno == EINTR) {}
            if (r == (pid_t)copy.pid || (r < 0 && errno == ECHILD)) byn_child_slot_mark_reaped(sl, copy.pid);
            else left++;
        }
        if (left == 0 || waited >= byn_child_notice_wait_ms) break;
        (void)poll(NULL, 0, 5);
    }
    if (left == 0) return;
    const char* name = sig == SIGINT ? "SIGINT" : sig == SIGTERM ? "SIGTERM" : sig == SIGHUP ? "SIGHUP" : "SIGQUIT";
    BYN_CHILD_SLOTS_EACH(sl, copy) {
        if (copy.reaped) continue;
        byn_signal_write_str("child process ");
        byn_signal_write_int(copy.pid);
        if (copy.program_len > 0) {
            byn_signal_write(" (", 2);
            byn_signal_write(copy.program, (size_t)copy.program_len);
            byn_signal_write(")", 1);
        }
        byn_signal_write_str(" is still running after ");
        byn_signal_write_str(name);
        byn_signal_write("\n", 1);
    }
    byn_signal_write_str(left == 1 ? "stop it: kill" : "stop them: kill");
    byn_signal_write_pids();
    byn_signal_write_str(left == 1 ? "\nforce it: kill -9" : "\nforce them: kill -9");
    byn_signal_write_pids();
    byn_signal_write("\n", 1);
    pid_t group = getpgrp();
    if (group == getpid()) {
        /* This process led its group, so the group is it, its children and what they started. */
        byn_signal_write_str("with what they started: kill -- -");
        byn_signal_write_int(group);
        byn_signal_write("\n", 1);
    }
}

/* Only async-signal-safe calls: kill (the walk of the live list), waitpid, poll, write, sigaction, sigprocmask and raise. */
static void byn_child_on_fatal(int sig, siginfo_t* info, void* context) {
    (void)context;
    int e = errno;
    if (byn_child_signal_sent(sig, info ? info->si_code : SI_USER, info ? (int)info->si_pid : 1)) {
        byn_child_slot copy;
        BYN_CHILD_SLOTS_EACH(sl, copy)
            if (!copy.reaped) kill((pid_t)copy.pid, sig);
    }
    byn_child_notice(sig);
    struct sigaction dfl;
    dfl.sa_handler = SIG_DFL;
    sigemptyset(&dfl.sa_mask);
    dfl.sa_flags = 0;
    for (size_t i = 0; i < sizeof byn_child_fatal_signals / sizeof byn_child_fatal_signals[0]; i++)
        sigaction(byn_child_fatal_signals[i], &dfl, NULL);
    sigset_t one;
    sigemptyset(&one);
    sigaddset(&one, sig);
    sigprocmask(SIG_UNBLOCK, &one, NULL);
    errno = e;
    raise(sig);
}

static void byn_child_fatal_on(void) {
    static int64_t done; /* the first child on any worker installs the handlers */
    if (byn_atomic_exchange(&done, 1)) return;
    for (size_t i = 0; i < sizeof byn_child_fatal_signals / sizeof byn_child_fatal_signals[0]; i++) {
        struct sigaction old;
        if (sigaction(byn_child_fatal_signals[i], NULL, &old) != 0) continue;
        if ((old.sa_flags & SA_SIGINFO) || old.sa_handler != SIG_DFL) continue;
        struct sigaction sa;
        memset(&sa, 0, sizeof sa);
        sa.sa_sigaction = byn_child_on_fatal;
        byn_child_fatal_mask(&sa.sa_mask);
        sa.sa_flags = SA_RESETHAND | SA_SIGINFO;
        sigaction(byn_child_fatal_signals[i], &sa, NULL);
    }
}
#endif

void byn_child_drop(byn_child* c) {
    if (!c) return;
    byn_child_kill(c);
    bool exited;
    int64_t ms = byn_child_kill_wait_ms;
    if (c->sched) {
        int status;
        int64_t now = byn_sched_now();
        exited = byn_sched_child_wait_until(c->pid, ms > (INT64_MAX - now) / 1000000 ? INT64_MAX : now + ms * 1000000, &status);
        if (!exited) byn_sched_child_forget(c->pid);
    } else {
#ifdef _WIN32
        exited = WaitForSingleObject(c->process, (DWORD)ms) == WAIT_OBJECT_0;
#else
        /* Io.Blocking: the thread waits, looking every few milliseconds. */
        int64_t until = byn_io_monotonic_nanos() + ms * 1000000;
        int status;
        pid_t r;
        for (;;) {
            sigset_t old;
            byn_child_fatal_block(&old);
            while ((r = waitpid(c->pid, &status, WNOHANG)) < 0 && errno == EINTR) {}
            if (r != 0) byn_child_set_reaped(c);
            byn_child_fatal_restore(&old);
            if (r != 0 || byn_io_monotonic_nanos() >= until) break;
            (void)poll(NULL, 0, 5);
        }
        exited = r != 0;
#endif
    }
    if (!exited) {
        byn_stdout_flush();
        byn_stdio_binary();
        /* POSIX: in a fiber the orphan is reaped only by a later event-loop poll (a fiber waiting on a descriptor, a
         * child or a timer); under Io.Blocking nothing reaps it. Windows keeps no zombie: its handle is just closed. */
#ifdef _WIN32
        const char* after = "it is left running";
#else
        const char* after = c->sched ? "it is reaped only if the event loop polls again" : "it is not reaped";
#endif
        fprintf(stderr, "child process %d did not exit within %lld ms of its kill; %s\n", c->pid, (long long)ms, after);
        fflush(stderr);
    }
    byn_child_free(c);
}

/* A read or write limit below 1 traps, as a dynamic `limit:` below 1 does (027 plan, Data / interfaces). */
static void byn_child_check_max(int64_t max) {
    if (max < 1) byn_panic("a read limit must be at least 1", NULL, 0);
}

/* A chunk read into a caller buffer (T162) needs room for one byte, else its 0 would read as the end. */
static void byn_child_check_buffer(int64_t len) {
    if (len < 1) byn_panic("a read buffer must hold at least 1 byte", NULL, 0);
}

/* One chunk read at most: one half of Io.run's bounded capture, and the default `max:`. */
#define BYN_CHILD_CHUNK 65536

/* A buffered reader's line read, shared by a taken ChildReader and Io.stdin (027 plan Runtime): the next line of
 * *ahead without its "\n" or "\r\n" (a last line without one once fill reports the end through *eof), at most max
 * bytes, copied into alloc; 0 with *got false at the end. Never buffers more than max + 2 bytes: a longer line fails
 * too_long_code after consuming max bytes, so the next read goes on inside it (027 plan Decision 6); a line that is
 * not UTF-8 is consumed and fails BYN_IO_INVALID_UTF8. fill(ctx, want) reads at most want more bytes into *ahead,
 * setting *eof at the end, and returns 0 or the status to fail with. */
static void byn_bytes_consume(byn_bytes* b, int64_t n) {
    memmove(b->ptr, b->ptr + n, (size_t)(b->len - n));
    b->len -= n;
}

static uint32_t byn_line_read(byn_bytes* ahead, const bool* eof, int64_t max, byn_str* out, bool* got,
                              uint32_t too_long_code, byn_alloc* alloc, uint32_t (*fill)(void* ctx, int64_t want),
                              void* ctx) {
    /* A line of at most max bytes and its "\r\n" fit in max + 2: past that with no "\n" it is too long, so no more is
     * ever buffered. */
    int64_t span = max > INT64_MAX - 2 ? INT64_MAX : max + 2;
    for (;;) {
        int64_t look = ahead->len < span ? ahead->len : span;
        const uint8_t* nl = look > 0 ? memchr(ahead->ptr, '\n', (size_t)look) : NULL;
        int64_t content = -1, taken = 0;
        if (nl) {
            taken = (int64_t)(nl - ahead->ptr) + 1;
            content = taken - 1 - (taken >= 2 && ahead->ptr[taken - 2] == '\r');
        } else if (ahead->len >= span) {
            content = span; /* longer than max, whatever follows */
        } else if (*eof) {
            if (ahead->len == 0) return 0; /* the end: null */
            content = taken = ahead->len; /* the last line, without a terminator */
        }
        if (content > max) {
            byn_bytes_consume(ahead, max);
            return too_long_code;
        }
        if (content >= 0) {
            bool valid = byn_utf8_valid(ahead->ptr, content);
            if (valid) {
                *out = byn_str_copy((byn_str){ahead->ptr, content}, alloc);
                *got = true;
            }
            byn_bytes_consume(ahead, taken); /* an invalid line is consumed too: the next read starts at the next line */
            return valid ? 0 : BYN_IO_INVALID_UTF8;
        }
        uint32_t st = (*fill)(ctx, span - ahead->len);
        if (st) return st;
    }
}

#ifdef _WIN32
/* The Windows child I/O (T123) mirrors the POSIX functions below on the overlapped named pipes of byn_win_child_pipe:
 * a wait for bytes is a zero-byte overlapped read (it consumes nothing, so a canceled wait loses no byte), as poll is
 * on POSIX; the read that follows takes only what PeekNamedPipe says is there, so it completes at once; a write is one
 * overlapped WriteFile a scheduled fiber parks on. A scheduled child's pipes are on the completion port; an unscheduled
 * one's waits block the thread on an event. */

/* The BYN_WAIT_* bits of a finished zero-byte read: one canceled by its own waiter reads as not ready. */
static int byn_child_wait_result(bool ok, DWORD err) {
    if (!ok && err == ERROR_OPERATION_ABORTED) return 0;
    return byn_loop_io_result(ok ? TRUE : FALSE, err);
}

/* Waits until one of the n (at most 2) pipe handles has bytes or has ended: ready[i] gets the BYN_WAIT_* bits of each
 * found so, 0 for the others. A scheduled fiber parks (a cancel returns BYN_STATUS_CANCELED); else the thread waits.
 * No read is left pending on return. */
static uint32_t byn_child_wait_io(bool sched, const HANDLE* hs, int n, int* ready) {
    byn_loop_io w[2];
    HANDLE ev[2] = {NULL, NULL};
    memset(w, 0, sizeof w);
    int issued = 0;
    bool any = false;
    for (int i = 0; i < n; i++) ready[i] = 0;
    for (int i = 0; i < n && !any; i++) {
        w[i].h = hs[i];
        w[i].result = &ready[i];
        if (!sched) {
            ev[i] = w[i].ov.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
            if (!ev[i]) byn_panic("cannot create an event", NULL, 0);
        }
        char none;
        BOOL ok = ReadFile(hs[i], &none, 0, NULL, &w[i].ov);
        DWORD e = ok ? 0 : GetLastError();
        if (ok || e != ERROR_IO_PENDING) { /* done at once: no packet comes (FILE_SKIP_COMPLETION_PORT_ON_SUCCESS) */
            ready[i] = byn_child_wait_result(ok != FALSE, e);
            any = true;
            break;
        }
        issued = i + 1;
        if (sched) {
            w[i].f = byn_fiber_self();
            w[i].next = byn_loop_ios;
            byn_loop_ios = &w[i];
            byn_loop_nios++;
        }
    }
    uint32_t st = 0;
    if (!any && issued > 0) {
        if (sched) st = byn_sched_park_on(BYN_PARK_FD, "a child's output");
        else WaitForMultipleObjects((DWORD)issued, ev, FALSE, INFINITE);
    }
    /* What is still pending is canceled and its completion taken; one that finished meanwhile keeps its result. */
    for (int i = 0; i < issued; i++) {
        if (sched) {
            if (!w[i].done) {
                w[i].f = NULL;
                CancelIoEx(w[i].h, &w[i].ov);
                while (!w[i].done) byn_loop_take(INFINITE);
            }
            ready[i] = byn_child_wait_result(w[i].ok, w[i].err);
        } else {
            DWORD moved;
            if (WaitForSingleObject(ev[i], 0) != WAIT_OBJECT_0) CancelIoEx(w[i].h, &w[i].ov);
            BOOL ok = GetOverlappedResult(w[i].h, &w[i].ov, &moved, TRUE);
            ready[i] = byn_child_wait_result(ok != FALSE, ok ? 0 : GetLastError());
        }
    }
    for (int i = 0; i < n; i++)
        if (ev[i]) CloseHandle(ev[i]);
    if (st) {
        for (int i = 0; i < n; i++) ready[i] = 0;
        return st;
    }
    return 0;
}

/* One overlapped ReadFile (write false) or WriteFile of len bytes on h. A scheduled fiber parks on a pending one when
 * `park` (a cancel cancels it and returns BYN_STATUS_CANCELED, with what it moved first in *moved), else takes its
 * packet from the port at once; an unscheduled one waits on an event. *err gets 0 or the error. */
static uint32_t byn_win_pipe_op(HANDLE h, bool sched, bool park, bool write, void* buf, DWORD len, DWORD* moved, DWORD* err) {
    byn_loop_io w;
    memset(&w, 0, sizeof w);
    w.h = h;
    int result = 0;
    w.result = &result;
    *moved = 0;
    *err = 0;
    if (!sched) {
        w.ov.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
        if (!w.ov.hEvent) byn_panic("cannot create an event", NULL, 0);
    }
    BOOL ok = write ? WriteFile(h, buf, len, NULL, &w.ov) : ReadFile(h, buf, len, NULL, &w.ov);
    DWORD e = ok ? 0 : GetLastError();
    uint32_t st = 0;
    if (ok) {
        if (!GetOverlappedResult(h, &w.ov, moved, FALSE)) *err = GetLastError();
    } else if (e != ERROR_IO_PENDING) {
        *err = e;
    } else if (!sched) {
        if (!GetOverlappedResult(h, &w.ov, moved, TRUE)) *err = GetLastError();
    } else {
        w.next = byn_loop_ios;
        byn_loop_ios = &w;
        byn_loop_nios++;
        if (park) {
            w.f = byn_fiber_self();
            st = byn_sched_park_on(BYN_PARK_FD, write ? "a child's stdin" : "a child's output");
        }
        while (!w.done) byn_loop_take(INFINITE); /* not parked, or a cancel: byn_loop_unpark already took it */
        *moved = w.bytes;
        *err = w.ok ? 0 : w.err;
    }
    if (w.ov.hEvent) CloseHandle(w.ov.hEvent);
    return st;
}

/* One read of at most `want` bytes of what h holds now: > 0 bytes, 0 at the end, -1 when nothing is there yet, -2 on
 * an error (the POSIX byn_child_read_once on a non-blocking descriptor). */
static int64_t byn_child_read_once(HANDLE h, bool sched, uint8_t* buf, int64_t want) {
    DWORD avail = 0;
    if (!PeekNamedPipe(h, NULL, 0, NULL, &avail, NULL)) {
        DWORD e = GetLastError();
        return e == ERROR_BROKEN_PIPE || e == ERROR_PIPE_NOT_CONNECTED || e == ERROR_HANDLE_EOF ? 0 : -2;
    }
    if (avail == 0) return -1;
    if (want > BYN_CHILD_CHUNK) want = BYN_CHILD_CHUNK;
    DWORD moved, err;
    (void)byn_win_pipe_op(h, sched, false, false, buf, (DWORD)(want < (int64_t)avail ? want : (int64_t)avail), &moved, &err);
    if (err == ERROR_BROKEN_PIPE || err == ERROR_PIPE_NOT_CONNECTED || err == ERROR_HANDLE_EOF) return 0;
    if (err != 0 && err != ERROR_MORE_DATA) return -2;
    return moved > 0 ? (int64_t)moved : -1;
}

uint32_t byn_child_read_into(byn_child* c, uint8_t* ptr, int64_t len, int32_t* from, int64_t* got) {
    byn_child_check_buffer(len);
    *from = 0, *got = 0;
    if (c->sched && byn_fiber_self()->cancel) return BYN_STATUS_CANCELED;
    for (;;) {
        HANDLE hs[2];
        int which[2], n = 0;
        for (int k = 0; k < 2; k++) {
            int i = k == 0 ? c->next : 3 - c->next;
            if (c->pipes[i] && !c->eof[i]) hs[n] = c->pipes[i], which[n++] = i;
        }
        if (n == 0) return 0; /* both streams ended or taken: null */
        for (int k = 0; k < n; k++) {
            int64_t r = byn_child_read_once(hs[k], c->sched, ptr, len);
            if (r == -1) continue;
            if (r == -2) return BYN_IO_OTHER;
            if (r == 0) {
                c->eof[which[k]] = true;
                continue;
            }
            c->next = 3 - which[k]; /* the other stream goes first next time */
            *from = which[k] - 1; /* ChildStream: stdout 0, stderr 1 */
            *got = r;
            return 0;
        }
        n = 0;
        for (int i = 1; i <= 2; i++)
            if (c->pipes[i] && !c->eof[i]) hs[n++] = c->pipes[i];
        if (n == 0) continue;
        int ready[2];
        if (byn_child_wait_io(c->sched, hs, n, ready)) return BYN_STATUS_CANCELED;
    }
}

uint32_t byn_child_read(byn_child* c, int64_t max, int32_t* from, uint8_t** ptr, int64_t* len, bool* got, byn_alloc* alloc) {
    byn_child_check_max(max);
    *ptr = NULL, *len = 0, *got = false;
    uint8_t buf[BYN_CHILD_CHUNK];
    int64_t n;
    uint32_t st = byn_child_read_into(c, buf, max < BYN_CHILD_CHUNK ? max : BYN_CHILD_CHUNK, from, &n);
    if (st || n == 0) return st;
    *ptr = (uint8_t*)byn_copy_bytes(buf, n, alloc);
    *len = n;
    *got = true;
    return 0;
}

/* Reads more into p's read-ahead, at most `want` bytes: 0 when bytes came or the end was reached (p->eof), else an
 * IoError code or BYN_STATUS_CANCELED. */
static uint32_t byn_child_pipe_fill(byn_child_pipe* p, int64_t want) {
    for (;;) {
        if (want > BYN_CHILD_CHUNK) want = BYN_CHILD_CHUNK;
        byn_bytes_reserve(&p->ahead, want);
        int64_t r = byn_child_read_once(p->h, p->sched, p->ahead.ptr + p->ahead.len, want);
        if (r == -2) return BYN_IO_OTHER;
        if (r >= 0) {
            if (r == 0) p->eof = true;
            p->ahead.len += r;
            return 0;
        }
        int ready;
        if (byn_child_wait_io(p->sched, &p->h, 1, &ready)) return BYN_STATUS_CANCELED;
    }
}

static void byn_child_pipe_check(const byn_child_pipe* p, bool reader) {
    if ((p->which == BYN_CHILD_STDIN) == reader) byn_panic(reader ? "read from a child's stdin" : "write to a child's output", NULL, 0);
}

uint32_t byn_child_pipe_read_into(byn_child_pipe* p, uint8_t* ptr, int64_t len, int64_t* got) {
    byn_child_check_buffer(len);
    byn_child_pipe_check(p, true);
    *got = 0;
    if (p->sched && byn_fiber_self()->cancel) return BYN_STATUS_CANCELED;
    if (p->ahead.len > 0) { /* what a readLine took ahead comes first */
        int64_t n = p->ahead.len < len ? p->ahead.len : len;
        memcpy(ptr, p->ahead.ptr, (size_t)n);
        byn_bytes_consume(&p->ahead, n);
        *got = n;
        return 0;
    }
    while (!p->eof) {
        int64_t r = byn_child_read_once(p->h, p->sched, ptr, len);
        if (r == -2) return BYN_IO_OTHER;
        if (r > 0) {
            *got = r;
            return 0;
        }
        if (r == 0) {
            p->eof = true;
            break;
        }
        int ready;
        if (byn_child_wait_io(p->sched, &p->h, 1, &ready)) return BYN_STATUS_CANCELED;
    }
    return 0; /* the end: null */
}

uint32_t byn_child_pipe_read(byn_child_pipe* p, int64_t max, uint8_t** ptr, int64_t* len, bool* got, byn_alloc* alloc) {
    byn_child_check_max(max);
    *ptr = NULL, *len = 0, *got = false;
    uint8_t buf[BYN_CHILD_CHUNK];
    int64_t n;
    uint32_t st = byn_child_pipe_read_into(p, buf, max < BYN_CHILD_CHUNK ? max : BYN_CHILD_CHUNK, &n);
    if (st || n == 0) return st;
    *ptr = (uint8_t*)byn_copy_bytes(buf, n, alloc);
    *len = n;
    *got = true;
    return 0;
}

static uint32_t byn_child_pipe_fill_some(void* ctx, int64_t want) {
    return byn_child_pipe_fill((byn_child_pipe*)ctx, want);
}

uint32_t byn_child_pipe_read_line(byn_child_pipe* p, int64_t max, byn_str* out, bool* got, uint32_t too_long_code, byn_alloc* alloc) {
    byn_child_check_max(max);
    byn_child_pipe_check(p, true);
    *out = (byn_str){NULL, 0}, *got = false;
    if (p->sched && byn_fiber_self()->cancel) return BYN_STATUS_CANCELED;
    return byn_line_read(&p->ahead, &p->eof, max, out, got, too_long_code, alloc, byn_child_pipe_fill_some, p);
}

/* A write the child's end refuses because it closed its stdin (ERROR_NO_DATA: the pipe is being closed) or exited
 * fails closed_code, as EPIPE does on POSIX; there is no SIGPIPE to ignore. */
uint32_t byn_child_pipe_write(byn_child_pipe* p, const uint8_t* ptr, int64_t n, uint32_t closed_code) {
    byn_child_pipe_check(p, false);
    if (p->sched && byn_fiber_self()->cancel) return BYN_STATUS_CANCELED;
    int64_t sent = 0;
    while (sent < n) {
        int64_t want = n - sent > BYN_CHILD_CHUNK ? BYN_CHILD_CHUNK : n - sent;
        DWORD moved, err;
        uint32_t st = byn_win_pipe_op(p->h, p->sched, true, true, (void*)(ptr + sent), (DWORD)want, &moved, &err);
        if (st) return st;
        if (err == ERROR_NO_DATA || err == ERROR_BROKEN_PIPE || err == ERROR_PIPE_NOT_CONNECTED) return closed_code;
        if (err != 0) return BYN_IO_OTHER;
        sent += moved;
    }
    return 0;
}
#else
/* Waits until one of the n descriptors is ready for `events`: parks a scheduled fiber, else blocks the thread in poll
 * (Io.Blocking). ready[i] gets fds[i]'s BYN_WAIT_* bits. Returns 0 or BYN_STATUS_CANCELED. */
static uint32_t byn_child_wait_io(bool sched, const int* fds, int n, int events, int* ready) {
    if (sched) return byn_loop_wait_fds(fds, n, events, ready);
    struct pollfd p[2];
    short ev = (short)((events & BYN_WAIT_READ ? POLLIN : 0) | (events & BYN_WAIT_WRITE ? POLLOUT : 0));
    for (int i = 0; i < n; i++) p[i] = (struct pollfd){.fd = fds[i], .events = ev};
    while (poll(p, (nfds_t)n, -1) < 0 && errno == EINTR) {}
    for (int i = 0; i < n; i++)
        ready[i] = (p[i].revents & POLLIN ? BYN_WAIT_READ : 0) | (p[i].revents & POLLOUT ? BYN_WAIT_WRITE : 0) |
            (p[i].revents & POLLHUP ? BYN_WAIT_HUP : 0) | (p[i].revents & (POLLERR | POLLNVAL) ? BYN_WAIT_ERR : 0);
    return 0;
}

/* One read(2) of at most `want` bytes from a non-blocking descriptor: > 0 bytes, 0 at the end, -1 when nothing is there
 * yet, -2 on an error. */
static int64_t byn_child_read_once(int fd, uint8_t* buf, int64_t want) {
    for (;;) {
        ssize_t r = read(fd, buf, (size_t)(want > BYN_CHILD_CHUNK ? BYN_CHILD_CHUNK : want));
        if (r >= 0) return (int64_t)r;
        if (errno == EINTR) continue;
        return errno == EAGAIN || errno == EWOULDBLOCK ? -1 : -2;
    }
}

uint32_t byn_child_read_into(byn_child* c, uint8_t* ptr, int64_t len, int32_t* from, int64_t* got) {
    byn_child_check_buffer(len);
    *from = 0, *got = 0;
    if (c->sched && byn_fiber_self()->cancel) return BYN_STATUS_CANCELED;
    for (;;) {
        int fds[2], which[2], n = 0;
        for (int k = 0; k < 2; k++) {
            int i = k == 0 ? c->next : 3 - c->next;
            if (c->pipes[i] >= 0 && !c->eof[i]) fds[n] = c->pipes[i], which[n++] = i;
        }
        if (n == 0) return 0; /* both streams ended or taken: null */
        for (int k = 0; k < n; k++) {
            int64_t r = byn_child_read_once(fds[k], ptr, len);
            if (r == -1) continue;
            if (r == -2) return BYN_IO_OTHER;
            if (r == 0) {
                c->eof[which[k]] = true;
                continue;
            }
            c->next = 3 - which[k]; /* the other stream goes first next time */
            *from = which[k] - 1; /* ChildStream: stdout 0, stderr 1 */
            *got = r;
            return 0;
        }
        n = 0;
        for (int i = 1; i <= 2; i++)
            if (c->pipes[i] >= 0 && !c->eof[i]) fds[n++] = c->pipes[i];
        if (n == 0) continue;
        int ready[2];
        if (byn_child_wait_io(c->sched, fds, n, BYN_WAIT_READ, ready)) return BYN_STATUS_CANCELED;
    }
}

uint32_t byn_child_read(byn_child* c, int64_t max, int32_t* from, uint8_t** ptr, int64_t* len, bool* got, byn_alloc* alloc) {
    byn_child_check_max(max);
    *ptr = NULL, *len = 0, *got = false;
    uint8_t buf[BYN_CHILD_CHUNK];
    int64_t n;
    uint32_t st = byn_child_read_into(c, buf, max < BYN_CHILD_CHUNK ? max : BYN_CHILD_CHUNK, from, &n);
    if (st || n == 0) return st;
    *ptr = (uint8_t*)byn_copy_bytes(buf, n, alloc);
    *len = n;
    *got = true;
    return 0;
}

/* Reads more into p's read-ahead, at most `want` bytes: 0 when bytes came or the end was reached (p->eof), else an
 * IoError code or BYN_STATUS_CANCELED. */
static uint32_t byn_child_pipe_fill(byn_child_pipe* p, int64_t want) {
    for (;;) {
        if (want > BYN_CHILD_CHUNK) want = BYN_CHILD_CHUNK;
        byn_bytes_reserve(&p->ahead, want);
        int64_t r = byn_child_read_once(p->fd, p->ahead.ptr + p->ahead.len, want);
        if (r == -2) return BYN_IO_OTHER;
        if (r >= 0) {
            if (r == 0) p->eof = true;
            p->ahead.len += r;
            return 0;
        }
        int ready;
        if (byn_child_wait_io(p->sched, &p->fd, 1, BYN_WAIT_READ, &ready)) return BYN_STATUS_CANCELED;
    }
}

/* Drops the first n bytes of the read-ahead. */
static void byn_child_pipe_consume(byn_child_pipe* p, int64_t n) {
    byn_bytes_consume(&p->ahead, n);
}

static void byn_child_pipe_check(const byn_child_pipe* p, bool reader) {
    if ((p->which == BYN_CHILD_STDIN) == reader) byn_panic(reader ? "read from a child's stdin" : "write to a child's output", NULL, 0);
}

uint32_t byn_child_pipe_read_into(byn_child_pipe* p, uint8_t* ptr, int64_t len, int64_t* got) {
    byn_child_check_buffer(len);
    byn_child_pipe_check(p, true);
    *got = 0;
    if (p->sched && byn_fiber_self()->cancel) return BYN_STATUS_CANCELED;
    if (p->ahead.len > 0) { /* what a readLine took ahead comes first */
        int64_t n = p->ahead.len < len ? p->ahead.len : len;
        memcpy(ptr, p->ahead.ptr, (size_t)n);
        byn_child_pipe_consume(p, n);
        *got = n;
        return 0;
    }
    while (!p->eof) {
        int64_t r = byn_child_read_once(p->fd, ptr, len);
        if (r == -2) return BYN_IO_OTHER;
        if (r > 0) {
            *got = r;
            return 0;
        }
        if (r == 0) {
            p->eof = true;
            break;
        }
        int ready;
        if (byn_child_wait_io(p->sched, &p->fd, 1, BYN_WAIT_READ, &ready)) return BYN_STATUS_CANCELED;
    }
    return 0; /* the end: null */
}

uint32_t byn_child_pipe_read(byn_child_pipe* p, int64_t max, uint8_t** ptr, int64_t* len, bool* got, byn_alloc* alloc) {
    byn_child_check_max(max);
    *ptr = NULL, *len = 0, *got = false;
    uint8_t buf[BYN_CHILD_CHUNK];
    int64_t n;
    uint32_t st = byn_child_pipe_read_into(p, buf, max < BYN_CHILD_CHUNK ? max : BYN_CHILD_CHUNK, &n);
    if (st || n == 0) return st;
    *ptr = (uint8_t*)byn_copy_bytes(buf, n, alloc);
    *len = n;
    *got = true;
    return 0;
}

static uint32_t byn_child_pipe_fill_some(void* ctx, int64_t want) {
    return byn_child_pipe_fill((byn_child_pipe*)ctx, want);
}

uint32_t byn_child_pipe_read_line(byn_child_pipe* p, int64_t max, byn_str* out, bool* got, uint32_t too_long_code, byn_alloc* alloc) {
    byn_child_check_max(max);
    byn_child_pipe_check(p, true);
    *out = (byn_str){NULL, 0}, *got = false;
    if (p->sched && byn_fiber_self()->cancel) return BYN_STATUS_CANCELED;
    return byn_line_read(&p->ahead, &p->eof, max, out, got, too_long_code, alloc, byn_child_pipe_fill_some, p);
}

uint32_t byn_child_pipe_write(byn_child_pipe* p, const uint8_t* ptr, int64_t n, uint32_t closed_code) {
    byn_child_pipe_check(p, false);
    if (p->sched && byn_fiber_self()->cancel) return BYN_STATUS_CANCELED;
    struct sigaction ignore, previous;
    memset(&ignore, 0, sizeof ignore);
    ignore.sa_handler = SIG_IGN;
    sigemptyset(&ignore.sa_mask);
    int64_t sent = 0;
    while (sent < n) {
        /* SIGPIPE is ignored only around the write itself, so no other fiber runs with it ignored; a SIGPIPE raised
         * while ignored is discarded, and the write fails with EPIPE instead. */
        sigaction(SIGPIPE, &ignore, &previous);
        int64_t want = n - sent > BYN_CHILD_CHUNK ? BYN_CHILD_CHUNK : n - sent;
        ssize_t put = write(p->fd, ptr + sent, (size_t)want);
        int e = errno;
        sigaction(SIGPIPE, &previous, NULL);
        if (put > 0) {
            sent += put;
            continue;
        }
        if (put < 0 && e == EINTR) continue;
        if (put < 0 && e == EPIPE) return closed_code;
        if (put < 0 && e != EAGAIN && e != EWOULDBLOCK) return BYN_IO_OTHER;
        int ready;
        if (byn_child_wait_io(p->sched, &p->fd, 1, BYN_WAIT_WRITE, &ready)) return BYN_STATUS_CANCELED;
    }
    return 0;
}
#endif

/* ── Stdin (spec 027 T104, R11) ──────────────────────────────────────────── */

/* The one stdin read-ahead: bytes a line read or the Windows reader thread took ahead, which every stdin read
 * (readLine, the chunk reads, read(to:), readAll, readAllBytes) drains before it reads fd 0 again, so none is lost to
 * a later read. Bounded by the largest line read's max + 2 or one chunk/thread read of at most 64 KiB, whichever is
 * larger (memory-leaks rule 4); released once drained when it grew past one chunk. */
static byn_bytes byn_stdin_ahead;
/* Set by a fill that read the end; each read call clears it first, so a terminal's Ctrl-D ends one read, not stdin. */
static bool byn_stdin_eof;
/* The scheduled fiber reading stdin, NULL when none; others wait their turn in a FIFO queue of nodes on their stacks, so
 * one readable fd 0 wakes one reader and no second blocking read stalls a worker. Process-wide, under byn_stdin_qlock
 * (spec 027 P7): a waiter on another worker is woken on its home (byn_sched_wake_at). The owner alone touches the
 * read-ahead; the hand-off under the lock orders its reads after the previous owner's. */
typedef struct byn_stdin_wait {
    byn_fiber* f;
    uint64_t seq; /* the park it waits in */
    bool linked;
    struct byn_stdin_wait* next;
} byn_stdin_wait;
static byn_lock byn_stdin_qlock = BYN_LOCK_INIT;
static byn_fiber* byn_stdin_owner;
static byn_stdin_wait* byn_stdin_head;
static byn_stdin_wait* byn_stdin_tail;

static int64_t byn_stdin_drain(uint8_t* dst, int64_t n) {
    int64_t k = byn_stdin_ahead.len < n ? byn_stdin_ahead.len : n;
    if (k <= 0) return 0;
    memcpy(dst, byn_stdin_ahead.ptr, (size_t)k);
    byn_bytes_consume(&byn_stdin_ahead, k);
    if (byn_stdin_ahead.len == 0 && byn_stdin_ahead.cap > BYN_CHILD_CHUNK) {
        free(byn_stdin_ahead.ptr);
        byn_stdin_ahead = (byn_bytes){0};
    }
    return k;
}

/* Takes stdin for the running scheduled fiber, parking it behind earlier readers. A fiber canceled while it waits
 * leaves the queue; one canceled after it was handed stdin hands it on. Returns 0 or BYN_STATUS_CANCELED. */
static uint32_t byn_stdin_acquire(void) {
    byn_fiber* f = byn_fiber_self();
    if (f->cancel) return BYN_STATUS_CANCELED;
    byn_lock_take(&byn_stdin_qlock);
    if (!byn_stdin_owner) {
        byn_stdin_owner = f;
        byn_lock_give(&byn_stdin_qlock);
        return 0;
    }
    byn_stdin_wait w = {.f = f, .seq = f->park_seq + 1, .linked = true};
    if (byn_stdin_tail) byn_stdin_tail->next = &w;
    else byn_stdin_head = &w;
    byn_stdin_tail = &w;
    byn_lock_give(&byn_stdin_qlock);
    uint32_t st = byn_sched_park_on(BYN_PARK_STDIN, "Io.stdin");
    byn_lock_take(&byn_stdin_qlock);
    bool mine = byn_stdin_owner == f;
    if (w.linked) { /* left by a wake that was not the hand-off: take w off the queue before its frame goes */
        byn_stdin_wait* prev = NULL;
        for (byn_stdin_wait* q = byn_stdin_head; q; prev = q, q = q->next) {
            if (q != &w) continue;
            if (prev) prev->next = q->next;
            else byn_stdin_head = q->next;
            if (byn_stdin_tail == q) byn_stdin_tail = prev;
            break;
        }
    }
    byn_lock_give(&byn_stdin_qlock);
    if (st && mine) byn_stdin_release();
    return st;
}

/* Hands stdin to the first waiter, which is woken on its home owning it. */
static void byn_stdin_release(void) {
    byn_lock_take(&byn_stdin_qlock);
    byn_stdin_wait* next = byn_stdin_head;
    byn_stdin_owner = next ? next->f : NULL;
    if (next) {
        byn_stdin_head = next->next;
        if (!byn_stdin_head) byn_stdin_tail = NULL;
        next->linked = false;
        byn_sched_wake_at(next->f, next->seq);
    }
    byn_lock_give(&byn_stdin_qlock);
#ifdef _WIN32
    if (!next) byn_stdin_win_cancel();
#endif
}

#ifdef _WIN32
/* ── The Windows stdin reader thread (T105) ──
 * A console or an inherited pipe handle cannot be waited on through the completion port (byn_loop_associate), and R11
 * forbids changing its mode, so one thread per process, started by the first suspending read, does the blocking
 * ReadFile and is the only caller of ReadFile on stdin from then on. It reads only when asked, at most one chunk into
 * its own buffer, then posts a BYN_LOOP_KEY_STDIN packet. The worker moves the bytes into the one read-ahead
 * (byn_stdin_ahead, which only the worker touches) and wakes the parked reader. When the waiting fiber is canceled and
 * no other waiter takes over the request, CancelSynchronousIo aborts the in-flight ReadFile so no stdin is consumed;
 * ERROR_OPERATION_ABORTED returns the thread to IDLE without error or EOF, while bytes that arrived before the cancel
 * took effect still go to the read-ahead. The lock guards only the request fields below and is never held across
 * ReadFile; the thread handle is kept for CancelSynchronousIo and is never joined or waited on at exit. 0 bytes or
 * ERROR_BROKEN_PIPE end stdin for every later read (the thread then returns); another error fails the read that waits
 * for it. */
#define BYN_STDIN_IDLE 0 /* nothing asked; the thread waits */
#define BYN_STDIN_READING 1 /* asked; the thread is in or before ReadFile and owns buf */
#define BYN_STDIN_DONE 2 /* read; got and err tell the outcome until the worker takes it */
static SRWLOCK byn_stdin_lock = SRWLOCK_INIT;
static CONDITION_VARIABLE byn_stdin_asked = CONDITION_VARIABLE_INIT;
static CONDITION_VARIABLE byn_stdin_read_done = CONDITION_VARIABLE_INIT;
static struct {
    HANDLE h;
    HANDLE thread; /* kept for CancelSynchronousIo; never joined or waited on at exit */
    uint8_t* buf; /* BYN_CHILD_CHUNK bytes, the thread's; freed at the end */
    int state; /* under the lock */
    DWORD want, got, err; /* under the lock */
    bool cancel; /* under the lock: cancel requested for the current READING state */
    bool started; /* the rest: the worker's only */
    bool refused; /* the thread could not start: reads stay blocking */
    bool end;
    uint32_t error; /* a read error no read has returned yet */
    byn_fiber* waiter; /* the fiber parked for the thread's read */
} byn_stdin_win;

static DWORD WINAPI byn_stdin_thread(void* arg) {
    (void)arg;
    for (;;) {
        AcquireSRWLockExclusive(&byn_stdin_lock);
        while (byn_stdin_win.state != BYN_STDIN_READING) SleepConditionVariableSRW(&byn_stdin_asked, &byn_stdin_lock, INFINITE, 0);
        if (byn_stdin_win.cancel) {
            byn_stdin_win.cancel = false;
            byn_stdin_win.state = BYN_STDIN_IDLE;
            WakeAllConditionVariable(&byn_stdin_read_done);
            ReleaseSRWLockExclusive(&byn_stdin_lock);
            PostQueuedCompletionStatus(byn_loop_iocp, 0, BYN_LOOP_KEY_STDIN, NULL);
            continue;
        }
        DWORD want = byn_stdin_win.want;
        ReleaseSRWLockExclusive(&byn_stdin_lock);
        DWORD got = 0;
        BOOL ok = ReadFile(byn_stdin_win.h, byn_stdin_win.buf, want, &got, NULL);
        DWORD err = ok ? 0 : GetLastError();
        AcquireSRWLockExclusive(&byn_stdin_lock);
        byn_stdin_win.cancel = false;
        if (!ok && err == ERROR_OPERATION_ABORTED) {
            byn_stdin_win.state = BYN_STDIN_IDLE;
            WakeAllConditionVariable(&byn_stdin_read_done);
            ReleaseSRWLockExclusive(&byn_stdin_lock);
            PostQueuedCompletionStatus(byn_loop_iocp, 0, BYN_LOOP_KEY_STDIN, NULL);
            continue;
        }
        byn_stdin_win.got = ok ? got : 0;
        byn_stdin_win.err = err;
        byn_stdin_win.state = BYN_STDIN_DONE;
        WakeAllConditionVariable(&byn_stdin_read_done);
        ReleaseSRWLockExclusive(&byn_stdin_lock);
        PostQueuedCompletionStatus(byn_loop_iocp, 0, BYN_LOOP_KEY_STDIN, NULL); /* fails harmlessly once exit closed it */
        if ((ok && got == 0) || err == ERROR_BROKEN_PIPE) return 0;
    }
}

static bool byn_stdin_win_started(void) {
    return byn_stdin_win.started;
}

/* Cancels an in-flight ReadFile on the reader thread with CancelSynchronousIo. ERROR_OPERATION_ABORTED returns the
 * thread to IDLE with no bytes taken; bytes that arrived before the cancel took effect still land in the read-ahead. */
static void byn_stdin_win_cancel(void) {
    if (!byn_stdin_win.started || !byn_stdin_win.thread) return;
    AcquireSRWLockExclusive(&byn_stdin_lock);
    if (byn_stdin_win.state != BYN_STDIN_READING) {
        ReleaseSRWLockExclusive(&byn_stdin_lock);
        return;
    }
    byn_stdin_win.cancel = true;
    ReleaseSRWLockExclusive(&byn_stdin_lock);
    for (int tries = 0; tries < 64; tries++) {
        if (CancelSynchronousIo(byn_stdin_win.thread)) break;
        if (GetLastError() != ERROR_NOT_FOUND) break;
        AcquireSRWLockExclusive(&byn_stdin_lock);
        bool still = byn_stdin_win.state == BYN_STDIN_READING && byn_stdin_win.cancel;
        ReleaseSRWLockExclusive(&byn_stdin_lock);
        if (!still) break;
        if (tries < 8) SwitchToThread();
        else Sleep(1);
    }
}

/* Starts the thread on the first suspending read. False when it cannot start (no stdin handle, no thread): the reads
 * then block the worker as before T105. */
static bool byn_stdin_win_start(void) {
    if (byn_stdin_win.started) return true;
    if (byn_stdin_win.refused) return false;
    byn_stdin_win.refused = true;
    _invalid_parameter_handler prev = _set_invalid_parameter_handler(byn_rt_noop_invalid_parameter);
    intptr_t osf = _get_osfhandle(0);
    _set_invalid_parameter_handler(prev);
    /* -1 is INVALID_HANDLE_VALUE, -2 is _NO_CONSOLE_FILENO (no console attached). */
    if (osf == -1 || osf == -2 || osf == 0) return false;
    HANDLE h = (HANDLE)osf;
    uint8_t* buf = malloc(BYN_CHILD_CHUNK);
    if (!buf) byn_panic("out of memory", NULL, 0);
    byn_stdin_win.h = h;
    byn_stdin_win.buf = buf;
    byn_loop_port(); /* the thread posts to it */
    HANDLE t = CreateThread(NULL, 64 * 1024, byn_stdin_thread, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (!t) {
        free(buf);
        byn_stdin_win.buf = NULL;
        return false;
    }
    byn_stdin_win.thread = t;
    byn_stdin_win.started = true;
    byn_stdin_win.refused = false;
    return true;
}

/* Moves a finished read into the read-ahead, or records the end or the error. */
static void byn_stdin_win_collect(void) {
    AcquireSRWLockExclusive(&byn_stdin_lock);
    bool done = byn_stdin_win.state == BYN_STDIN_DONE;
    DWORD got = byn_stdin_win.got, err = byn_stdin_win.err;
    if (done) byn_stdin_win.state = BYN_STDIN_IDLE;
    ReleaseSRWLockExclusive(&byn_stdin_lock);
    if (!done) return;
    if (got > 0) {
        byn_bytes_reserve(&byn_stdin_ahead, got);
        memcpy(byn_stdin_ahead.ptr + byn_stdin_ahead.len, byn_stdin_win.buf, got);
        byn_stdin_ahead.len += got;
    } else if (err == 0 || err == ERROR_BROKEN_PIPE) {
        byn_stdin_win.end = true;
        free(byn_stdin_win.buf); /* the thread has returned or is returning without touching it */
        byn_stdin_win.buf = NULL;
        if (byn_stdin_win.thread) {
            CloseHandle(byn_stdin_win.thread);
            byn_stdin_win.thread = NULL;
        }
    } else {
        byn_stdin_win.error = byn_win_error(err);
    }
}

/* The packet of a finished read: its bytes go to the read-ahead and the parked reader, if any, wakes. */
static void byn_stdin_win_dispatch(void) {
    byn_stdin_win_collect();
    byn_fiber* f = byn_stdin_win.waiter;
    byn_stdin_win.waiter = NULL;
    if (f) byn_sched_push(f);
}

static bool byn_stdin_win_busy(void) {
    return byn_stdin_win.waiter != NULL;
}

/* Until the read-ahead holds more than `have` bytes, stdin has ended, or a read failed: asks the thread for at most
 * `want` bytes when it is idle, then parks the running fiber (sched) or blocks the thread on the lock's condition. */
static uint32_t byn_stdin_win_wait(bool sched, int64_t have, int64_t want) {
    for (;;) {
        byn_stdin_win_collect();
        if (byn_stdin_ahead.len > have || byn_stdin_win.end) return 0;
        if (byn_stdin_win.error) {
            uint32_t e = byn_stdin_win.error;
            byn_stdin_win.error = 0;
            return e;
        }
        AcquireSRWLockExclusive(&byn_stdin_lock);
        if (byn_stdin_win.state == BYN_STDIN_IDLE) {
            byn_stdin_win.want = (DWORD)(want < 1 ? 1 : want > BYN_CHILD_CHUNK ? BYN_CHILD_CHUNK : want);
            byn_stdin_win.state = BYN_STDIN_READING;
            WakeConditionVariable(&byn_stdin_asked);
        }
        if (!sched) {
            while (byn_stdin_win.state == BYN_STDIN_READING) SleepConditionVariableSRW(&byn_stdin_read_done, &byn_stdin_lock, INFINITE, 0);
            ReleaseSRWLockExclusive(&byn_stdin_lock);
            continue;
        }
        ReleaseSRWLockExclusive(&byn_stdin_lock);
        /* A packet posted meanwhile is dequeued only once this fiber has parked, on this thread. */
        byn_stdin_win.waiter = byn_fiber_self();
        if (byn_sched_park(BYN_PARK_STDIN)) return BYN_STATUS_CANCELED;
    }
}
#endif

/* Takes a canceled waiter out of the queue (on Windows also out of the wait for the reader thread, canceling the
 * in-flight ReadFile when no other waiter is queued to take it over). */
static void byn_stdin_unpark(byn_fiber* f) {
#ifdef _WIN32
    if (byn_stdin_win.waiter == f) {
        byn_stdin_win.waiter = NULL;
        if (!byn_stdin_head) byn_stdin_win_cancel();
        return;
    }
#endif
    byn_lock_take(&byn_stdin_qlock);
    byn_stdin_wait* prev = NULL;
    for (byn_stdin_wait* w = byn_stdin_head; w; prev = w, w = w->next) {
        if (w->f != f) continue;
        if (prev) prev->next = w->next;
        else byn_stdin_head = w->next;
        if (byn_stdin_tail == w) byn_stdin_tail = prev;
        w->linked = false;
        break;
    }
    byn_lock_give(&byn_stdin_qlock);
}

/* One read(2) of fd 0 into buf, at most want bytes. In a scheduled fiber it first parks until poll says fd 0 is
 * readable (or hung up), so the read that follows does not block the worker; fd 0 stays blocking (no O_NONBLOCK on
 * fds 0-2, R11). Elsewhere the read blocks the thread. *n gets the count, 0 at the end. On Windows a scheduled fiber
 * parks for the reader thread (T105), which every later read then goes through; the read-ahead is empty here. */
static uint32_t byn_stdin_read_fd(bool sched, uint8_t* buf, int64_t want, int64_t* n) {
    *n = 0;
#ifdef _WIN32
    if ((sched && byn_stdin_win_start()) || byn_stdin_win.started) {
        uint32_t st = byn_stdin_win_wait(sched, byn_stdin_ahead.len, want);
        if (!st) *n = byn_stdin_drain(buf, want);
        return st;
    }
    static bool binary;
    if (!binary) {
        binary = true;
        _setmode(0, _O_BINARY);
    }
    int r = _read(0, buf, want > INT_MAX ? INT_MAX : (unsigned)want);
    if (r < 0) return byn_io_error(errno);
    *n = r;
#else
    size_t w = want > SSIZE_MAX ? (size_t)SSIZE_MAX : (size_t)want;
    for (;;) {
        if (sched) {
            int ready;
            if (byn_loop_wait_fds((int[]){0}, 1, BYN_WAIT_READ, &ready)) return BYN_STATUS_CANCELED;
        }
        ssize_t r;
        do r = read(0, buf, w);
        while (r < 0 && errno == EINTR);
        if (r >= 0) {
            *n = (int64_t)r;
            return 0;
        }
        if (errno != EAGAIN && errno != EWOULDBLOCK) return byn_io_error(errno);
        if (!sched) {
            struct pollfd pf = {.fd = 0, .events = POLLIN};
            int pr;
            do pr = poll(&pf, 1, -1);
            while (pr < 0 && errno == EINTR);
            if (pr < 0) return byn_io_error(errno);
        }
    }
#endif
    return 0;
}

static uint32_t byn_stdin_fill(void* ctx, int64_t want) {
    bool sched = *(const bool*)ctx;
    if (want > BYN_CHILD_CHUNK) want = BYN_CHILD_CHUNK;
#ifdef _WIN32
    if ((sched && byn_stdin_win_start()) || byn_stdin_win.started) { /* the thread's bytes land in the read-ahead */
        int64_t have = byn_stdin_ahead.len;
        uint32_t st = byn_stdin_win_wait(sched, have, want);
        if (!st && byn_stdin_ahead.len == have) byn_stdin_eof = true;
        return st;
    }
#endif
    byn_bytes_reserve(&byn_stdin_ahead, want);
    int64_t n;
    uint32_t st = byn_stdin_read_fd(sched, byn_stdin_ahead.ptr + byn_stdin_ahead.len, want, &n);
    if (st) return st;
    if (n == 0) byn_stdin_eof = true;
    byn_stdin_ahead.len += n;
    return 0;
}

uint32_t byn_io_stdin_read(uint8_t* ptr, int64_t len, int64_t* got) {
    if (len < 1) byn_panic("a read buffer must hold at least 1 byte", NULL, 0);
    *got = 0;
    if (byn_sched_simulated()) return BYN_IO_UNSUPPORTED; /* 027 plan Decision 7 */
    byn_stdout_flush(); /* a prompt written before the read must not wait in the buffer while it parks */
    bool sched = byn_sched_in_fiber();
    if (sched && byn_stdin_acquire()) return BYN_STATUS_CANCELED;
    uint32_t st = 0;
    int64_t n = byn_stdin_drain(ptr, len);
    if (n == 0) st = byn_stdin_read_fd(sched, ptr, len, &n);
    if (sched) byn_stdin_release();
    *got = st ? 0 : n;
    return st;
}

uint32_t byn_io_stdin_read_line(int64_t max, byn_str* out, bool* got, uint32_t too_long_code, byn_alloc* alloc) {
    if (max < 1) byn_panic("a read limit must be at least 1", NULL, 0);
    *out = (byn_str){NULL, 0}, *got = false;
    if (byn_sched_simulated()) return BYN_IO_UNSUPPORTED; /* 027 plan Decision 7 */
    byn_stdout_flush();
    bool sched = byn_sched_in_fiber();
    if (sched && byn_stdin_acquire()) return BYN_STATUS_CANCELED;
    byn_stdin_eof = false;
    uint32_t st = byn_line_read(&byn_stdin_ahead, &byn_stdin_eof, max, out, got, too_long_code, alloc, byn_stdin_fill, &sched);
    byn_stdin_eof = false;
    if (sched) byn_stdin_release();
    return st;
}

/* ── Scopes (spec 027 T29) ───────────────────────────────────────────────── */

/* A live child of a scope, linked into its list until the child's body returns. */
struct byn_scope_child {
    byn_scope* scope;
    byn_scope_fn* fn;
    void* arg;
    byn_fiber* fiber;
    byn_scope_child* prev;
    byn_scope_child* next;
};

/* Takes a parked fiber out of whatever it waits on and makes it ready, so it sees its cancel. */
static void byn_sched_unpark(byn_fiber* f) {
    switch (f->parked) {
    case BYN_PARK_TIMER:
        byn_sched_timer_take(&f->timer);
        break;
    case BYN_PARK_FD:
    case BYN_PARK_CHILD:
        byn_loop_unpark(f);
        break;
    case BYN_PARK_SCOPE:
        for (byn_scope* s = f->scope; s && s->owner == f; s = s->outer) s->waiting = false;
        break;
    case BYN_PARK_CHANNEL:
        byn_channel_unpark(f);
        break;
    case BYN_PARK_STDIN:
        byn_stdin_unpark(f);
        break;
    case BYN_PARK_POST:
        break;
    default:
        return; /* running or already ready */
    }
    byn_sched_push(f);
}

/* Requests a cancel targeting `target` of f. f keeps the outermost target; a new or outer one wakes f and reaches
 * the unfinished children of every scope f opened inside the target. */
static void byn_fiber_cancel(byn_fiber* f, byn_scope* target) {
    if (f->cancel && f->cancel->depth <= target->depth) return;
    if (byn_shield_hold(f, target)) return;
    f->cancel = target;
    byn_sched_unpark(f);
    for (byn_scope* s = f->scope; s && s->owner == f && s->depth >= target->depth; s = s->outer)
        for (byn_scope_child* c = s->children; c; c = c->next) byn_fiber_cancel(c->fiber, target);
}

static void byn_scope_park(byn_scope* s, const char* op) {
    s->waiting = true;
    byn_sched_park_on(BYN_PARK_SCOPE, op);
}

static void byn_scope_child_main(void* p) {
    byn_scope_child* c = p;
    byn_scope* s = c->scope;
    void* payload = NULL;
    uint32_t st = c->fn(c->arg, &payload);
    if (c->prev) c->prev->next = c->next;
    else s->children = c->next;
    if (c->next) c->next->prev = c->prev;
    free(c);
    s->live--;
    if (st != 0 && st != BYN_STATUS_CANCELED && !s->canceled && s->failure == 0) {
        s->failure = st;
        s->payload = payload;
        byn_scope_cancel(s);
    }
    if (s->waiting) {
        s->waiting = false;
        byn_sched_push(s->owner);
    } else if (s->owner->parked == BYN_PARK_INLINE) {
        byn_sched_push(s->owner); /* Io.Blocking: the parent of an inline spawn continues */
    }
}

/* The depth of the running fiber's innermost scope or shield region, 0 when it has none: a scope or shield opened now
 * is one deeper, so a cancel of anything opened before it is outside it (T76). */
static int64_t byn_fiber_depth(const byn_fiber* f) {
    int64_t d = f->scope ? f->scope->depth : 0;
    if (f->shield && f->shield->region.depth > d) d = f->shield->region.depth;
    return d;
}

void byn_scope_open(byn_scope* s, int64_t limit) {
    byn_sched_check("scope outside a scheduled fiber");
    byn_fiber* f = byn_fiber_self();
    *s = (byn_scope){.owner = f, .outer = f->scope, .depth = byn_fiber_depth(f) + 1, .limit = limit};
    s->deadline.index = -1;
    f->scope = s;
}

uint32_t byn_scope_spawn(byn_scope* s, byn_scope_fn* fn, void* arg) {
    byn_fiber* f = byn_fiber_self();
    if (f != s->owner || f->scope != s) byn_panic("spawn into a scope that is not the running fiber's innermost", NULL, 0);
    while (s->limit > 0 && s->live >= s->limit && !f->cancel) byn_scope_park(s, "limit:");
    if (f->cancel) return BYN_STATUS_CANCELED;
    byn_scope_child* c = malloc(sizeof *c);
    if (!c) byn_panic("out of memory", NULL, 0);
    *c = (byn_scope_child){.scope = s, .fn = fn, .arg = arg, .next = s->children};
    if (c->next) c->next->prev = c;
    s->children = c;
    s->live++;
    c->fiber = byn_sched_spawn(byn_scope_child_main, c);
    c->fiber->scope = s;
    byn_sched_site(c->fiber, s->site_name, s->site_file, s->site_line);
    s->site_name = s->site_file = NULL;
    s->site_line = 0;
    if (byn_sched_state_now()->kind == BYN_IO_BLOCKING) {
        /* R12: the child runs inline to its end before the parent continues. A cancel of the parent meanwhile reaches
         * the child (byn_fiber_cancel), whose end wakes the parent; nothing else does. The child was spawned, so the
         * parent's pending cancel is seen at its next suspend point, not here. */
        byn_sched_park_on(BYN_PARK_INLINE, "spawn");
    }
    return 0;
}

void byn_scope_site(byn_scope* s, const char* name, const char* file, int line) {
    s->site_name = name;
    s->site_file = file;
    s->site_line = line;
}

void byn_scope_cancel(byn_scope* s) {
    s->canceled = true;
    byn_fiber_cancel(s->owner, s);
}

void byn_scope_cancel_child(byn_scope* s, byn_worker* w, uint64_t id) {
    if (w == byn_worker_now) {
        byn_fiber* f = w ? byn_worker_find(w, id) : NULL;
        if (f) byn_fiber_cancel(f, s);
        return;
    }
    byn_msg* m = byn_msg_new(BYN_MSG_CANCEL_CHILD, id);
    m->p = s;
    byn_worker_post_msg(w, m);
}

bool byn_scope_cancel_is_mine(const byn_scope* s) {
    return byn_fiber_self()->cancel == s;
}

/* Takes s's deadline off the timer heap, if it is there. */
static void byn_scope_disarm(byn_scope* s) {
    byn_sched_timer_take(&s->deadline);
}

/* s's deadline was reached: it fails s unless a child failure or another cancel of s came first. */
static void byn_scope_expire(byn_scope* s) {
    if (s->failure != 0 || s->canceled) return;
    s->failure = s->deadline_code;
    s->payload = NULL;
    byn_scope_cancel(s);
}

void byn_scope_deadline(byn_scope* s, int64_t until, uint32_t code) {
    if (s->owner != byn_fiber_self() || s->owner->scope != s) byn_panic("deadline on a scope that is not the running fiber's innermost", NULL, 0);
    if (s->deadline.index >= 0) {
        if (until >= s->deadline.wake) return;
        byn_sched_timer_take(&s->deadline);
    } else if (s->deadline.scope) {
        return; /* already fired */
    }
    s->deadline = (byn_timer){.wake = until, .seq = byn_sched_seq++, .index = -1, .scope = s};
    s->deadline_code = code;
    if (until <= byn_sched_now()) byn_scope_expire(s);
    else byn_sched_heap_push(&s->deadline);
}

void byn_scope_timeout(byn_scope* s, int64_t nanos, uint32_t code) {
    int64_t now = byn_sched_now();
    byn_scope_deadline(s, nanos <= 0 ? now : nanos > INT64_MAX - now ? INT64_MAX : now + nanos, code);
}

/* Unlinks s from its cancel cell's list, if it is attached. */
static void byn_cell_lock(byn_cancel_cell* c);
static void byn_cell_unlock(byn_cancel_cell* c);

static void byn_scope_detach(byn_scope* s) {
    byn_cancel_cell* c = s->cell;
    if (!c) return;
    byn_cell_lock(c);
    if (s->cell_prev) s->cell_prev->cell_next = s->cell_next;
    else c->scopes = s->cell_next;
    if (s->cell_next) s->cell_next->cell_prev = s->cell_prev;
    byn_cell_unlock(c);
    s->cell = NULL;
    s->cell_prev = s->cell_next = NULL;
}

uint32_t byn_scope_exit(byn_scope* s, bool early) {
    byn_fiber* f = byn_fiber_self();
    if (f != s->owner || f->scope != s) byn_panic("exit of a scope that is not the running fiber's innermost", NULL, 0);
    if (early) {
        byn_scope_disarm(s);
        for (byn_scope_child* c = s->children; c; c = c->next) byn_fiber_cancel(c->fiber, s);
    }
    while (s->live > 0) byn_scope_park(s, "scope");
    byn_scope_disarm(s);
    byn_scope_detach(s);
    f->scope = s->outer;
    if (f->cancel && !byn_scope_cancel_is_mine(s)) return BYN_STATUS_CANCELED;
    f->cancel = NULL;
    return s->failure;
}

/* ── Tasks (spec 027 T56) ───────────────────────────────────────────────── */

/* A task's child body: runs the task's fn, records its end in the task, then hands a failure to the scope unless the
 * task collects it. The scope's child bookkeeping (byn_scope_child_main) runs after this returns and wakes the owner
 * when it waits. */
static uint32_t byn_task_main(void* p, void** payload) {
    byn_task* t = p;
    void* q = NULL;
    uint32_t st = t->fn(t->arg, &q);
    t->status = st;
    t->done = true;
    if (t->collect && st != BYN_STATUS_CANCELED) {
        t->payload = q;
        return 0;
    }
    *payload = q;
    return st;
}

uint32_t byn_scope_spawn_task(byn_scope* s, byn_task* t, byn_scope_fn* fn, void* arg, bool collect, byn_task** list) {
    *t = (byn_task){.scope = s, .fn = fn, .arg = arg, .collect = collect};
    uint32_t st = byn_scope_spawn(s, byn_task_main, t);
    if (st != 0) return st;
    t->list = list;
    t->next = *list;
    if (t->next) t->next->prev = t;
    *list = t;
    return 0;
}

uint32_t byn_task_join(byn_task* t) {
    byn_fiber* f = byn_fiber_self();
    if (f != t->scope->owner) byn_panic("join of a task from a fiber that does not own its scope", NULL, 0);
    /* A child of t's scope ending wakes the owner while the scope waits; another child's end only loops. */
    while (!t->done && !f->cancel) byn_scope_park(t->scope, "join");
    if (f->cancel) return BYN_STATUS_CANCELED;
    return t->status;
}

void byn_task_release(byn_task* t) {
    if (!t->done) return;
    if (t->prev) t->prev->next = t->next;
    else *t->list = t->next;
    if (t->next) t->next->prev = t->prev;
    free(t->payload);
    free(t);
}

void byn_task_free_all(byn_task** list) {
    byn_task* t = *list;
    while (t) {
        byn_task* next = t->next;
        free(t->payload);
        free(t);
        t = next;
    }
    *list = NULL;
}

/* ── Fiber (spec 027 T70) ────────────────────────────────────────────────── */

uint32_t byn_fiber_check_canceled(void) {
    if (!byn_sched_home || byn_fiber_self() == byn_sched_home) return 0;
    return byn_fiber_self()->cancel ? BYN_STATUS_CANCELED : 0;
}

/* ── Shields (spec 027 T76) ──────────────────────────────────────────────── */

/* Arms sh's limit, nanos from now on the scheduler current at its entry (a cancel may reach the fiber from a
 * `provide io:` block's, or while it runs in a block entered after sh, which ends before sh does); an explicit
 * shield's is capped at the earliest armed limit of the active shields around it on the same clock, a `defer`
 * shield's grace is its own (Q4). A limit already passed expires sh at once. */
static void byn_shield_arm(byn_shield* sh) {
    byn_sched_state* cur = byn_sched_current;
    byn_sched_state* st = sh->sched;
    byn_sched_current = st;
    int64_t now = byn_sched_now();
    int64_t wake = sh->nanos <= 0 ? now : sh->nanos > INT64_MAX - now ? INT64_MAX : now + sh->nanos;
    if (!sh->grace)
        for (byn_shield* o = sh->outer; o; o = o->outer) {
            byn_timer* t = &o->region.deadline;
            if (!o->expired && t->index >= 0 && (o->sched == st || byn_sched_shares_clock(o->sched, st)) && t->wake < wake)
                wake = t->wake;
        }
    sh->region.deadline = (byn_timer){.wake = wake, .seq = byn_sched_seq++, .index = -1, .shield = sh};
    if (wake > now) byn_sched_heap_push(&sh->region.deadline);
    byn_sched_current = cur;
    if (wake <= now) byn_shield_expire(sh);
}

/* Holds a cancel of target on f when an active shield of f is inside the target. Each such shield keeps its own
 * budget (owner Q4, 2026-12-07): it records the outermost target it holds, and a `defer` shield arms its grace when
 * a cancel first reaches it, even one an enclosing shield already holds. The children of f's scopes outside the
 * outermost holding shield are canceled now; those inside it are reached when the hold ends. Returns false when no
 * shield holds it. */
static bool byn_shield_hold(byn_fiber* f, byn_scope* target) {
    byn_shield* outermost = NULL;
    for (byn_shield* sh = f->shield; sh; sh = sh->outer) {
        if (sh->expired || target->depth >= sh->region.depth) continue;
        if (!sh->held || target->depth < sh->held->depth) sh->held = target;
        if (sh->grace && sh->region.deadline.index < 0) byn_shield_arm(sh);
        if (sh->expired) sh->held = NULL; /* the grace was already past: this hold just ended */
        else outermost = sh;
    }
    if (!outermost) return false;
    for (byn_scope* s = f->scope; s && s->owner == f && s->depth >= target->depth; s = s->outer)
        if (s->depth < outermost->region.depth)
            for (byn_scope_child* c = s->children; c; c = c->next) byn_fiber_cancel(c->fiber, target);
    return true;
}

/* sh's limit passed: sh stops holding, while the shields inside it keep their own budgets (Q4). The cancel it held
 * goes on outward, then its region is canceled, so the body unwinds at its next suspend point once no shield inside
 * it holds that cancel. */
static void byn_shield_expire(byn_shield* sh) {
    byn_fiber* f = sh->region.owner;
    if (sh->expired) return;
    sh->expired = true;
    byn_sched_timer_take(&sh->region.deadline);
    byn_scope* held = sh->held;
    sh->held = NULL;
    if (held) {
        sh->outward = true;
        byn_fiber_cancel(f, held);
    }
    byn_fiber_cancel(f, &sh->region);
}

void byn_shield_enter(byn_shield* sh, int64_t nanos, bool grace) {
    *sh = (byn_shield){.nanos = nanos, .grace = grace};
    sh->region.deadline.index = -1;
    if (!byn_sched_in_fiber()) return;
    byn_fiber* f = byn_fiber_self();
    sh->outer = f->shield;
    sh->region.owner = f;
    sh->region.outer = f->scope;
    sh->region.depth = byn_fiber_depth(f) + 1;
    sh->sched = byn_sched_state_now();
    f->shield = sh;
    byn_scope* pending = f->cancel;
    if (pending) {
        f->cancel = NULL;
        if (!byn_shield_hold(f, pending)) f->cancel = pending;
    }
    byn_scope* held = NULL; /* the outermost cancel the enclosing shields hold reaches sh too (Q4) */
    for (byn_shield* o = sh->outer; o; o = o->outer)
        if (!o->expired && o->held && (!held || o->held->depth < held->depth)) held = o->held;
    if (held) byn_shield_hold(f, held);
    if (!grace && !sh->expired) byn_shield_arm(sh);
}

uint32_t byn_shield_exit(byn_shield* sh, uint32_t code) {
    byn_fiber* f = sh->region.owner;
    if (!f) return 0;
    if (f != byn_fiber_self() || f->shield != sh) byn_panic("exit of a shield that is not the running fiber's innermost", NULL, 0);
    byn_sched_timer_take(&sh->region.deadline);
    f->shield = sh->outer;
    if (sh->expired) {
        if (f->cancel == &sh->region) f->cancel = NULL;
        /* a cancel it held went on outward: the body was cut short even when an enclosing shield holds that cancel */
        if (f->cancel || sh->outward) return BYN_STATUS_CANCELED;
        return code;
    }
    if (sh->held) byn_fiber_cancel(f, sh->held);
    sh->held = NULL;
    return f->cancel ? BYN_STATUS_CANCELED : 0;
}

/* A panic unwinds past the fiber's shields without their grace (R7): their limits are disarmed, the outermost held
 * cancel is pending again, and the `defer panicking` handlers run unshielded. */
static void byn_shield_drop_all(void) {
    if (!byn_sched_in_fiber()) return;
    byn_fiber* f = byn_fiber_self();
    byn_scope* held = NULL;
    for (byn_shield* sh = f->shield; sh; sh = sh->outer) {
        byn_sched_timer_take(&sh->region.deadline);
        if (sh->held && (!held || sh->held->depth < held->depth)) held = sh->held;
        if (f->cancel == &sh->region) f->cancel = NULL; /* the region's frame is being unwound */
    }
    if (held && (!f->cancel || held->depth < f->cancel->depth)) f->cancel = held;
    f->shield = NULL;
}

/* ── Cancel cells (spec 027 T80) ─────────────────────────────────────────── */

void byn_cancel_cell_init(byn_cancel_cell* c) {
    *c = (byn_cancel_cell){0};
}

/* The cell's spin lock: held only to walk or change the list, never across a switch. */
static void byn_cell_lock(byn_cancel_cell* c) {
    while (byn_atomic_exchange(&c->lock, 1)) {
#ifdef _WIN32
        SwitchToThread();
#else
        sched_yield();
#endif
    }
}

static void byn_cell_unlock(byn_cancel_cell* c) {
    byn_atomic_store(&c->lock, 0);
}

byn_cancel_cell* byn_cancel_source_new(void) {
    byn_cancel_cell* c = malloc(sizeof *c);
    if (!c) byn_panic("out of memory", NULL, 0);
    byn_cancel_cell_init(c);
    c->handles = 1;
    return c;
}

byn_cancel_cell* byn_cancel_source_share(byn_cancel_cell* c) {
#if defined(_MSC_VER) && !defined(__clang__)
    InterlockedIncrement64((volatile LONG64*)&c->handles);
#else
    __atomic_add_fetch(&c->handles, 1, __ATOMIC_RELAXED);
#endif
    return c;
}

void byn_cancel_source_drop(byn_cancel_cell* c) {
    if (!c) return;
#if defined(_MSC_VER) && !defined(__clang__)
    int64_t left = InterlockedDecrement64((volatile LONG64*)&c->handles);
#else
    int64_t left = __atomic_sub_fetch(&c->handles, 1, __ATOMIC_ACQ_REL);
#endif
    if (left == 0) free(c);
}

/* Cancels the scopes on c's list that this worker owns; w is this thread's worker. byn_scope_cancel neither links nor
 * unlinks scopes, so the list holds still while it is walked. */
static void byn_cancel_cell_local(byn_cancel_cell* c, byn_worker* w) {
    byn_cell_lock(c);
    for (byn_scope* s = c->scopes; s; s = s->cell_next)
        if (s->owner->home == w) byn_scope_cancel(s);
    byn_cell_unlock(c);
}

void byn_cancel_cell_cancel(byn_cancel_cell* c) {
    if (byn_atomic_exchange(&c->canceled, 1)) return;
    byn_worker* me = byn_worker_now;
    /* The other workers owning a scope here, each posted once; a list holds one or two scopes, so a short array. */
    byn_worker* posted[8];
    int nposted = 0;
    byn_cell_lock(c);
    for (byn_scope* s = c->scopes; s; s = s->cell_next) {
        byn_worker* home = s->owner->home;
        if (!home || home == me) { /* no home: one thread, as in phase 1 */
            byn_scope_cancel(s);
            continue;
        }
        bool seen = false;
        for (int i = 0; i < nposted && !seen; i++) seen = posted[i] == home;
        if (seen) continue;
        if (c->handles <= 0) {
            byn_cell_unlock(c);
            byn_panic("a cancel cell without a handle count crossed workers", NULL, 0);
        }
        byn_msg* m = byn_msg_new(BYN_MSG_CANCEL_CELL, 0);
        m->p = byn_cancel_source_share(c);
        byn_worker_post_msg(home, m);
        if (nposted < (int)(sizeof posted / sizeof posted[0])) posted[nposted++] = home;
    }
    byn_cell_unlock(c);
}

bool byn_cancel_cell_is_canceled(const byn_cancel_cell* c) {
    return byn_atomic_load((int64_t*)&c->canceled) != 0;
}

void byn_scope_attach(byn_scope* s, byn_cancel_cell* c) {
    if (s->owner != byn_fiber_self() || s->owner->scope != s) byn_panic("cancel source attached to a scope that is not the running fiber's innermost", NULL, 0);
    if (s->cell) byn_panic("a scope attaches one cancel source", NULL, 0);
    s->cell = c;
    s->cell_prev = NULL;
    byn_cell_lock(c);
    s->cell_next = c->scopes;
    if (c->scopes) c->scopes->cell_prev = s;
    c->scopes = s;
    byn_cell_unlock(c);
    /* After the link: a cancel that set the flag before it either found s on the list or is seen here (P4). */
    if (byn_cancel_cell_is_canceled(c)) byn_scope_cancel(s);
}

/* ── Channels (spec 027 T85) ─────────────────────────────────────────────── */

/* A sender parked on a full channel, on its own stack: the item to send, the park it waits in, whether it is still on
 * the channel's list, and whether a receive or the receiver's drop has settled it. */
typedef struct byn_chan_wait {
    byn_fiber* f;
    const void* item;
    uint64_t seq;
    bool linked;
    bool sent;
    struct byn_chan_wait* prev;
    struct byn_chan_wait* next;
} byn_chan_wait;

/* Shared by workers (phase 2, P5): everything below `lock` is under it, a runtime lock never held across a switch or
 * while an item's destructor runs. A parked party is woken on its home worker (byn_sched_wake_at): directly there,
 * else by a message naming it by id; the fiber pointer is touched only under the lock, while the party is linked, so
 * parked and alive. */
struct byn_channel {
    byn_lock lock;
    unsigned char* slots; /* capacity * size bytes */
    int64_t capacity;
    int64_t size;
    int64_t head; /* the oldest item's slot */
    int64_t count;
    int64_t senders;
    bool receiver_gone;
    byn_fiber* receiver; /* parked on an empty channel, or NULL */
    uint64_t receiver_seq; /* the park it waits in */
    byn_chan_wait* first; /* parked senders, oldest first */
    byn_chan_wait* last;
};

byn_channel* byn_channel_open(int64_t capacity, int64_t item_size, const char* file, int line) {
    if (capacity < 1) byn_panic("channel capacity must be at least 1", file, line);
    if (item_size < 0) byn_panic("negative channel item size", file, line);
    int64_t size = item_size > 0 ? item_size : 1;
    if (capacity > INT64_MAX / size || (uint64_t)(capacity * size) > SIZE_MAX) byn_panic("out of memory", file, line);
    byn_channel* ch = malloc(sizeof *ch);
    unsigned char* slots = malloc((size_t)(capacity * size));
    if (!ch || !slots) byn_panic("out of memory", file, line);
    *ch = (byn_channel){.slots = slots, .capacity = capacity, .size = item_size, .senders = 1};
    byn_lock_init(&ch->lock);
    return ch;
}

/* Under ch's lock: whether the last party is gone, so the caller frees ch once it has let go of the lock. */
static bool byn_channel_unused(const byn_channel* ch) {
    return ch->senders <= 0 && ch->receiver_gone;
}

static void byn_channel_free(byn_channel* ch) {
    byn_lock_fini(&ch->lock);
    free(ch->slots);
    free(ch);
}

void byn_channel_share(byn_channel* ch) {
    byn_lock_take(&ch->lock);
    ch->senders++;
    byn_lock_give(&ch->lock);
}

static void byn_channel_unlink(byn_channel* ch, byn_chan_wait* w) {
    if (w->prev) w->prev->next = w->next;
    else ch->first = w->next;
    if (w->next) w->next->prev = w->prev;
    else ch->last = w->prev;
    w->prev = w->next = NULL;
    w->linked = false;
}

/* Under ch's lock: wakes the parked receiver, if any. */
static void byn_channel_wake_receiver(byn_channel* ch) {
    byn_fiber* r = ch->receiver;
    if (!r) return;
    ch->receiver = NULL;
    byn_sched_wake_at(r, ch->receiver_seq);
}

/* A cancel takes a parked sender or receiver off the channel, unless a receive, a send or a drop settled it first
 * (then its wake is on its way, and the fiber sees its outcome). Runs on f's home; f->chan is f's own. */
static void byn_channel_unpark(byn_fiber* f) {
    byn_channel* ch = f->chan;
    byn_chan_wait* w = f->chan_wait;
    byn_lock_take(&ch->lock);
    if (w) {
        if (w->linked) byn_channel_unlink(ch, w);
    } else if (ch->receiver == f) {
        ch->receiver = NULL;
    }
    byn_lock_give(&ch->lock);
    f->chan = NULL;
    f->chan_wait = NULL;
}

/* Parks the running fiber, linked on ch's list under its lock by the caller, which let the lock go. */
static uint32_t byn_channel_park(byn_channel* ch, byn_chan_wait* w) {
    byn_fiber* f = byn_fiber_self();
    f->chan = ch;
    f->chan_wait = w;
    uint32_t st = byn_sched_park_on(BYN_PARK_CHANNEL, w ? "send" : "receive");
    f->chan = NULL;
    f->chan_wait = NULL;
    return st;
}

uint32_t byn_channel_send(byn_channel* ch, const void* item, uint32_t closed_code) {
    if (byn_fiber_check_canceled()) return BYN_STATUS_CANCELED;
    byn_lock_take(&ch->lock);
    if (ch->receiver_gone) {
        byn_lock_give(&ch->lock);
        return closed_code;
    }
    if (ch->count < ch->capacity && !ch->first) {
        int64_t i = (ch->head + ch->count) % ch->capacity;
        if (ch->size > 0) memcpy(ch->slots + i * ch->size, item, (size_t)ch->size);
        ch->count++;
        byn_channel_wake_receiver(ch);
        byn_lock_give(&ch->lock);
        return 0;
    }
    if (!byn_sched_in_fiber()) {
        byn_lock_give(&ch->lock);
        byn_sched_check("channel send would wait outside a scheduled fiber");
    }
    byn_fiber* self = byn_fiber_self();
    byn_chan_wait w = {.f = self, .item = item, .seq = self->park_seq + 1, .linked = true, .prev = ch->last};
    if (ch->last) ch->last->next = &w;
    else ch->first = &w;
    ch->last = &w;
    byn_lock_give(&ch->lock);
    uint32_t st = byn_channel_park(ch, &w);
    byn_lock_take(&ch->lock); /* w's outcome was written under it */
    bool sent = w.sent;
    byn_lock_give(&ch->lock);
    if (sent) return 0; /* the item went in before a cancel could take it back */
    if (st) return st;
    return closed_code; /* only the receiver's drop wakes a sender without sending */
}

uint32_t byn_channel_try_send(byn_channel* ch, const void* item, uint32_t closed_code, bool* queued) {
    *queued = false;
    if (ch->receiver_gone) return closed_code;
    if (ch->count >= ch->capacity || ch->first) return 0; /* full, or parked senders are ahead of this item */
    int64_t i = (ch->head + ch->count) % ch->capacity;
    if (ch->size > 0) memcpy(ch->slots + i * ch->size, item, (size_t)ch->size);
    ch->count++;
    *queued = true;
    if (ch->receiver) {
        byn_fiber* r = ch->receiver;
        ch->receiver = NULL;
        r->chan = NULL;
        byn_sched_push(r);
    }
    return 0;
}

uint32_t byn_channel_receive(byn_channel* ch, void* item, bool* got) {
    *got = false;
    if (byn_fiber_check_canceled()) return BYN_STATUS_CANCELED;
    byn_lock_take(&ch->lock);
    while (ch->count == 0) {
        if (ch->senders == 0) {
            byn_lock_give(&ch->lock);
            return 0;
        }
        if (!byn_sched_in_fiber()) {
            byn_lock_give(&ch->lock);
            byn_sched_check("channel receive would wait outside a scheduled fiber");
        }
        if (ch->receiver) {
            byn_lock_give(&ch->lock);
            byn_panic("two fibers receive from one channel", NULL, 0);
        }
        byn_fiber* self = byn_fiber_self();
        ch->receiver = self;
        ch->receiver_seq = self->park_seq + 1;
        byn_lock_give(&ch->lock);
        uint32_t st = byn_channel_park(ch, NULL);
        if (st) return st;
        byn_lock_take(&ch->lock);
    }
    if (ch->size > 0) memcpy(item, ch->slots + ch->head * ch->size, (size_t)ch->size);
    ch->head = (ch->head + 1) % ch->capacity;
    ch->count--;
    byn_chan_wait* w = ch->first;
    if (w) { /* the first parked sender's item takes the freed slot */
        byn_channel_unlink(ch, w);
        int64_t i = (ch->head + ch->count) % ch->capacity;
        if (ch->size > 0) memcpy(ch->slots + i * ch->size, w->item, (size_t)ch->size);
        ch->count++;
        w->sent = true;
        byn_sched_wake_at(w->f, w->seq);
    }
    byn_lock_give(&ch->lock);
    *got = true;
    return 0;
}

void byn_channel_sender_drop(byn_channel* ch) {
    byn_lock_take(&ch->lock);
    if (ch->senders <= 0) {
        byn_lock_give(&ch->lock);
        byn_panic("channel sender dropped twice", NULL, 0);
    }
    if (--ch->senders == 0) byn_channel_wake_receiver(ch);
    bool unused = byn_channel_unused(ch);
    byn_lock_give(&ch->lock);
    if (unused) byn_channel_free(ch);
}

void byn_channel_receiver_drop(byn_channel* ch, void (*byn_drop_item)(void* item)) {
    byn_lock_take(&ch->lock);
    if (ch->receiver_gone) {
        byn_lock_give(&ch->lock);
        byn_panic("channel receiver dropped twice", NULL, 0);
    }
    ch->receiver_gone = true;
    ch->senders++; /* hold the channel alive: an item's destructor may drop the last sender */
    /* The buffered items leave under the lock and are dropped outside it, since a destructor may drop a sender. Later
     * sends fail at once, so nothing new arrives. */
    int64_t n = ch->count;
    unsigned char* items = NULL;
    if (n > 0 && byn_drop_item && ch->size > 0) {
        items = malloc((size_t)(n * ch->size));
        if (!items) {
            byn_lock_give(&ch->lock);
            byn_panic("out of memory", NULL, 0);
        }
        for (int64_t k = 0; k < n; k++)
            memcpy(items + k * ch->size, ch->slots + ((ch->head + k) % ch->capacity) * ch->size, (size_t)ch->size);
    }
    ch->head = (ch->head + n) % ch->capacity;
    ch->count = 0;
    while (ch->first) {
        byn_chan_wait* w = ch->first;
        byn_channel_unlink(ch, w);
        byn_sched_wake_at(w->f, w->seq);
    }
    byn_lock_give(&ch->lock);
    if (byn_drop_item)
        for (int64_t k = 0; k < n; k++) {
            unsigned char one;
            byn_drop_item(items ? items + k * ch->size : &one);
        }
    free(items);
    byn_lock_take(&ch->lock);
    ch->senders--;
    bool unused = byn_channel_unused(ch);
    byn_lock_give(&ch->lock);
    if (unused) byn_channel_free(ch);
}

int64_t byn_channel_count(const byn_channel* ch) {
    byn_channel* c = (byn_channel*)ch;
    byn_lock_take(&c->lock);
    int64_t n = c->count;
    byn_lock_give(&c->lock);
    return n;
}

/* ── Assert diff (spec 029 R11–R17) ──────────────────────────────────────── */

/* The text under a failed `assert a == b` (byn_assert_diff, bayan-rt.h). Every line starts with BYN_DIFF_INDENT,
 * PowerAssert's `Indent`, so the diff sits under the statement after `panic: ` and `bayan test` moves it left with
 * the diagram. Lines are compared with their `\n`, so a side that lacks the last one differs on that line. */
#define BYN_DIFF_INDENT "       "
#define BYN_DIFF_SHOWN 40          /* R16: diff lines printed */
#define BYN_DIFF_MAX_EDITS 1000    /* plan: past this edit distance the rest is one replaced block */
#define BYN_DIFF_CUT (128 * 1024)  /* R17: a side over this is diffed on its ends */
#define BYN_DIFF_END (64 * 1024)   /* R17: the length of each end */
#define BYN_DIFF_LABEL 60          /* R12: a longer source label is shortened */
#define BYN_DIFF_CONTEXT 3         /* unchanged lines kept around a change (D029-3) */

typedef struct byn_diff_line {
    const uint8_t* ptr;
    int64_t len; /* with the `\n`, when there is one */
    uint64_t hash;
} byn_diff_line;

typedef struct byn_diff_lines {
    byn_diff_line* at;
    int64_t n;
} byn_diff_lines;

/* An edit: '=' (a[ai] is b[bi]), '-' (a[ai] removed), '+' (b[bi] added). */
typedef struct byn_diff_op {
    char kind;
    int32_t ai, bi;
} byn_diff_op;

typedef struct byn_diff_ops {
    byn_diff_op* at;
    int64_t n, cap;
} byn_diff_ops;

/* Text from malloc, grown with realloc (a GROW writer needs a byn_alloc and keeps each outgrown block). */
typedef struct byn_diff_text {
    uint8_t* buf;
    int64_t len, cap;
} byn_diff_text;

static void byn_diff_put(byn_diff_text* t, const void* p, int64_t n) {
    if (t->len + n > t->cap) {
        int64_t cap = t->cap ? t->cap * 2 : 256;
        while (cap < t->len + n) cap *= 2;
        uint8_t* buf = (uint8_t*)realloc(t->buf, (size_t)cap);
        if (!buf) byn_panic("out of memory", NULL, 0);
        t->buf = buf;
        t->cap = cap;
    }
    if (n > 0) memcpy(t->buf + t->len, p, (size_t)n);
    t->len += n;
}

static void byn_diff_puts(byn_diff_text* t, const char* s) { byn_diff_put(t, s, (int64_t)strlen(s)); }

static void byn_diff_put_i64(byn_diff_text* t, int64_t v) {
    char d[24];
    int n = snprintf(d, sizeof d, "%lld", (long long)v);
    byn_diff_put(t, d, n);
}

static void* byn_diff_alloc(size_t n) {
    void* p = malloc(n ? n : 1);
    if (!p) byn_panic("out of memory", NULL, 0);
    return p;
}

static void byn_diff_push(byn_diff_ops* ops, char kind, int64_t ai, int64_t bi) {
    if (ops->n == ops->cap) {
        int64_t cap = ops->cap ? ops->cap * 2 : 64;
        byn_diff_op* at = (byn_diff_op*)realloc(ops->at, (size_t)cap * sizeof *at);
        if (!at) byn_panic("out of memory", NULL, 0);
        ops->at = at;
        ops->cap = cap;
    }
    ops->at[ops->n++] = (byn_diff_op){kind, (int32_t)ai, (int32_t)bi};
}

/* The bytes of `s` from `from` to `to`, each line with its `\n`, appended to `out` (sized by the caller). */
static void byn_diff_split(const uint8_t* s, int64_t from, int64_t to, byn_diff_lines* out) {
    int64_t start = from;
    for (int64_t i = from; i < to; i++) {
        if (s[i] != '\n' && i + 1 < to) continue;
        int64_t end = i + 1;
        uint64_t h = UINT64_C(14695981039346656037);
        for (int64_t k = start; k < end; k++) h = (h ^ s[k]) * UINT64_C(1099511628211);
        out->at[out->n++] = (byn_diff_line){s + start, end - start, h};
        start = end;
    }
}

static int64_t byn_diff_count(const uint8_t* s, int64_t from, int64_t to) {
    int64_t n = from < to ? 1 : 0;
    for (int64_t i = from; i < to - 1; i++) n += s[i] == '\n';
    return n;
}

/* R17: the part of side `s` that is diffed, as its lines: all of it, or its first and its last BYN_DIFF_END bytes, the
 * head cut back after its last `\n` and the tail started after its first one (at a code point when there is none). */
static byn_diff_lines byn_diff_side(byn_str s, bool* cut, int64_t* head_end, int64_t* tail_start) {
    int64_t h = s.len, t = s.len;
    *cut = s.len > BYN_DIFF_CUT;
    if (*cut) {
        h = BYN_DIFF_END;
        while (h > 0 && (s.ptr[h] & 0xC0) == 0x80) h--;
        int64_t nl = h;
        while (nl > 0 && s.ptr[nl - 1] != '\n') nl--;
        if (nl > 0) h = nl;
        t = s.len - BYN_DIFF_END;
        while (t < s.len && (s.ptr[t] & 0xC0) == 0x80) t++;
        int64_t first = t;
        while (first < s.len && s.ptr[first - 1] != '\n') first++;
        if (first < s.len) t = first;
    }
    *head_end = h;
    *tail_start = t;
    byn_diff_lines lines = {NULL, 0};
    int64_t n = byn_diff_count(s.ptr, 0, h) + (*cut ? byn_diff_count(s.ptr, t, s.len) : 0);
    lines.at = (byn_diff_line*)byn_diff_alloc((size_t)n * sizeof *lines.at);
    byn_diff_split(s.ptr, 0, h, &lines);
    if (*cut) byn_diff_split(s.ptr, t, s.len, &lines);
    return lines;
}

static bool byn_diff_same(const byn_diff_line* a, const byn_diff_line* b) {
    return a->hash == b->hash && a->len == b->len && memcmp(a->ptr, b->ptr, (size_t)a->len) == 0;
}

/* Myers' greedy diff of a[a0..a1) and b[b0..b1), at most BYN_DIFF_MAX_EDITS edits; past that, every line of the
 * region is removed and every line of the other added (one replaced block). Time O((n+m)·D), memory O(D²). */
static void byn_diff_myers(const byn_diff_lines* a, int64_t a0, int64_t a1, const byn_diff_lines* b, int64_t b0,
                           int64_t b1, byn_diff_ops* ops) {
    int64_t n = a1 - a0, m = b1 - b0, max = n + m < BYN_DIFF_MAX_EDITS ? n + m : BYN_DIFF_MAX_EDITS;
    /* v[d*d + k + d]: the furthest x on diagonal k after d edits. */
    int32_t* v = (int32_t*)byn_diff_alloc((size_t)(max + 1) * (size_t)(max + 1) * sizeof *v);
    int64_t found = -1;
    for (int64_t d = 0; d <= max && found < 0; d++) {
        int32_t* vd = v + d * d + d;
        int32_t* vp = d > 0 ? v + (d - 1) * (d - 1) + (d - 1) : NULL;
        for (int64_t k = -d; k <= d; k += 2) {
            int64_t x;
            if (d == 0) x = 0;
            else if (k == -d || (k != d && vp[k - 1] < vp[k + 1])) x = vp[k + 1];
            else x = vp[k - 1] + 1;
            int64_t y = x - k;
            while (x < n && y < m && byn_diff_same(&a->at[a0 + x], &b->at[b0 + y])) x++, y++;
            vd[k] = (int32_t)x;
            if (x >= n && y >= m) { found = d; break; }
        }
    }
    if (found < 0) {
        for (int64_t i = a0; i < a1; i++) byn_diff_push(ops, '-', i, -1);
        for (int64_t j = b0; j < b1; j++) byn_diff_push(ops, '+', -1, j);
        free(v);
        return;
    }
    /* Back from (n, m): each step is a snake after one edit; the ops come out reversed. */
    int64_t start = ops->n, x = n, y = m;
    for (int64_t d = found; d > 0; d--) {
        int32_t* vp = v + (d - 1) * (d - 1) + (d - 1);
        int64_t k = x - y;
        int64_t pk = (k == -d || (k != d && vp[k - 1] < vp[k + 1])) ? k + 1 : k - 1;
        int64_t px = vp[pk], py = px - pk;
        int64_t sx = pk == k + 1 ? px : px + 1; /* where the snake starts */
        while (x > sx) x--, y--, byn_diff_push(ops, '=', a0 + x, b0 + y);
        if (pk == k + 1) byn_diff_push(ops, '+', -1, b0 + py);
        else byn_diff_push(ops, '-', a0 + px, -1);
        x = px, y = py;
    }
    while (x > 0) x--, y--, byn_diff_push(ops, '=', a0 + x, b0 + y);
    for (int64_t i = start, j = ops->n - 1; i < j; i++, j--) {
        byn_diff_op t = ops->at[i];
        ops->at[i] = ops->at[j];
        ops->at[j] = t;
    }
    free(v);
}

/* Code point at s[*i] (advancing *i), U+FFFD for a byte that starts no valid sequence. */
static uint32_t byn_diff_rune(const uint8_t* s, int64_t len, int64_t* i) {
    uint8_t c = s[*i];
    int n = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
    if (n == 0 || *i + n > len) { (*i)++; return 0xFFFD; }
    uint32_t r = n == 1 ? c : n == 2 ? (c & 0x1Fu) : n == 3 ? (c & 0x0Fu) : (c & 0x07u);
    for (int k = 1; k < n; k++) {
        if ((s[*i + k] & 0xC0) != 0x80) { (*i)++; return 0xFFFD; }
        r = (r << 6) | (s[*i + k] & 0x3Fu);
    }
    *i += n;
    return r;
}

static bool byn_diff_in(uint32_t r, const uint32_t (*ranges)[2], size_t n) {
    for (size_t k = 0; k < n; k++)
        if (r >= ranges[k][0] && r <= ranges[k][1]) return true;
    return false;
}

/* R15: display columns of code point `r`: 0 for combining marks and format characters, 2 for East Asian wide and
 * fullwidth characters and emoji, else 1 (D029-5). */
static int byn_diff_width(uint32_t r) {
    static const uint32_t zero[][2] = {
        {0x0300, 0x036F}, {0x0483, 0x0489}, {0x0591, 0x05BD}, {0x05BF, 0x05BF}, {0x05C1, 0x05C2}, {0x05C4, 0x05C5},
        {0x05C7, 0x05C7}, {0x0610, 0x061A}, {0x061C, 0x061C}, {0x064B, 0x065F}, {0x0670, 0x0670}, {0x06D6, 0x06DC},
        {0x06DF, 0x06E4}, {0x06E7, 0x06E8}, {0x06EA, 0x06ED}, {0x0711, 0x0711}, {0x0730, 0x074A}, {0x07A6, 0x07B0},
        {0x07EB, 0x07F3}, {0x0816, 0x082D}, {0x0859, 0x085B}, {0x0898, 0x089F}, {0x08CA, 0x0903}, {0x093A, 0x093C},
        {0x0941, 0x0948}, {0x094D, 0x094D}, {0x0951, 0x0957}, {0x0E31, 0x0E31}, {0x0E34, 0x0E3A}, {0x0E47, 0x0E4E},
        {0x1AB0, 0x1AFF}, {0x1DC0, 0x1DFF}, {0x200B, 0x200F}, {0x202A, 0x202E}, {0x2060, 0x2064}, {0x2066, 0x206F},
        {0x20D0, 0x20FF}, {0xFE00, 0xFE0F}, {0xFE20, 0xFE2F}, {0xFEFF, 0xFEFF}, {0xE0100, 0xE01EF},
    };
    static const uint32_t wide[][2] = {
        {0x1100, 0x115F}, {0x231A, 0x231B}, {0x2329, 0x232A}, {0x23E9, 0x23EC}, {0x23F0, 0x23F0}, {0x23F3, 0x23F3},
        {0x25FD, 0x25FE}, {0x2614, 0x2615}, {0x2648, 0x2653}, {0x267F, 0x267F}, {0x2693, 0x2693}, {0x26A1, 0x26A1},
        {0x26AA, 0x26AB}, {0x26BD, 0x26BE}, {0x26C4, 0x26C5}, {0x26CE, 0x26CE}, {0x26D4, 0x26D4}, {0x26EA, 0x26EA},
        {0x26F2, 0x26F3}, {0x26F5, 0x26F5}, {0x26FA, 0x26FA}, {0x26FD, 0x26FD}, {0x2705, 0x2705}, {0x270A, 0x270B},
        {0x2728, 0x2728}, {0x274C, 0x274C}, {0x274E, 0x274E}, {0x2753, 0x2755}, {0x2757, 0x2757}, {0x2795, 0x2797},
        {0x27B0, 0x27B0}, {0x27BF, 0x27BF}, {0x2B1B, 0x2B1C}, {0x2B50, 0x2B50}, {0x2B55, 0x2B55}, {0x2E80, 0x303E},
        {0x3041, 0x33FF}, {0x3400, 0x4DBF}, {0x4E00, 0x9FFF}, {0xA000, 0xA4CF}, {0xA960, 0xA97F}, {0xAC00, 0xD7A3},
        {0xF900, 0xFAFF}, {0xFE10, 0xFE19}, {0xFE30, 0xFE6F}, {0xFF00, 0xFF60}, {0xFFE0, 0xFFE6}, {0x16FE0, 0x16FE4},
        {0x17000, 0x18CFF}, {0x1B000, 0x1B2FF}, {0x1F004, 0x1F004}, {0x1F0CF, 0x1F0CF}, {0x1F18E, 0x1F18E},
        {0x1F191, 0x1F19A}, {0x1F200, 0x1F251}, {0x1F300, 0x1F64F}, {0x1F680, 0x1F6FF}, {0x1F7E0, 0x1F7EB},
        {0x1F90C, 0x1F9FF}, {0x1FA70, 0x1FAFF}, {0x20000, 0x2FFFD}, {0x30000, 0x3FFFD},
    };
    if (byn_diff_in(r, zero, sizeof zero / sizeof *zero)) return 0;
    if (byn_diff_in(r, wide, sizeof wide / sizeof *wide)) return 2;
    return 1;
}

/* R15: whether `r` is a right-to-left letter (Hebrew, Arabic, Syriac, Thaana, N'Ko and the scripts and presentation
 * forms after them, and the right-to-left supplementary blocks). */
static bool byn_diff_rtl(uint32_t r) {
    static const uint32_t rtl[][2] = {
        {0x0590, 0x08FF}, {0xFB1D, 0xFDFF}, {0xFE70, 0xFEFF}, {0x10800, 0x10FFF}, {0x1E800, 0x1EFFF},
    };
    return byn_diff_in(r, rtl, sizeof rtl / sizeof *rtl) && byn_diff_width(r) != 0 && r != 0xFEFF;
}

/* R14: line `l` as printed: its `\n` dropped; `\` as `\\` (with `backslash`: a string side; a struct's lines come
 * from the debug view, which has escaped it already), `\r` as `\r`, a tab as `\t`, another control character as
 * `\u{X}` (the escapes of a log line, byn_log), and each trailing space as `\u{20}`. */
static void byn_diff_escaped(byn_diff_text* w, const byn_diff_line* l, bool backslash) {
    int64_t len = l->len;
    if (len > 0 && l->ptr[len - 1] == '\n') len--;
    int64_t trail = len;
    while (trail > 0 && l->ptr[trail - 1] == ' ') trail--;
    for (int64_t i = 0; i < len; i++) {
        uint8_t b = l->ptr[i];
        if (i >= trail) byn_diff_puts(w, "\\u{20}");
        else if (b == '\\' && backslash) byn_diff_puts(w, "\\\\");
        else if (b == '\r') byn_diff_puts(w, "\\r");
        else if (b == '\t') byn_diff_puts(w, "\\t");
        else if (b == '\n') byn_diff_puts(w, "\\n");
        else if (b < 0x20 || b == 0x7F) {
            char hex[16];
            int n = snprintf(hex, sizeof hex, "\\u{%X}", b);
            byn_diff_put(w, hex, n);
        } else byn_diff_put(w, &b, 1);
    }
}

/* R12: `- left: <source>`, or bare `left` when the source is longer than BYN_DIFF_LABEL columns or spans lines. */
static void byn_diff_label(byn_diff_text* w, const char* side, byn_str label) {
    byn_diff_puts(w, side);
    int64_t cols = 0;
    bool fits = label.len > 0;
    for (int64_t i = 0; i < label.len && fits;) {
        uint32_t r = byn_diff_rune(label.ptr, label.len, &i);
        if (r == '\n' || r == '\r') fits = false;
        cols += byn_diff_width(r);
    }
    if (!fits || cols > BYN_DIFF_LABEL) return;
    byn_diff_puts(w, ": ");
    byn_diff_put(w, label.ptr, label.len);
}

/* One printed row: a line of `a` or `b` with its mark, the caret or column row (R15), or a gap of unchanged lines. */
typedef struct byn_diff_row {
    char kind; /* ' ', '-', '+', '^' (caret), '#' (column text), '.' (gap) */
    int64_t at; /* the line, or the caret's column */
} byn_diff_row;

typedef struct byn_diff_rows {
    byn_diff_row* at;
    int64_t n, cap;
} byn_diff_rows;

static void byn_diff_row_push(byn_diff_rows* rows, char kind, int64_t at) {
    if (rows->n == rows->cap) {
        int64_t cap = rows->cap ? rows->cap * 2 : 64;
        byn_diff_row* p = (byn_diff_row*)realloc(rows->at, (size_t)cap * sizeof *p);
        if (!p) byn_panic("out of memory", NULL, 0);
        rows->at = p;
        rows->cap = cap;
    }
    rows->at[rows->n++] = (byn_diff_row){kind, at};
}

/* R15: the first differing display column of the printed lines `a` and `b`, and whether either holds right-to-left
 * text. */
static int64_t byn_diff_column(const byn_diff_line* a, const byn_diff_line* b, bool backslash, bool* rtl) {
    byn_diff_text wa = {NULL, 0, 0}, wb = {NULL, 0, 0};
    byn_diff_escaped(&wa, a, backslash);
    byn_diff_escaped(&wb, b, backslash);
    int64_t same = 0;
    while (same < wa.len && same < wb.len && wa.buf[same] == wb.buf[same]) same++;
    *rtl = false;
    int64_t cols = 0;
    for (int pass = 0; pass < 2; pass++) {
        byn_diff_text* w = pass ? &wb : &wa;
        for (int64_t i = 0; i < w->len;) {
            uint32_t r = byn_diff_rune(w->buf, w->len, &i);
            if (byn_diff_rtl(r)) *rtl = true;
            /* The prefix is whole code points: count up to the code point the first difference falls in. */
            if (pass == 0 && i <= same) cols += byn_diff_width(r);
        }
    }
    free(wa.buf);
    free(wb.buf);
    return cols;
}

/* byn_assert_diff, with `backslash` false for sides printed by the debug view (a struct one field per line). */
static byn_str byn_diff_run(byn_str left, byn_str right, byn_str left_label, byn_str right_label, bool backslash) {
    bool lcut, rcut;
    int64_t lh, lt, rh, rt;
    byn_diff_lines a = byn_diff_side(left, &lcut, &lh, &lt);
    byn_diff_lines b = byn_diff_side(right, &rcut, &rh, &rt);

    /* The common head and tail are matched at once; Myers runs on what lies between. */
    byn_diff_ops ops = {NULL, 0, 0};
    int64_t p = 0;
    while (p < a.n && p < b.n && byn_diff_same(&a.at[p], &b.at[p])) p++;
    int64_t s = 0;
    while (s < a.n - p && s < b.n - p && byn_diff_same(&a.at[a.n - 1 - s], &b.at[b.n - 1 - s])) s++;
    for (int64_t i = 0; i < p; i++) byn_diff_push(&ops, '=', i, i);
    byn_diff_myers(&a, p, a.n - s, &b, p, b.n - s, &ops);
    for (int64_t i = s; i > 0; i--) byn_diff_push(&ops, '=', a.n - i, b.n - i);

    /* Rows: each run of changes with its removed and added lines paired (`-` then `+`), the rest of the longer side
     * after; BYN_DIFF_CONTEXT unchanged lines on each side of a change, one gap row for the unchanged lines between. */
    byn_diff_rows rows = {NULL, 0, 0};
    bool changed = false;
    int64_t i = 0;
    while (i < ops.n) {
        if (ops.at[i].kind == '=') {
            int64_t j = i;
            while (j < ops.n && ops.at[j].kind == '=') j++;
            bool before = i > 0, after = j < ops.n;
            int64_t head = before ? BYN_DIFF_CONTEXT : 0, tail = after ? BYN_DIFF_CONTEXT : 0;
            if (before || after) {
                if (j - i <= head + tail) head = j - i, tail = 0;
                for (int64_t k = i; k < i + head; k++) byn_diff_row_push(&rows, ' ', ops.at[k].ai);
                if (j - i > head + tail) byn_diff_row_push(&rows, '.', 0);
                for (int64_t k = j - tail; k < j; k++) byn_diff_row_push(&rows, ' ', ops.at[k].ai);
            }
            i = j;
            continue;
        }
        changed = true;
        int64_t j = i, dels = 0, adds = 0;
        while (j < ops.n && ops.at[j].kind != '=') (ops.at[j].kind == '-' ? dels++ : adds++), j++;
        int64_t* del = (int64_t*)byn_diff_alloc((size_t)(dels + adds) * sizeof *del);
        int64_t* add = del + dels;
        int64_t nd = 0, na = 0;
        for (int64_t k = i; k < j; k++) {
            if (ops.at[k].kind == '-') del[nd++] = ops.at[k].ai;
            else add[na++] = ops.at[k].bi;
        }
        for (int64_t k = 0; k < dels || k < adds; k++) {
            if (k < dels) byn_diff_row_push(&rows, '-', del[k]);
            if (k < adds) byn_diff_row_push(&rows, '+', add[k]);
        }
        free(del);
        i = j;
    }
    /* R15: two single-line sides that differ get a caret under the first differing column, or its number when either
     * line holds right-to-left text. */
    if (changed && !lcut && !rcut && a.n == 1 && b.n == 1) {
        bool rtl;
        int64_t col = byn_diff_column(&a.at[0], &b.at[0], backslash, &rtl);
        byn_diff_row_push(&rows, rtl ? '#' : '^', col);
    }

    byn_diff_text w = {NULL, 0, 0};
    if (changed || lcut || rcut) {
        byn_diff_puts(&w, BYN_DIFF_INDENT "diff (");
        byn_diff_label(&w, "- left", left_label);
        byn_diff_puts(&w, ", ");
        byn_diff_label(&w, "+ right", right_label);
        byn_diff_puts(&w, "):");
        if (lcut || rcut) {
            const char* note = changed
                ? "\n" BYN_DIFF_INDENT "… the middle of each side over 128 KiB is omitted: its first and last 64 KiB are diffed"
                : "\n" BYN_DIFF_INDENT "… the difference lies in the omitted middle: each side over 128 KiB is diffed on its first and last 64 KiB";
            byn_diff_puts(&w, note);
        }
        for (int64_t r = 0; r < rows.n && r < BYN_DIFF_SHOWN; r++) {
            byn_diff_row row = rows.at[r];
            byn_diff_puts(&w, "\n" BYN_DIFF_INDENT);
            if (row.kind == '.') byn_diff_puts(&w, "  …");
            else if (row.kind == '^') {
                for (int64_t k = 0; k < row.at + 2; k++) byn_diff_puts(&w, " ");
                byn_diff_puts(&w, "^");
            } else if (row.kind == '#') {
                byn_diff_puts(&w, "  first difference at column ");
                byn_diff_put_i64(&w, row.at + 1);
            } else {
                uint8_t mark[2] = {(uint8_t)row.kind, ' '};
                byn_diff_put(&w, mark, 2);
                byn_diff_escaped(&w, row.kind == '+' ? &b.at[row.at] : &a.at[row.at], backslash);
            }
        }
        if (rows.n > BYN_DIFF_SHOWN) {
            byn_diff_puts(&w, "\n" BYN_DIFF_INDENT "… ");
            byn_diff_put_i64(&w, rows.n - BYN_DIFF_SHOWN);
            byn_diff_puts(&w, " more lines");
        }
    }
    free(a.at);
    free(b.at);
    free(ops.at);
    free(rows.at);
    return (byn_str){w.buf, w.len};
}

byn_str byn_assert_diff(byn_str left, byn_str right, byn_str left_label, byn_str right_label) {
    return byn_diff_run(left, right, left_label, right_label, true);
}

void byn_assert_diff_free(byn_str diff) { free((void*)diff.ptr); }

/* R11: a diff is printed when either side, as the power-assert tree would print it, has more than one line or is
 * wider than 80 columns, escaped as a diff line (R14, byn_diff_escaped). The columns are counted in place, up to the
 * 81st, so the cost is bounded for a side of any length (R17). */
static bool byn_diff_wanted(byn_str side, bool backslash) {
    for (int64_t i = 0; i + 1 < side.len; i++)
        if (side.ptr[i] == '\n') return true;
    int64_t len = side.len;
    if (len > 0 && side.ptr[len - 1] == '\n') len--;
    int64_t trail = len;
    while (trail > 0 && side.ptr[trail - 1] == ' ') trail--;
    int64_t cols = 0;
    for (int64_t i = 0; i < len && cols <= 80;) {
        uint8_t b = side.ptr[i];
        if (i >= trail) cols += 6, i++;                                  /* \u{20} */
        else if (b == '\\') cols += backslash ? 2 : 1, i++;
        else if (b == '\r' || b == '\t') cols += 2, i++;
        else if (b < 0x20 || b == 0x7F) cols += b < 0x10 ? 5 : 6, i++; /* \u{X}, \u{XX} */
        else cols += byn_diff_width(byn_diff_rune(side.ptr, len, &i));
    }
    return cols > 80;
}

void byn_panic_with_diff(byn_str message, byn_str left_view, byn_str right_view, byn_str left, byn_str right,
                         byn_str left_label, byn_str right_label, const char* file, int line) {
    /* A string side is its own view (cprint diffPanic passes it twice); a struct's view and lines are debug text. */
    bool backslash = left.ptr == left_view.ptr && left.len == left_view.len;
    if (!byn_diff_wanted(left_view, backslash) && !byn_diff_wanted(right_view, backslash)) byn_panic_str(message, file, line);
    byn_str d = byn_diff_run(left, right, left_label, right_label, backslash);
    if (d.len == 0) {
        byn_assert_diff_free(d);
        byn_panic_str(message, file, line);
    }
    byn_diff_text t = {NULL, 0, 0};
    byn_diff_put(&t, message.ptr, message.len);
    byn_diff_puts(&t, "\n");
    byn_diff_put(&t, d.ptr, d.len);
    byn_assert_diff_free(d);
    byn_panic_raise_as(t.buf, (size_t)t.len, file, line, t.buf);
}

/* ── Decimal (`dec`, spec §3.1, revision 0024) ───────────────────────────── */

/* Unsigned integers of 32-bit limbs, least significant first, wide enough for a 96-bit coefficient times 10^56. */
#define BYN_DN 12
typedef struct byn_dnum {
    uint32_t w[BYN_DN];
} byn_dnum;

#define BYN_DEC_SIGN ((uint32_t)0x80000000u)

static int byn_dec_scale(byn_decimal d) { return (int)((d.flags >> 16) & 0xff); }
static bool byn_dec_negative(byn_decimal d) { return (d.flags & BYN_DEC_SIGN) != 0; }

static byn_dnum byn_dn_of(byn_decimal d) {
    byn_dnum n;
    memset(&n, 0, sizeof n);
    n.w[0] = (uint32_t)d.lo;
    n.w[1] = (uint32_t)(d.lo >> 32);
    n.w[2] = d.hi;
    return n;
}

static bool byn_dn_zero(const byn_dnum* n) {
    for (int i = 0; i < BYN_DN; i++)
        if (n->w[i] != 0) return false;
    return true;
}

/* Whether `n` fits the 96-bit coefficient. */
static bool byn_dn_fits(const byn_dnum* n) {
    for (int i = 3; i < BYN_DN; i++)
        if (n->w[i] != 0) return false;
    return true;
}

static int byn_dn_cmp(const byn_dnum* a, const byn_dnum* b) {
    for (int i = BYN_DN - 1; i >= 0; i--)
        if (a->w[i] != b->w[i]) return a->w[i] < b->w[i] ? -1 : 1;
    return 0;
}

/* n *= m; the caller keeps the product in range. */
static void byn_dn_mul_small(byn_dnum* n, uint32_t m) {
    uint64_t carry = 0;
    for (int i = 0; i < BYN_DN; i++) {
        uint64_t t = (uint64_t)n->w[i] * m + carry;
        n->w[i] = (uint32_t)t;
        carry = t >> 32;
    }
}

static void byn_dn_scale_up(byn_dnum* n, int k) {
    for (; k >= 9; k -= 9) byn_dn_mul_small(n, 1000000000u);
    static const uint32_t p[] = {1, 10, 100, 1000, 10000, 100000, 1000000, 10000000, 100000000};
    if (k > 0) byn_dn_mul_small(n, p[k]);
}

static byn_dnum byn_dn_pow10(int k) {
    byn_dnum n;
    memset(&n, 0, sizeof n);
    n.w[0] = 1;
    byn_dn_scale_up(&n, k);
    return n;
}

static void byn_dn_add(byn_dnum* a, const byn_dnum* b) {
    uint64_t carry = 0;
    for (int i = 0; i < BYN_DN; i++) {
        uint64_t t = (uint64_t)a->w[i] + b->w[i] + carry;
        a->w[i] = (uint32_t)t;
        carry = t >> 32;
    }
}

/* a -= b, a >= b. */
static void byn_dn_sub(byn_dnum* a, const byn_dnum* b) {
    int64_t borrow = 0;
    for (int i = 0; i < BYN_DN; i++) {
        int64_t t = (int64_t)a->w[i] - b->w[i] - borrow;
        borrow = t < 0;
        a->w[i] = (uint32_t)(t + (borrow ? (int64_t)1 << 32 : 0));
    }
}

static void byn_dn_add_one(byn_dnum* a) {
    for (int i = 0; i < BYN_DN; i++)
        if (++a->w[i] != 0) return;
}

static int byn_dn_bits(const byn_dnum* n) {
    for (int i = BYN_DN - 1; i >= 0; i--)
        if (n->w[i] != 0) {
            int b = 32;
            while (!(n->w[i] >> (b - 1) & 1)) b--;
            return i * 32 + b;
        }
    return 0;
}

static void byn_dn_shl1(byn_dnum* n) {
    for (int i = BYN_DN - 1; i > 0; i--) n->w[i] = n->w[i] << 1 | n->w[i - 1] >> 31;
    n->w[0] <<= 1;
}

/* q = a / b, r = a % b; b nonzero. Shift and subtract: the operands are at most a few hundred bits. */
static void byn_dn_divmod(const byn_dnum* a, const byn_dnum* b, byn_dnum* q, byn_dnum* r) {
    memset(q, 0, sizeof *q);
    memset(r, 0, sizeof *r);
    for (int i = byn_dn_bits(a) - 1; i >= 0; i--) {
        byn_dn_shl1(r);
        r->w[0] |= a->w[i / 32] >> (i % 32) & 1;
        if (byn_dn_cmp(r, b) >= 0) {
            byn_dn_sub(r, b);
            q->w[i / 32] |= (uint32_t)1 << (i % 32);
        }
    }
}

/* -1, 0 or 1: 2r against d (where the discarded fraction r/d sits against one half). */
static int byn_dn_half(const byn_dnum* r, const byn_dnum* d) {
    byn_dnum twice = *r;
    byn_dn_shl1(&twice);
    return byn_dn_cmp(&twice, d);
}

/* n / 10^k rounded: `away` ties away from zero, else to even. */
static byn_dnum byn_dn_round_div(const byn_dnum* n, int k, bool away) {
    if (k == 0) return *n;
    byn_dnum p = byn_dn_pow10(k), q, r;
    byn_dn_divmod(n, &p, &q, &r);
    int h = byn_dn_half(&r, &p);
    if (h > 0 || (h == 0 && (away || (q.w[0] & 1)))) byn_dn_add_one(&q);
    return q;
}

static byn_decimal byn_dec_make(const byn_dnum* n, int scale, bool negative) {
    byn_decimal d;
    d.lo = (uint64_t)n->w[0] | (uint64_t)n->w[1] << 32;
    d.hi = n->w[2];
    bool zero = d.lo == 0 && d.hi == 0;
    d.flags = (uint32_t)scale << 16 | (negative && !zero ? BYN_DEC_SIGN : 0);
    return d;
}

/* An exact result `n` at `scale` (any size, any scale), brought to at most 28 fractional digits and 96 bits by dropping
   the fewest fractional digits, rounded once to nearest, ties to even. False when no scale ≥ 0 fits. */
static bool byn_dec_fit(const byn_dnum* n, int scale, bool negative, byn_decimal* out) {
    int k = scale > 28 ? scale - 28 : 0;
    for (; k <= scale; k++) {
        byn_dnum q = byn_dn_round_div(n, k, false);
        if (byn_dn_fits(&q)) {
            *out = byn_dec_make(&q, scale - k, negative);
            return true;
        }
    }
    return false;
}

static byn_decimal byn_dec_fit_or_trap(const byn_dnum* n, int scale, bool negative, const char* file, int line) {
    byn_decimal r;
    if (BYN_UNLIKELY(!byn_dec_fit(n, scale, negative, &r))) bayan_trap_overflow(file, line);
    return r;
}

/* a and b at their larger scale. */
static int byn_dec_align(byn_decimal a, byn_decimal b, byn_dnum* x, byn_dnum* y) {
    int sa = byn_dec_scale(a), sb = byn_dec_scale(b);
    *x = byn_dn_of(a);
    *y = byn_dn_of(b);
    if (sa < sb) byn_dn_scale_up(x, sb - sa);
    else byn_dn_scale_up(y, sa - sb);
    return sa > sb ? sa : sb;
}

static byn_decimal byn_dec_add_signed(byn_decimal a, byn_decimal b, bool bneg, const char* file, int line) {
    byn_dnum x, y;
    int scale = byn_dec_align(a, b, &x, &y);
    bool aneg = byn_dec_negative(a);
    if (aneg == bneg) {
        byn_dn_add(&x, &y);
        return byn_dec_fit_or_trap(&x, scale, aneg, file, line);
    }
    if (byn_dn_cmp(&x, &y) >= 0) {
        byn_dn_sub(&x, &y);
        return byn_dec_fit_or_trap(&x, scale, aneg, file, line);
    }
    byn_dn_sub(&y, &x);
    return byn_dec_fit_or_trap(&y, scale, bneg, file, line);
}

byn_decimal byn_decimal_add(byn_decimal a, byn_decimal b, const char* file, int line) {
    return byn_dec_add_signed(a, b, byn_dec_negative(b), file, line);
}

byn_decimal byn_decimal_sub(byn_decimal a, byn_decimal b, const char* file, int line) {
    return byn_dec_add_signed(a, b, !byn_dec_negative(b), file, line);
}

byn_decimal byn_decimal_mul(byn_decimal a, byn_decimal b, const char* file, int line) {
    byn_dnum x = byn_dn_of(a), y = byn_dn_of(b), p;
    memset(&p, 0, sizeof p);
    for (int i = 0; i < 3; i++) {
        uint64_t carry = 0;
        for (int j = 0; j < 3; j++) {
            uint64_t t = (uint64_t)x.w[i] * y.w[j] + p.w[i + j] + carry;
            p.w[i + j] = (uint32_t)t;
            carry = t >> 32;
        }
        p.w[i + 3] = (uint32_t)carry;
    }
    return byn_dec_fit_or_trap(&p, byn_dec_scale(a) + byn_dec_scale(b), byn_dec_negative(a) != byn_dec_negative(b), file, line);
}

/* The quotient at the smallest scale (from max(sa - sb, 0) up to 28) where it is exact; else at the largest scale where
   it fits 96 bits, rounded once to nearest, ties to even (.NET `decimal` division). */
byn_decimal byn_decimal_div(byn_decimal a, byn_decimal b, const char* file, int line) {
    byn_dnum y = byn_dn_of(b);
    if (BYN_UNLIKELY(byn_dn_zero(&y))) bayan_trap_divide(file, line);
    int sa = byn_dec_scale(a), sb = byn_dec_scale(b);
    bool negative = byn_dec_negative(a) != byn_dec_negative(b);
    byn_dnum x0 = byn_dn_of(a);
    int s = sa - sb > 0 ? sa - sb : 0;
    byn_dnum q, r, last_q, last_r;
    bool have = false;
    for (; s <= 28; s++) {
        byn_dnum x = x0;
        byn_dn_scale_up(&x, s - sa + sb);
        byn_dn_divmod(&x, &y, &q, &r);
        if (!byn_dn_fits(&q)) break;
        have = true;
        last_q = q;
        last_r = r;
        if (byn_dn_zero(&r)) return byn_dec_make(&q, s, negative);
    }
    if (!have) {
        /* Too large at the quotient's own scale: drop the fewest digits below it that bring it in range. */
        int s0 = sa - sb > 0 ? sa - sb : 0;
        byn_dnum x = x0;
        byn_dn_scale_up(&x, s0 - sa + sb);
        for (int k = 1; k <= s0; k++) {
            byn_dnum d = y;
            byn_dn_scale_up(&d, k);
            byn_dn_divmod(&x, &d, &q, &r);
            int h = byn_dn_half(&r, &d);
            if (h > 0 || (h == 0 && (q.w[0] & 1))) byn_dn_add_one(&q);
            if (byn_dn_fits(&q)) return byn_dec_make(&q, s0 - k, negative);
        }
        bayan_trap_overflow(file, line);
    }
    int h = byn_dn_half(&last_r, &y);
    if (h > 0 || (h == 0 && (last_q.w[0] & 1))) byn_dn_add_one(&last_q);
    /* Rounding up to 2^96 at a scale above 0 drops one digit more. */
    return byn_dec_fit_or_trap(&last_q, s - 1, negative, file, line);
}

byn_decimal byn_decimal_rem(byn_decimal a, byn_decimal b, const char* file, int line) {
    if (BYN_UNLIKELY(b.lo == 0 && b.hi == 0)) bayan_trap_divide(file, line);
    byn_dnum x, y, q, r;
    int scale = byn_dec_align(a, b, &x, &y);
    byn_dn_divmod(&x, &y, &q, &r);
    return byn_dec_make(&r, scale, byn_dec_negative(a));
}

byn_decimal byn_decimal_neg(byn_decimal a) {
    if (a.lo == 0 && a.hi == 0) return a;
    a.flags ^= BYN_DEC_SIGN;
    return a;
}

int byn_decimal_cmp(byn_decimal a, byn_decimal b) {
    bool az = a.lo == 0 && a.hi == 0, bz = b.lo == 0 && b.hi == 0;
    bool an = !az && byn_dec_negative(a), bn = !bz && byn_dec_negative(b);
    if (an != bn) return an ? -1 : 1;
    byn_dnum x, y;
    byn_dec_align(a, b, &x, &y);
    int c = byn_dn_cmp(&x, &y);
    return an ? -c : c;
}

byn_decimal byn_decimal_from_u64(uint64_t v) {
    byn_decimal d = {0, 0, v};
    return d;
}

byn_decimal byn_decimal_from_i64(int64_t v) {
    byn_decimal d = {v < 0 ? BYN_DEC_SIGN : 0, 0, v < 0 ? 0 - (uint64_t)v : (uint64_t)v};
    return d;
}

/* The integer part's magnitude in `*mag` (false when it passes 64 bits) and whether a nonzero fraction was dropped. */
static bool byn_dec_trunc(byn_decimal d, uint64_t* mag, bool* fraction) {
    byn_dnum n = byn_dn_of(d), p = byn_dn_pow10(byn_dec_scale(d)), q, r;
    byn_dn_divmod(&n, &p, &q, &r);
    *fraction = !byn_dn_zero(&r);
    for (int i = 2; i < BYN_DN; i++)
        if (q.w[i] != 0) return false;
    *mag = (uint64_t)q.w[0] | (uint64_t)q.w[1] << 32;
    return true;
}

/* The truncated value of `d` as an integer of `bits`/`is_signed`, or false when out of range. */
static bool byn_dec_int(byn_decimal d, int32_t bits, bool is_signed, int64_t* out, bool* fraction) {
    uint64_t mag;
    if (!byn_dec_trunc(d, &mag, fraction)) return false;
    bool negative = byn_dec_negative(d) && mag != 0;
    if (is_signed) {
        uint64_t limit = UINT64_C(1) << (bits - 1);
        if (negative ? mag > limit : mag >= limit) return false;
        *out = negative ? (int64_t)(0 - mag) : (int64_t)mag;
        return true;
    }
    if (negative) return false;
    if (bits < 64 && mag >> bits != 0) return false;
    *out = (int64_t)mag;
    return true;
}

int64_t byn_decimal_to_int(byn_decimal d, int32_t bits, bool is_signed, const char* file, int line) {
    int64_t v;
    bool fraction;
    if (BYN_UNLIKELY(!byn_dec_int(d, bits, is_signed, &v, &fraction))) bayan_trap_range(file, line);
    return v;
}

bool byn_decimal_try_int(byn_decimal d, int32_t bits, bool is_signed, int64_t* out) {
    int64_t v;
    bool fraction;
    if (!byn_dec_int(d, bits, is_signed, &v, &fraction) || fraction) return false;
    *out = v;
    return true;
}

double byn_decimal_to_f64(byn_decimal d, bool single) {
    /* The exact digits through the correctly rounded parser: one rounding, to the target. */
    uint8_t buf[48];
    byn_writer w = {buf, (int64_t)sizeof buf, 0, BYN_WRITE_STRICT, NULL, 0, NULL};
    byn_w_decimal(&w, d);
    double v = 0;
    (void)byn_float_parse((byn_str){buf, w.len}, single, &v);
    return v;
}

bool byn_decimal_try_from_f64(double x, int64_t digits, byn_decimal* out, const char* file, int line) {
    if (BYN_UNLIKELY(digits < 0 || digits > 28)) bayan_trap_range(file, line);
    if (x != x || x - x != 0) return false;
    bool negative = x < 0;
    double m = negative ? -x : x;
    if (m == 0) {
        byn_dnum z;
        memset(&z, 0, sizeof z);
        *out = byn_dec_make(&z, (int)digits, false);
        return true;
    }
    /* m = f * 2^e exactly, f an integer of at most 53 bits. */
    uint64_t bits;
    memcpy(&bits, &m, sizeof bits);
    int biased = (int)(bits >> 52 & 0x7ff);
    uint64_t f = bits & ((UINT64_C(1) << 52) - 1);
    int e = biased == 0 ? -1074 : biased - 1075;
    if (biased != 0) f |= UINT64_C(1) << 52;
    if (e > 96) return false;
    byn_dnum n;
    memset(&n, 0, sizeof n);
    n.w[0] = (uint32_t)f;
    n.w[1] = (uint32_t)(f >> 32);
    byn_dn_scale_up(&n, (int)digits);
    if (e >= 0) {
        for (int i = 0; i < e; i++) byn_dn_shl1(&n);
    } else if (-e > byn_dn_bits(&n) + 1) {
        memset(&n, 0, sizeof n); /* below a half unit of the last digit */
    } else {
        byn_dnum p, q, r;
        memset(&p, 0, sizeof p);
        p.w[0] = 1;
        for (int i = 0; i < -e; i++) byn_dn_shl1(&p);
        byn_dn_divmod(&n, &p, &q, &r);
        int h = byn_dn_half(&r, &p);
        if (h > 0 || (h == 0 && (q.w[0] & 1))) byn_dn_add_one(&q);
        n = q;
    }
    if (!byn_dn_fits(&n)) return false;
    *out = byn_dec_make(&n, (int)digits, negative);
    return true;
}

byn_decimal byn_decimal_from_f64(double x, int64_t digits, const char* file, int line) {
    byn_decimal d;
    if (BYN_UNLIKELY(!byn_decimal_try_from_f64(x, digits, &d, file, line))) bayan_trap_range(file, line);
    return d;
}

byn_decimal byn_decimal_rounded(byn_decimal d, int64_t digits, const char* file, int line) {
    if (BYN_UNLIKELY(digits < 0 || digits > 28)) bayan_trap_range(file, line);
    int s = byn_dec_scale(d);
    if (s <= digits) return d;
    byn_dnum n = byn_dn_of(d);
    byn_dnum q = byn_dn_round_div(&n, s - (int)digits, true);
    return byn_dec_make(&q, (int)digits, byn_dec_negative(d));
}

/* To scale 0, toward −∞ (`up` false) or +∞. */
static byn_decimal byn_dec_whole(byn_decimal d, bool up) {
    byn_dnum n = byn_dn_of(d), p = byn_dn_pow10(byn_dec_scale(d)), q, r;
    byn_dn_divmod(&n, &p, &q, &r);
    bool negative = byn_dec_negative(d);
    /* Away from zero when the fraction is nonzero and the direction points away. */
    if (!byn_dn_zero(&r) && up != negative) byn_dn_add_one(&q);
    return byn_dec_make(&q, 0, negative);
}

byn_decimal byn_decimal_floor(byn_decimal d) { return byn_dec_whole(d, false); }

byn_decimal byn_decimal_ceiling(byn_decimal d) { return byn_dec_whole(d, true); }

bool byn_decimal_parse(byn_str s, byn_decimal* out) {
    int64_t i = 0;
    bool negative = s.len > 0 && s.ptr[0] == '-';
    if (negative) i = 1;
    byn_dnum n;
    memset(&n, 0, sizeof n);
    int64_t from = i;
    int scale = 0;
    bool point = false;
    for (; i < s.len; i++) {
        uint8_t c = s.ptr[i];
        if (c == '.' && !point && i > from) {
            point = true;
            if (i + 1 == s.len) return false;
            continue;
        }
        if (c < '0' || c > '9') return false;
        if (point && ++scale > 28) return false;
        byn_dn_mul_small(&n, 10);
        byn_dnum digit;
        memset(&digit, 0, sizeof digit);
        digit.w[0] = c - '0';
        byn_dn_add(&n, &digit);
        if (!byn_dn_fits(&n)) return false;
    }
    if (i == from) return false;
    *out = byn_dec_make(&n, scale, negative);
    return true;
}

void byn_w_decimal(byn_writer* w, byn_decimal d) {
    /* 2^96 has 29 digits; 28 fractional digits take a leading `0.`. */
    uint8_t buf[40];
    int n = (int)sizeof buf;
    byn_dnum v = byn_dn_of(d), ten, q, r;
    memset(&ten, 0, sizeof ten);
    ten.w[0] = 10;
    int scale = byn_dec_scale(d), k = 0;
    do {
        byn_dn_divmod(&v, &ten, &q, &r);
        buf[--n] = (uint8_t)('0' + r.w[0]);
        v = q;
        if (++k == scale) buf[--n] = '.';
    } while (!byn_dn_zero(&v) || k < scale);
    if (k == scale) buf[--n] = '0';
    if (byn_dec_negative(d)) buf[--n] = '-';
    byn_w_bytes(w, buf + n, (int64_t)sizeof buf - n);
}

byn_str byn_decimal_string(byn_decimal d, byn_alloc* to) {
    uint8_t buf[48];
    byn_writer w = {buf, (int64_t)sizeof buf, 0, BYN_WRITE_STRICT, NULL, 0, NULL};
    byn_w_decimal(&w, d);
    return byn_str_copy((byn_str){buf, w.len}, to);
}
