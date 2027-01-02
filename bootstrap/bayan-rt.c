/* Bayan runtime implementation. See bayan-rt.h. */
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE /* glibc declarations past -std=c11, realpath among them */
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
#include <stdio.h>
#include <stdlib.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#endif
#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#include <psapi.h>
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
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#ifdef __linux__
#ifndef __FILC__
#include <linux/fs.h>
#endif
#include <sys/ioctl.h>
#include <sys/prctl.h>
#include <sys/random.h>
#include <sys/syscall.h>
#include <sys/vfs.h>
#include <sys/xattr.h>
#ifdef FS_IOC_GETFLAGS
#define BYN_FS_IOC_GETFLAGS FS_IOC_GETFLAGS
#else
#define BYN_FS_IOC_GETFLAGS ((unsigned long)((2u << 30) | ((unsigned long)'f' << 8) | 1u | ((unsigned long)sizeof(long) << 16)))
#endif
#ifndef FS_CASEFOLD_FL
#define FS_CASEFOLD_FL 0x40000000
#endif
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
#ifdef __APPLE__
#ifndef _PC_CASE_SENSITIVE
#define _PC_CASE_SENSITIVE 11
#endif
/* In <sys/stdio.h>, hidden the same way. */
int renameatx_np(int fromfd, const char* from, int tofd, const char* to, unsigned int flags);
#ifndef RENAME_SWAP
#define RENAME_SWAP 0x00000002
#endif
#ifndef RENAME_EXCL
#define RENAME_EXCL 0x00000004
#endif
/* In <sys/clonefile.h>, hidden the same way. */
int fclonefileat(int from, int tofd, const char* to, uint32_t flags);
/* In <sys/xattr.h>, which does not compile under _POSIX_C_SOURCE, and <sys/errno.h>. */
ssize_t getxattr(const char* path, const char* name, void* value, size_t size, uint32_t position, int options);
int setxattr(const char* path, const char* name, const void* value, size_t size, uint32_t position, int options);
ssize_t listxattr(const char* path, char* names, size_t size, int options);
int removexattr(const char* path, const char* name, int options);
#ifndef ENOATTR
#define ENOATTR 93
#endif
/* In <unistd.h>, hidden the same way; <sys/attr.h>, with its types and values, does not compile under _POSIX_C_SOURCE. */
int getattrlistbulk(int dirfd, void* attrs, void* buf, size_t size, uint64_t options);
typedef struct byn_attr_set {
    uint32_t common, volume, dir, file, fork; /* attribute_set_t */
} byn_attr_set;
typedef struct byn_attr_list {
    uint16_t count, reserved; /* struct attrlist */
    byn_attr_set want;
} byn_attr_list;
#define BYN_ATTR_NAME 0x00000001u
#define BYN_ATTR_OBJTYPE 0x00000008u
#define BYN_ATTR_MODTIME 0x00000400u
#define BYN_ATTR_FLAGS 0x00040000u
#define BYN_ATTR_ERROR 0x20000000u
#define BYN_ATTR_RETURNED 0x80000000u
#define BYN_ATTR_DIR_MOUNT 0x00000004u
#define BYN_ATTR_FILE_LENGTH 0x00000200u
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
static bool byn_lock_try(byn_lock* l) { return TryAcquireSRWLockExclusive(l) != 0; }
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
static bool byn_lock_try(byn_lock* l) {
    return pthread_mutex_trylock(l) == 0;
}
static void byn_lock_init(byn_lock* l) {
    if (pthread_mutex_init(l, NULL) != 0) byn_panic("cannot create a lock", NULL, 0);
}
static void byn_lock_fini(byn_lock* l) {
    pthread_mutex_destroy(l);
}
#endif

/* ── Panics ──────────────────────────────────────────────────────────────── */

#if defined(BYN_FIBER_THREAD)
/* Per-carrier state for the thread-per-fiber backend (Plan 030, spec 027 P2W1-3): each OS worker thread (and main)
 * owns one carrier; every fiber pthread spawned on it sets byn_carrier_self to that carrier on entry and runs only
 * while holding carrier->baton, so all per-worker state behaves as _Thread_local on ASM while distinct workers still
 * run concurrently. */
struct byn_sched_state;
struct byn_worker;
struct byn_worker_set;
struct byn_loop_wait;
struct byn_loop_child;

typedef struct byn_panic_catch_frame {
    struct byn_panic_catch_frame* prev;
#ifndef __wasi__
    jmp_buf jump;
#endif
    byn_panic_handler* saved_handlers;
    byn_shield* saved_shield;
    char message[1024];
    int64_t message_len;
} byn_panic_catch_frame;

typedef struct byn_fiber_carrier {
    bool inited;
    pthread_mutex_t baton;
    /* Panics */
    bool panicking;
    char panic_text[1024];
    byn_panic_info panic_now;
    const char* panic_file;
    int panic_line;
    byn_panic_handler* panic_handlers;
    byn_panic_catch_frame* panic_catch;
    uint8_t* panic_long;
    bool aborting_here;
    /* Memory limit */
    int64_t mem_count;
    int64_t mem_step;
    bool mem_checking;
    /* Context allocator */
    byn_alloc* context;
    /* Callback thread anchor (address identifies the worker) */
    int cb_thread_anchor;
    /* Fibers */
    byn_fiber* fiber_thread;
    byn_fiber* fiber_now;
    /* Scheduler & workers */
    struct byn_sched_state* sched_outermost;
    struct byn_sched_state* sched_current;
    struct byn_worker* worker_now;
    struct byn_worker_set* worker_set_now;
    bool sched_seeded;
    uint64_t sched_rng;
    /* POSIX event loop */
    struct pollfd* loop_pfds;
    struct byn_loop_wait* loop_waits;
    int64_t loop_nfds;
    int64_t loop_fdcap;
    struct byn_loop_child* loop_children;
    int64_t loop_nchildren;
    int64_t loop_childcap;
    int64_t loop_child_waiters;
    int loop_wake[2];
    /* Io.Hosted */
    void* hosted_next;
    void (*hosted_next_wake)(void*);
    void (*hosted_next_drop)(void*);
    /* Streamed children */
    byn_child* children_live;
    /* Mutex holder token (address identifies the worker) */
    char mutex_token;
} byn_fiber_carrier;

static _Thread_local byn_fiber_carrier byn_carrier_home;
static _Thread_local byn_fiber_carrier* byn_carrier_self;
static pthread_key_t byn_carrier_key;
static pthread_once_t byn_carrier_key_once = PTHREAD_ONCE_INIT;

static void byn_fiber_thread_free(byn_fiber* f);

static void byn_carrier_destroy(void* p) {
    byn_fiber_carrier* c = p;
    if (!c || !c->inited) return;
    if (c->fiber_thread) {
        byn_fiber_thread_free(c->fiber_thread);
        c->fiber_thread = NULL;
    }
    free(c->sched_outermost);
    c->sched_outermost = NULL;
    pthread_mutex_destroy(&c->baton);
    c->inited = false;
}

static void byn_carrier_key_make(void) {
    if (pthread_key_create(&byn_carrier_key, byn_carrier_destroy) != 0) abort();
}

static byn_fiber_carrier* byn_carrier_now(void) {
    byn_fiber_carrier* c = byn_carrier_self;
    if (c) return c;
    c = &byn_carrier_home;
    if (!c->inited) {
        c->inited = true;
        c->context = &byn_general;
        c->loop_wake[0] = -1;
        c->loop_wake[1] = -1;
        if (pthread_mutex_init(&c->baton, NULL) != 0) abort();
        pthread_once(&byn_carrier_key_once, byn_carrier_key_make);
        pthread_setspecific(byn_carrier_key, c);
    }
    byn_carrier_self = c;
    return c;
}

static byn_fiber* byn_fiber_thread_ptr(void);
static struct byn_sched_state* byn_sched_outermost_ptr(void);

byn_panic_handler** byn_panic_handlers_slot(void) { return &byn_carrier_now()->panic_handlers; }
byn_alloc** byn_context_slot(void) { return &byn_carrier_now()->context; }

#define byn_panicking (byn_carrier_now()->panicking)
#define byn_panic_text (byn_carrier_now()->panic_text)
#define byn_panic_now (byn_carrier_now()->panic_now)
#define byn_panic_file (byn_carrier_now()->panic_file)
#define byn_panic_line (byn_carrier_now()->panic_line)
#define byn_panic_catch_top (byn_carrier_now()->panic_catch)
#define byn_panic_long (byn_carrier_now()->panic_long)
#define byn_aborting_here (byn_carrier_now()->aborting_here)
#define byn_mem_count (byn_carrier_now()->mem_count)
#define byn_mem_step (byn_carrier_now()->mem_step)
#define byn_mem_checking (byn_carrier_now()->mem_checking)
#define byn_cb_thread_anchor (byn_carrier_now()->cb_thread_anchor)
#define byn_fiber_thread (*byn_fiber_thread_ptr())
#define byn_fiber_now (byn_carrier_now()->fiber_now)
#define byn_sched_outermost (*byn_sched_outermost_ptr())
#define byn_sched_current (byn_carrier_now()->sched_current)
#define byn_worker_now (byn_carrier_now()->worker_now)
#define byn_worker_set_now (byn_carrier_now()->worker_set_now)
#define byn_sched_seeded (byn_carrier_now()->sched_seeded)
#define byn_sched_rng (byn_carrier_now()->sched_rng)
#define byn_loop_pfds (byn_carrier_now()->loop_pfds)
#define byn_loop_waits (byn_carrier_now()->loop_waits)
#define byn_loop_nfds (byn_carrier_now()->loop_nfds)
#define byn_loop_fdcap (byn_carrier_now()->loop_fdcap)
#define byn_loop_children (byn_carrier_now()->loop_children)
#define byn_loop_nchildren (byn_carrier_now()->loop_nchildren)
#define byn_loop_childcap (byn_carrier_now()->loop_childcap)
#define byn_loop_child_waiters (byn_carrier_now()->loop_child_waiters)
#define byn_loop_wake (byn_carrier_now()->loop_wake)
#define byn_hosted_next (byn_carrier_now()->hosted_next)
#define byn_hosted_next_wake (byn_carrier_now()->hosted_next_wake)
#define byn_hosted_next_drop (byn_carrier_now()->hosted_next_drop)
#define byn_children_live (byn_carrier_now()->children_live)
#define byn_mutex_token (byn_carrier_now()->mutex_token)
#else
/* The panic in progress: its message (copied, since it may live in the panicking frame the handlers jump over) and
 * location. A second panic while it is set comes from a handler or `Panic.handler`, and aborts at once with both. */
static _Thread_local bool byn_panicking;
static _Thread_local char byn_panic_text[1024];
static _Thread_local byn_panic_info byn_panic_now;
static _Thread_local const char* byn_panic_file;
static _Thread_local int byn_panic_line;
_Thread_local byn_panic_handler* byn_panic_handlers;
typedef struct byn_panic_catch_frame {
    struct byn_panic_catch_frame* prev;
#ifndef __wasi__
    jmp_buf jump;
#endif
    byn_panic_handler* saved_handlers;
    byn_shield* saved_shield;
    char message[1024];
    int64_t message_len;
} byn_panic_catch_frame;
static _Thread_local byn_panic_catch_frame* byn_panic_catch_top;
#endif
void (*byn_on_panic)(byn_panic_info);
void (*byn_cov_flush)(void);

/* ── Process.cleanup (§7.6) ────────────────────────────────────────────────
 * The hook `Process.cleanup = f` sets, and whether it has run: it runs at most once, on whichever path comes first (a
 * return or `fails` out of `main`, a panic, an unclaimed fatal signal), and a panic inside it aborts at once. */
void (*byn_process_cleanup)(void);
static int64_t byn_cleanup_ran;

void byn_process_cleanup_run(void) {
    void (*f)(void) = byn_process_cleanup;
    if (!f || byn_atomic_exchange(&byn_cleanup_ran, 1)) return;
    f();
}

#if defined(_WIN32)
static bool byn_win_signal_deliver(DWORD type);
static void byn_console_ctrl_install(void);
/* Every console event (CTRL_C, CTRL_BREAK, CTRL_CLOSE, CTRL_LOGOFF, CTRL_SHUTDOWN) goes to an open SignalReceiver
 * claiming it (§13.11, Q1406); otherwise it runs the cleanup, then the default handler ends the process. */
static BOOL WINAPI byn_console_ctrl(DWORD type) {
    if (byn_win_signal_deliver(type)) {
        if (type == CTRL_CLOSE_EVENT || type == CTRL_LOGOFF_EVENT || type == CTRL_SHUTDOWN_EVENT) {
            /* Returning from the handler for close/logoff/shutdown lets Windows end the process at once,
             * before the program can receive `.terminate` and exit cleanly. Wait until exit (or OS timeout). */
            Sleep(INFINITE);
        }
        return TRUE;
    }
    byn_process_cleanup_run();
    return FALSE;
}
#elif !defined(__wasi__)
static void byn_forward_install(void);
#endif

void byn_process_cleanup_set(void (*f)(void)) {
    byn_process_cleanup = f;
#if defined(_WIN32)
    byn_console_ctrl_install();
#elif !defined(__wasi__)
    byn_forward_install();
#endif
}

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

static byn_shield* byn_shield_top(void);
static void byn_shield_drop_until(byn_shield* stop);
static void byn_shield_drop_all(void);

/* The last message kept whole past byn_panic_text (byn_panic_with_diff): malloc'd, never freed (byn_panic_raise_as);
 * held here so it stays reachable. */
#ifndef BYN_FIBER_THREAD
static _Thread_local uint8_t* byn_panic_long;
#endif

static BYN_NORETURN void byn_panic_raise_as(const uint8_t* msg, size_t len, const char* file, int line, uint8_t* owned);
/* Set by the first panic of the process, on whichever worker (spec 027 P7). */
static int64_t byn_aborting;
/* Set on the thread whose panic set byn_aborting: its other fibers' panics run as before instead of waiting. */
#ifndef BYN_FIBER_THREAD
static _Thread_local bool byn_aborting_here;
#endif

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
        byn_process_cleanup_run(); /* not again when the panic came from inside it */
        byn_cov_flush_once();
        abort();
    }
    if (byn_panic_catch_top) {
        byn_panicking = true;
        byn_shield_drop_until(byn_panic_catch_top->saved_shield);
        if (len > sizeof byn_panic_text) {
            len = sizeof byn_panic_text;
            while (len > 0 && (msg[len] & 0xC0) == 0x80) len--;
        }
        memcpy(byn_panic_text, msg, len);
        if (owned) free(owned);
        byn_panic_now.message = (byn_str){(const uint8_t*)byn_panic_text, (int64_t)len};
        byn_panic_file = file;
        byn_panic_line = line;
        byn_panic_resume();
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
#ifndef __wasi__
    byn_panic_catch_frame* cf = byn_panic_catch_top;
    if (cf) {
        byn_panic_handler* h = byn_panic_handlers;
        if (h && h != cf->saved_handlers) {
            byn_panic_handlers = h->prev;
            longjmp(h->jump, 1);
        }
        int64_t n = byn_panic_now.message.len;
        if (n > (int64_t)sizeof cf->message) n = (int64_t)sizeof cf->message;
        if (n > 0) memcpy(cf->message, byn_panic_now.message.ptr, (size_t)n);
        cf->message_len = n;
        byn_shield_drop_until(cf->saved_shield);
        longjmp(cf->jump, 1);
    }
#endif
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
    byn_process_cleanup_run();
    byn_stdout_flush();
    byn_panic_print("panic: ", byn_panic_now.message.ptr, (size_t)byn_panic_now.message.len, byn_panic_file, byn_panic_line);
    fflush(stderr);
    byn_cov_flush_once();
    abort();
}

static bool byn_bytes_contains(const char* hay, int64_t hay_len, const uint8_t* needle, int64_t needle_len) {
    if (needle_len <= 0) return true;
    if (hay_len < needle_len) return false;
    for (int64_t i = 0; i <= hay_len - needle_len; i++) {
        if (memcmp(hay + i, needle, (size_t)needle_len) == 0) return true;
    }
    return false;
}

void byn_panic_catch(void (*byn_fn)(void*), void* env, bool has_expected, byn_str expected, const char* file, int line) {
#ifdef __wasi__
    (void)byn_fn;
    (void)env;
    (void)has_expected;
    (void)expected;
    byn_panic("Test.assertPanics is not supported on wasm32-wasi", file, line);
#else
    byn_panic_catch_frame frame;
    frame.prev = byn_panic_catch_top;
    frame.saved_handlers = byn_panic_handlers;
    frame.saved_shield = byn_shield_top();
    frame.message_len = 0;
    byn_panic_catch_top = &frame;
    if (setjmp(frame.jump) == 0) {
        byn_fn(env);
        byn_panic_catch_top = frame.prev;
        byn_panic("expected a panic, but none occurred", file, line);
    }
    byn_panic_catch_top = frame.prev;
    byn_panic_handlers = frame.saved_handlers;
    byn_panicking = false;
    byn_panic_now = (byn_panic_info){0};
    byn_panic_file = NULL;
    byn_panic_line = 0;
    if (has_expected && !byn_bytes_contains(frame.message, frame.message_len, expected.ptr, expected.len)) {
        char buf[1024];
        int64_t elen = expected.len > 300 ? 300 : expected.len;
        int64_t glen = frame.message_len > 500 ? 500 : frame.message_len;
        int n = snprintf(buf, sizeof buf, "expected panic containing \"%.*s\", got \"%.*s\"",
                         (int)elen, (const char*)expected.ptr, (int)glen, frame.message);
        if (n < 0) n = 0;
        if ((size_t)n >= sizeof buf) n = (int)(sizeof buf - 1);
        byn_panic_str((byn_str){(const uint8_t*)buf, (int64_t)n}, file, line);
    }
#endif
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

/* Tasks on every worker claim and release storage, so the table has one lock. It is given back before a panic, which
 * may run a handler that owns storage itself. */
static byn_lock byn_own_lock = BYN_LOCK_INIT;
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
    byn_lock_take(&byn_own_lock);
    byn_own_rec* r = byn_own_insert(storage);
    if (r->place && r->place != place) {
        char msg[512];
        int n = snprintf(msg, sizeof msg, "second owner of %s: owned since %s:%d", type, r->file, r->line);
        byn_lock_give(&byn_own_lock);
        byn_panic_raise((const uint8_t*)msg, n < 0 ? 0 : (size_t)n < sizeof msg ? (size_t)n : sizeof msg - 1, file, line);
    }
    if (!r->place) {
        r->place = place;
        r->type = type;
        r->file = file;
        r->line = line;
    }
    byn_lock_give(&byn_own_lock);
}

void byn_own_release(const void* storage) {
    if (!storage) return;
    byn_lock_take(&byn_own_lock);
    byn_own_rec* r = byn_own_find(storage);
    if (r) byn_own_remove(r);
    byn_lock_give(&byn_own_lock);
}

void byn_own_drop(const void* storage, const void* place) {
    if (!storage) return;
    byn_lock_take(&byn_own_lock);
    byn_own_rec* r = byn_own_find(storage);
    if (r && r->place == place) byn_own_remove(r);
    byn_lock_give(&byn_own_lock);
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
    if (!from) return;
    byn_lock_take(&byn_own_lock);
    byn_own_rec* r = byn_own_find(from);
    if (r) {
        byn_own_rec moved = *r;
        byn_own_remove(r);
        moved.storage = to;
        *byn_own_insert(to) = moved;
    }
    byn_lock_give(&byn_own_lock);
}

void byn_own_forget(const void* lo, const void* hi) {
    byn_lock_take(&byn_own_lock);
    for (size_t i = 0; i < byn_own_cap; i++)
        while (byn_own_table[i].storage && (const uint8_t*)byn_own_table[i].storage >= (const uint8_t*)lo
               && (const uint8_t*)byn_own_table[i].storage < (const uint8_t*)hi)
            byn_own_remove(&byn_own_table[i]);
    byn_lock_give(&byn_own_lock);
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
    bool epipe = false;
    if (byn_out_len > 0) {
        errno = 0;
        if (fwrite(byn_out_buf, 1, (size_t)byn_out_len, stdout) != (size_t)byn_out_len && errno == EPIPE) epipe = true;
    }
    byn_out_len = 0;
    errno = 0;
    if (fflush(stdout) != 0 && errno == EPIPE) epipe = true;
#if defined(BYN_FIBER_THREAD) && defined(__APPLE__)
    /* macOS sends SIGPIPE to the process, so a parked thread may take it after this one has gone on (to abort()). */
    if (epipe) raise(SIGPIPE);
#else
    (void)epipe;
#endif
}

/* C `exit()` runs atexit handlers but not byn_out_buf's flush: this one does, unless another thread holds the lock
 * (then the flush is skipped rather than risk a deadlock). Empty after main's own flush, so it writes nothing then. */
static void byn_stdout_flush_at_exit(void) {
    if (!byn_lock_try(&byn_out_lock)) return;
    byn_stdout_flush_locked();
    byn_lock_give(&byn_out_lock);
}

static void byn_out_locked(const uint8_t* p, int64_t n) {
    static bool hooked; /* under byn_out_lock */
    if (!hooked) {
        hooked = true;
        atexit(byn_stdout_flush_at_exit);
    }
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

/* The most bytes a StrBuf asks its allocator for: an i64 that keeps its value as a size_t. */
#define BYN_STRBUF_MAX ((uint64_t)SIZE_MAX < (uint64_t)INT64_MAX ? (int64_t)SIZE_MAX : INT64_MAX)

/* The capacity that a block of `cap` bytes holding `len` grows to so it takes `n` more: doubled, at least 16 and len + n,
 * never past `limit` (at least 16). -1 when len + n passes `limit`. */
static int64_t byn_strbuf_grown(int64_t cap, int64_t len, int64_t n, int64_t limit) {
    if (len > limit || n > limit - len) return -1;
    int64_t grown = cap < 16 ? 16 : cap > limit / 2 ? limit : cap * 2;
    if (grown < len + n) grown = len + n;
    return grown;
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
        case BYN_WRITE_TEMP: {
            int64_t grown = byn_strbuf_grown(w->cap, w->len, n, BYN_STRBUF_MAX);
            if (grown < 0) byn_panic("out of memory", NULL, 0);
            w->buf = (uint8_t*)w->alloc->resize(w->alloc, w->buf, w->cap, grown);
            w->cap = grown;
            break;
        }
        case BYN_WRITE_OWN:
        case BYN_WRITE_OVER:
        case BYN_WRITE_GROW: {
            /* One below the limit: the block holds the viewed mark at buf[cap]. */
            int64_t grown = byn_strbuf_grown(w->cap, w->len, n, BYN_STRBUF_MAX - 1);
            if (grown < 0) byn_panic("out of memory", NULL, 0);
            uint8_t* old = w->buf;
            uint8_t* fresh;
            if (w->mode == BYN_WRITE_OWN && !byn_strbuf_viewed(w)) {
                fresh = (uint8_t*)w->alloc->resize(w->alloc, old, old ? w->cap + 1 : 0, grown + 1);
            } else {
                /* A fresh block, not a resize: text already taken with asString() keeps pointing at the old one. The
                 * checker relies on this (Q745): append after finish() or view is allowed (runtime/tests/strbuf-grow.c). */
                fresh = (uint8_t*)w->alloc->resize(w->alloc, NULL, 0, grown + 1);
                if (w->len > 0) memcpy(fresh, old, (size_t)w->len);
            }
            fresh[grown] = 0;
#ifdef BYN_DEBUG
            /* The StrBuf's claim follows its block. Borrowed bytes belong to their owner, which keeps its claim. */
            if (w->mode != BYN_WRITE_OVER) byn_own_rekey(old, fresh);
#endif
            w->mode = BYN_WRITE_OWN;
            w->buf = fresh;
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

/* ── Float text engine: binary <-> decimal by unrounded scaling (docs/float.md F2) ─────────────────────────────────
 * A port of Go's src/internal/strconv (uscale.go, ftoa.go, atof.go, decimal.go; golang/go commit 24e8bc0b481e,
 * BSD-3-Clause, Copyright 2009-2026 The Go Authors; licence text in docs/float.md), after Russ Cox, "Floating-Point
 * Printing and Parsing Can Be Simple And Fast", https://research.swtch.com/fp. One primitive, uscale, serves shortest
 * printing, `digits:` printing and parsing; the decimal buffer serves the long cases of the last two. No libc, no
 * allocation, no float arithmetic in a conversion (only the interim `digits:` notation gate repeats the old helper's f64
 * product); every constant is integer arithmetic. f32 and f64 share the code,
 * parameterized by mantissa and exponent widths. */

/* The 128-bit product of x and y: returns the high word, stores the low one. BYN_FP_PORTABLE_MUL (the engine tests
 * build both) takes the 32-bit-halves form that targets with no 128-bit integer use. */
static inline uint64_t byn_fp_mul64(uint64_t x, uint64_t y, uint64_t* lo) {
#if defined(__SIZEOF_INT128__) && !defined(BYN_FP_PORTABLE_MUL)
    unsigned __int128 p = (unsigned __int128)x * y;
    *lo = (uint64_t)p;
    return (uint64_t)(p >> 64);
#else
    uint64_t x0 = x & 0xFFFFFFFFu, x1 = x >> 32, y0 = y & 0xFFFFFFFFu, y1 = y >> 32;
    uint64_t w0 = x0 * y0;
    uint64_t t = x1 * y0 + (w0 >> 32);
    uint64_t w1 = (t & 0xFFFFFFFFu) + x0 * y1;
    *lo = x * y;
    return x1 * y1 + (t >> 32) + (w1 >> 32);
#endif
}

/* The number of bits needed to write x: 0 for 0. */
static inline int byn_fp_len64(uint64_t x) {
#if defined(__GNUC__) || defined(__clang__)
    return x == 0 ? 0 : 64 - __builtin_clzll(x);
#else
    int n = 0;
    while (x != 0) {
        x >>= 1;
        n++;
    }
    return n;
#endif
}

/* floor(v / 2^s), for any sign of v (Go's arithmetic >> on int). */
static inline int byn_fp_floor_shift(int64_t v, int s) {
    return (int)(v >= 0 ? v >> s : -((-v + ((int64_t)1 << s) - 1) >> s));
}

/* ⌊x · log10 2⌋ (log10 2 ≈ 78913 / 2^18) and ⌊x · log2 10⌋ (log2 10 ≈ 108853 / 2^15); the tests check both against
 * exact values for every exponent the engine reaches. */
static inline int byn_fp_log10_pow2(int x) { return byn_fp_floor_shift((int64_t)x * 78913, 18); }
static inline int byn_fp_log2_pow10(int x) { return byn_fp_floor_shift((int64_t)x * 108853, 15); }
/* ⌊log10 (3/4 · 2^e)⌋, the decimal footprint of a power of two's skewed interval. */
static inline int byn_fp_skewed(int e) { return byn_fp_floor_shift((int64_t)e * 631305 - 261663, 21); }

/* An unrounded value: the integer in the high 62 bits, then a half bit, then a sticky bit (set when anything nonzero
 * lies below the half). */
typedef uint64_t byn_fp_unrounded;
static inline uint64_t byn_fp_floor(byn_fp_unrounded u) { return u >> 2; }
static inline uint64_t byn_fp_round(byn_fp_unrounded u) { return (u + 1 + ((u >> 2) & 1)) >> 2; } /* ties to even */
static inline uint64_t byn_fp_round_half_up(byn_fp_unrounded u) { return (u + 2) >> 2; }
static inline uint64_t byn_fp_ceil(byn_fp_unrounded u) { return (u + 3) >> 2; }
static inline byn_fp_unrounded byn_fp_nudge(byn_fp_unrounded u, int delta) { return u + (uint64_t)(int64_t)delta; }
static inline byn_fp_unrounded byn_fp_div(byn_fp_unrounded u, uint64_t d) {
    return u / d | (u & 1) | (uint64_t)(u % d != 0);
}
static inline byn_fp_unrounded byn_fp_rsh(byn_fp_unrounded u, int s) {
    return u >> s | (u & 1) | (uint64_t)((u & (((uint64_t)1 << s) - 1)) != 0);
}
/* The least unrounded value that rounds to x. */
static inline byn_fp_unrounded byn_fp_unmin(uint64_t x) { return (x << 2) - 2; }

/* `{x, digits: n}` rounds exact ties to even (draft revision 0030, F-R1 question 1). The one switch: false rounds them
 * away from zero, in the fast path and in the decimal buffer alike. */
static const bool byn_fp_digits_ties_even = true;

static inline uint64_t byn_fp_round_digits(byn_fp_unrounded u) {
    return byn_fp_digits_ties_even ? byn_fp_round(u) : byn_fp_round_half_up(u);
}

static const uint64_t byn_fp_pow10_u64[20] = {
    1u, 10u, 100u, 1000u, 10000u, 100000u, 1000000u, 10000000u, 100000000u, 1000000000u, 10000000000u,
    100000000000u, 1000000000000u, 10000000000000u, 100000000000000u, 1000000000000000u, 10000000000000000u,
    100000000000000000u, 1000000000000000000u, 10000000000000000000u,
};

/* BYN_POW10 begin. Generated by tools/float/gen-pow10.sh (sha256 85302ce68e15ce5d); do not edit. */
#define BYN_POW10_MIN (-348)
#define BYN_POW10_MAX 347
/* 10^p as pmHi * 2^64 - pmLo, scaled so the high bit is set; index p - BYN_POW10_MIN. */
static const uint64_t byn_pow10_tab[696][2] = {
    {0xfa8fd5a0081c0289, 0xe8cd3796329f1bac}, /* 1e-348 * 2^1284 */
    {0x9c99e58405118196, 0xf18042bddfa3714b}, /* 1e-347 * 2^1280 */
    {0xc3c05ee50655e1fb, 0xade0536d578c4d9e}, /* 1e-346 * 2^1277 */
    {0xf4b0769e47eb5a79, 0x19586848ad6f6106}, /* 1e-345 * 2^1274 */
    {0x98ee4a22ecf3188c, 0x6fd7412d6c659ca3}, /* 1e-344 * 2^1270 */
    {0xbf29dcaba82fdeaf, 0x8bcd1178c77f03cc}, /* 1e-343 * 2^1267 */
    {0xeef453d6923bd65b, 0xeec055d6f95ec4c0}, /* 1e-342 * 2^1264 */
    {0x9558b4661b6565f9, 0xb53835a65bdb3af8}, /* 1e-341 * 2^1260 */
    {0xbaaee17fa23ebf77, 0xa286430ff2d209b6}, /* 1e-340 * 2^1257 */
    {0xe95a99df8ace6f54, 0x0b27d3d3ef868c23}, /* 1e-339 * 2^1254 */
    {0x91d8a02bb6c10595, 0x86f8e46475b41796}, /* 1e-338 * 2^1250 */
    {0xb64ec836a47146fa, 0x68b71d7d93211d7b}, /* 1e-337 * 2^1247 */
    {0xe3e27a444d8d98b8, 0x02e4e4dcf7e964da}, /* 1e-336 * 2^1244 */
    {0x8e6d8c6ab0787f73, 0x01cf0f0a1af1df08}, /* 1e-335 * 2^1240 */
    {0xb208ef855c969f50, 0x4242d2cca1ae56ca}, /* 1e-334 * 2^1237 */
    {0xde8b2b66b3bc4724, 0x52d3877fca19ec7d}, /* 1e-333 * 2^1234 */
    {0x8b16fb203055ac77, 0xb3c434afde5033ce}, /* 1e-332 * 2^1230 */
    {0xaddcb9e83c6b1794, 0x20b541dbd5e440c2}, /* 1e-331 * 2^1227 */
    {0xd953e8624b85dd79, 0x28e29252cb5d50f2}, /* 1e-330 * 2^1224 */
    {0x87d4713d6f33aa6c, 0x798d9b73bf1a5297}, /* 1e-329 * 2^1220 */
    {0xa9c98d8ccb009507, 0x97f10250aee0e73d}, /* 1e-328 * 2^1217 */
    {0xd43bf0effdc0ba49, 0xfded42e4da99210d}, /* 1e-327 * 2^1214 */
    {0x84a57695fe98746e, 0xfeb449cf089fb4a8}, /* 1e-326 * 2^1210 */
    {0xa5ced43b7e3e9189, 0xbe615c42cac7a1d2}, /* 1e-325 * 2^1207 */
    {0xcf42894a5dce35eb, 0xadf9b3537d798a46}, /* 1e-324 * 2^1204 */
    {0x818995ce7aa0e1b3, 0x8cbc10142e6bf66c}, /* 1e-323 * 2^1200 */
    {0xa1ebfb4219491a20, 0xefeb14193a06f407}, /* 1e-322 * 2^1197 */
    {0xca66fa129f9b60a7, 0x2be5d91f8888b109}, /* 1e-321 * 2^1194 */
    {0xfd00b897478238d1, 0x76df4f676aaadd4b}, /* 1e-320 * 2^1191 */
    {0x9e20735e8cb16383, 0xaa4b91a0a2aaca4f}, /* 1e-319 * 2^1187 */
    {0xc5a890362fddbc63, 0x14de7608cb557ce2}, /* 1e-318 * 2^1184 */
    {0xf712b443bbd52b7c, 0x5a16138afe2adc1b}, /* 1e-317 * 2^1181 */
    {0x9a6bb0aa55653b2e, 0xb84dcc36dedac991}, /* 1e-316 * 2^1177 */
    {0xc1069cd4eabe89f9, 0x66613f4496917bf5}, /* 1e-315 * 2^1174 */
    {0xf148440a256e2c77, 0x3ff98f15bc35daf2}, /* 1e-314 * 2^1171 */
    {0x96cd2a865764dbcb, 0xc7fbf96d95a1a8d7}, /* 1e-313 * 2^1167 */
    {0xbc807527ed3e12bd, 0x39faf7c8fb0a130d}, /* 1e-312 * 2^1164 */
    {0xeba09271e88d976c, 0x0879b5bb39cc97d1}, /* 1e-311 * 2^1161 */
    {0x93445b8731587ea4, 0x854c1195041fdee2}, /* 1e-310 * 2^1157 */
    {0xb8157268fdae9e4d, 0xa69f15fa4527d69b}, /* 1e-309 * 2^1154 */
    {0xe61acf033d1a45e0, 0x9046db78d671cc42}, /* 1e-308 * 2^1151 */
    {0x8fd0c16206306bac, 0x5a2c492b86071fa9}, /* 1e-307 * 2^1147 */
    {0xb3c4f1ba87bc8697, 0x70b75b766788e793}, /* 1e-306 * 2^1144 */
    {0xe0b62e2929aba83d, 0xcce53254016b2178}, /* 1e-305 * 2^1141 */
    {0x8c71dcd9ba0b4926, 0x600f3f7480e2f4eb}, /* 1e-304 * 2^1137 */
    {0xaf8e5410288e1b70, 0xf8130f51a11bb226}, /* 1e-303 * 2^1134 */
    {0xdb71e91432b1a24b, 0x3617d32609629eaf}, /* 1e-302 * 2^1131 */
    {0x892731ac9faf056f, 0x41cee3f7c5dda32d}, /* 1e-301 * 2^1127 */
    {0xab70fe17c79ac6cb, 0x92429cf5b7550bf9}, /* 1e-300 * 2^1124 */
    {0xd64d3d9db981787e, 0xf6d34433252a4ef7}, /* 1e-299 * 2^1121 */
    {0x85f0468293f0eb4f, 0xda440a9ff73a715a}, /* 1e-298 * 2^1117 */
    {0xa76c582338ed2622, 0x50d50d47f5090db1}, /* 1e-297 * 2^1114 */
    {0xd1476e2c07286fab, 0xe50a5099f24b511e}, /* 1e-296 * 2^1111 */
    {0x82cca4db847945cb, 0xaf267260376f12b2}, /* 1e-295 * 2^1107 */
    {0xa37fce126597973d, 0x1af00ef8454ad75f}, /* 1e-294 * 2^1104 */
    {0xcc5fc196fefd7d0d, 0xe1ac12b6569d8d37}, /* 1e-293 * 2^1101 */
    {0xff77b1fcbebcdc50, 0xda171763ec44f085}, /* 1e-292 * 2^1098 */
    {0x9faacf3df73609b2, 0x884e6e9e73ab1653}, /* 1e-291 * 2^1094 */
    {0xc795830d75038c1e, 0x2a620a461095dbe8}, /* 1e-290 * 2^1091 */
    {0xf97ae3d0d2446f26, 0xb4fa8cd794bb52e2}, /* 1e-289 * 2^1088 */
    {0x9becce62836ac578, 0xb11c9806bcf513cd}, /* 1e-288 * 2^1084 */
    {0xc2e801fb244576d6, 0xdd63be086c3258c0}, /* 1e-287 * 2^1081 */
    {0xf3a20279ed56d48b, 0x94bcad8a873eeef0}, /* 1e-286 * 2^1078 */
    {0x9845418c345644d7, 0x7cf5ec7694875556}, /* 1e-285 * 2^1074 */
    {0xbe5691ef416bd60d, 0xdc33679439a92aac}, /* 1e-284 * 2^1071 */
    {0xedec366b11c6cb90, 0xd340417948137557}, /* 1e-283 * 2^1068 */
    {0x94b3a202eb1c3f3a, 0x840828ebcd0c2956}, /* 1e-282 * 2^1064 */
    {0xb9e08a83a5e34f08, 0x250a3326c04f33ac}, /* 1e-281 * 2^1061 */
    {0xe858ad248f5c22ca, 0x2e4cbff070630097}, /* 1e-280 * 2^1058 */
    {0x91376c36d99995bf, 0xdceff7f6463de05e}, /* 1e-279 * 2^1054 */
    {0xb58547448ffffb2e, 0x542bf5f3d7cd5875}, /* 1e-278 * 2^1051 */
    {0xe2e69915b3fff9fa, 0xe936f370cdc0ae93}, /* 1e-277 * 2^1048 */
    {0x8dd01fad907ffc3c, 0x51c2582680986d1c}, /* 1e-276 * 2^1044 */
    {0xb1442798f49ffb4b, 0x6632ee3020be8863}, /* 1e-275 * 2^1041 */
    {0xdd95317f31c7fa1e, 0xbfbfa9bc28ee2a7c}, /* 1e-274 * 2^1038 */
    {0x8a7d3eef7f1cfc53, 0xb7d7ca159994da8d}, /* 1e-273 * 2^1034 */
    {0xad1c8eab5ee43b67, 0x25cdbc9afffa1130}, /* 1e-272 * 2^1031 */
    {0xd863b256369d4a41, 0x6f412bc1bff8957d}, /* 1e-271 * 2^1028 */
    {0x873e4f75e2224e69, 0xa588bb5917fb5d6e}, /* 1e-270 * 2^1024 */
    {0xa90de3535aaae203, 0x8eeaea2f5dfa34c9}, /* 1e-269 * 2^1021 */
    {0xd3515c2831559a84, 0xf2a5a4bb3578c1fc}, /* 1e-268 * 2^1018 */
    {0x8412d9991ed58092, 0x17a786f5016b793d}, /* 1e-267 * 2^1014 */
    {0xa5178fff668ae0b7, 0x9d9168b241c6578d}, /* 1e-266 * 2^1011 */
    {0xce5d73ff402d98e4, 0x04f5c2ded237ed70}, /* 1e-265 * 2^1008 */
    {0x80fa687f881c7f8f, 0x831999cb4362f466}, /* 1e-264 * 2^1004 */
    {0xa139029f6a239f73, 0xe3e0003e143bb17f}, /* 1e-263 * 2^1001 */
    {0xc987434744ac874f, 0x5cd8004d994a9ddf}, /* 1e-262 * 2^998 */
    {0xfbe9141915d7a923, 0xb40e0060ff9d4557}, /* 1e-261 * 2^995 */
    {0x9d71ac8fada6c9b6, 0x9088c03c9fc24b56}, /* 1e-260 * 2^991 */
    {0xc4ce17b399107c23, 0x34aaf04bc7b2de2c}, /* 1e-259 * 2^988 */
    {0xf6019da07f549b2c, 0x81d5ac5eb99f95b7}, /* 1e-258 * 2^985 */
    {0x99c102844f94e0fc, 0xd1258bbb3403bd92}, /* 1e-257 * 2^981 */
    {0xc0314325637a193a, 0x056eeeaa0104acf7}, /* 1e-256 * 2^978 */
    {0xf03d93eebc589f89, 0x86caaa548145d835}, /* 1e-255 * 2^975 */
    {0x96267c7535b763b6, 0xb43eaa74d0cba721}, /* 1e-254 * 2^971 */
    {0xbbb01b9283253ca3, 0x614e551204fe90e9}, /* 1e-253 * 2^968 */
    {0xea9c227723ee8bcc, 0xb9a1ea56863e3523}, /* 1e-252 * 2^965 */
    {0x92a1958a76751760, 0xf405327613e6e136}, /* 1e-251 * 2^961 */
    {0xb749faed14125d37, 0x31067f1398e09984}, /* 1e-250 * 2^958 */
    {0xe51c79a85916f485, 0x7d481ed87f18bfe5}, /* 1e-249 * 2^955 */
    {0x8f31cc0937ae58d3, 0x2e4d13474f6f77ef}, /* 1e-248 * 2^951 */
    {0xb2fe3f0b8599ef08, 0x79e05819234b55ea}, /* 1e-247 * 2^948 */
    {0xdfbdcece67006aca, 0x98586e1f6c1e2b65}, /* 1e-246 * 2^945 */
    {0x8bd6a141006042be, 0x1f3744d3a392db1f}, /* 1e-245 * 2^941 */
    {0xaecc49914078536e, 0xa70516088c7791e7}, /* 1e-244 * 2^938 */
    {0xda7f5bf590966849, 0x50c65b8aaf957661}, /* 1e-243 * 2^935 */
    {0x888f99797a5e012e, 0x927bf936adbd69fc}, /* 1e-242 * 2^931 */
    {0xaab37fd7d8f58179, 0x371af784592cc47c}, /* 1e-241 * 2^928 */
    {0xd5605fcdcf32e1d7, 0x04e1b5656f77f59b}, /* 1e-240 * 2^925 */
    {0x855c3be0a17fcd27, 0xa30d115f65aaf980}, /* 1e-239 * 2^921 */
    {0xa6b34ad8c9dfc070, 0x0bd055b73f15b7e1}, /* 1e-238 * 2^918 */
    {0xd0601d8efc57b08c, 0x0ec46b250edb25d9}, /* 1e-237 * 2^915 */
    {0x823c12795db6ce58, 0x893ac2f72948f7a7}, /* 1e-236 * 2^911 */
    {0xa2cb1717b52481ee, 0xab8973b4f39b3591}, /* 1e-235 * 2^908 */
    {0xcb7ddcdda26da269, 0x566bd0a2308202f6}, /* 1e-234 * 2^905 */
    {0xfe5d54150b090b03, 0x2c06c4cabca283b3}, /* 1e-233 * 2^902 */
    {0x9efa548d26e5a6e2, 0x3b843afeb5e59250}, /* 1e-232 * 2^898 */
    {0xc6b8e9b0709f109b, 0xca6549be635ef6e4}, /* 1e-231 * 2^895 */
    {0xf867241c8cc6d4c1, 0x3cfe9c2dfc36b49d}, /* 1e-230 * 2^892 */
    {0x9b407691d7fc44f9, 0x861f219cbda230e2}, /* 1e-229 * 2^888 */
    {0xc21094364dfb5637, 0x67a6ea03ed0abd1b}, /* 1e-228 * 2^885 */
    {0xf294b943e17a2bc5, 0xc190a484e84d6c62}, /* 1e-227 * 2^882 */
    {0x979cf3ca6cec5b5b, 0x58fa66d3113063bd}, /* 1e-226 * 2^878 */
    {0xbd8430bd08277232, 0xaf390087d57c7cac}, /* 1e-225 * 2^875 */
    {0xece53cec4a314ebe, 0x5b0740a9cadb9bd7}, /* 1e-224 * 2^872 */
    {0x940f4613ae5ed137, 0x78e4886a1ec94166}, /* 1e-223 * 2^868 */
    {0xb913179899f68585, 0xd71daa84a67b91c0}, /* 1e-222 * 2^865 */
    {0xe757dd7ec07426e6, 0xcce51525d01a7630}, /* 1e-221 * 2^862 */
    {0x9096ea6f38489850, 0xc00f2d37a21089de}, /* 1e-220 * 2^858 */
    {0xb4bca50b065abe64, 0xf012f8858a94ac56}, /* 1e-219 * 2^855 */
    {0xe1ebce4dc7f16dfc, 0x2c17b6a6ed39d76b}, /* 1e-218 * 2^852 */
    {0x8d3360f09cf6e4be, 0x9b8ed228544426a3}, /* 1e-217 * 2^848 */
    {0xb080392cc4349ded, 0x427286b26955304c}, /* 1e-216 * 2^845 */
    {0xdca04777f541c568, 0x130f285f03aa7c5f}, /* 1e-215 * 2^842 */
    {0x89e42caaf9491b61, 0x0be9793b624a8dbb}, /* 1e-214 * 2^838 */
    {0xac5d37d5b79b623a, 0xcee3d78a3add312a}, /* 1e-213 * 2^835 */
    {0xd77485cb25823ac8, 0x829ccd6cc9947d74}, /* 1e-212 * 2^832 */
    {0x86a8d39ef77164bd, 0x51a20063fdfcce68}, /* 1e-211 * 2^828 */
    {0xa8530886b54dbdec, 0x260a807cfd7c0203}, /* 1e-210 * 2^825 */
    {0xd267caa862a12d67, 0x2f8d209c3cdb0284}, /* 1e-209 * 2^822 */
    {0x8380dea93da4bc61, 0xbdb83461a608e192}, /* 1e-208 * 2^818 */
    {0xa46116538d0deb79, 0xad26417a0f8b19f7}, /* 1e-207 * 2^815 */
    {0xcd795be870516657, 0x986fd1d8936de074}, /* 1e-206 * 2^812 */
    {0x806bd9714632dff7, 0xff45e3275c24ac49}, /* 1e-205 * 2^808 */
    {0xa086cfcd97bf97f4, 0x7f175bf1332dd75b}, /* 1e-204 * 2^805 */
    {0xc8a883c0fdaf7df1, 0x9edd32ed7ff94d32}, /* 1e-203 * 2^802 */
    {0xfad2a4b13d1b5d6d, 0x86947fa8dff7a07e}, /* 1e-202 * 2^799 */
    {0x9cc3a6eec6311a64, 0x341ccfc98bfac44f}, /* 1e-201 * 2^795 */
    {0xc3f490aa77bd60fd, 0x412403bbeef97563}, /* 1e-200 * 2^792 */
    {0xf4f1b4d515acb93c, 0x116d04aaeab7d2bb}, /* 1e-199 * 2^789 */
    {0x991711052d8bf3c6, 0x8ae422ead2b2e3b5}, /* 1e-198 * 2^785 */
    {0xbf5cd54678eef0b7, 0x2d9d2ba5875f9ca2}, /* 1e-197 * 2^782 */
    {0xef340a98172aace5, 0x7904768ee93783cb}, /* 1e-196 * 2^779 */
    {0x9580869f0e7aac0f, 0x2ba2ca1951c2b25f}, /* 1e-195 * 2^775 */
    {0xbae0a846d2195713, 0x768b7c9fa6335ef6}, /* 1e-194 * 2^772 */
    {0xe998d258869facd8, 0xd42e5bc78fc036b4}, /* 1e-193 * 2^769 */
    {0x91ff83775423cc07, 0x849cf95cb9d82230}, /* 1e-192 * 2^765 */
    {0xb67f6455292cbf09, 0xe5c437b3e84e2abd}, /* 1e-191 * 2^762 */
    {0xe41f3d6a7377eecb, 0xdf3545a0e261b56c}, /* 1e-190 * 2^759 */
    {0x8e938662882af53f, 0xab814b848d7d1163}, /* 1e-189 * 2^755 */
    {0xb23867fb2a35b28e, 0x16619e65b0dc55bc}, /* 1e-188 * 2^752 */
    {0xdec681f9f4c31f32, 0x9bfa05ff1d136b2b}, /* 1e-187 * 2^749 */
    {0x8b3c113c38f9f37f, 0x217c43bf722c22fb}, /* 1e-186 * 2^745 */
    {0xae0b158b4738705f, 0x69db54af4eb72bba}, /* 1e-185 * 2^742 */
    {0xd98ddaee19068c77, 0xc45229db2264f6a8}, /* 1e-184 * 2^739 */
    {0x87f8a8d4cfa417ca, 0x1ab35a28f57f1a29}, /* 1e-183 * 2^735 */
    {0xa9f6d30a038d1dbd, 0xa16030b332dee0b3}, /* 1e-182 * 2^732 */
    {0xd47487cc8470652c, 0x89b83cdfff9698e0}, /* 1e-181 * 2^729 */
    {0x84c8d4dfd2c63f3c, 0xd613260bffbe1f8c}, /* 1e-180 * 2^725 */
    {0xa5fb0a17c777cf0a, 0x0b97ef8effada76f}, /* 1e-179 * 2^722 */
    {0xcf79cc9db955c2cd, 0x8e7deb72bf99114b}, /* 1e-178 * 2^719 */
    {0x81ac1fe293d599c0, 0x390eb327b7bfaacf}, /* 1e-177 * 2^715 */
    {0xa21727db38cb0030, 0x47525ff1a5af9583}, /* 1e-176 * 2^712 */
    {0xca9cf1d206fdc03c, 0x5926f7ee0f1b7ae3}, /* 1e-175 * 2^709 */
    {0xfd442e4688bd304b, 0x6f70b5e992e2599c}, /* 1e-174 * 2^706 */
    {0x9e4a9cec15763e2f, 0x65a671b1fbcd7801}, /* 1e-173 * 2^702 */
    {0xc5dd44271ad3cdbb, 0xbf100e1e7ac0d602}, /* 1e-172 * 2^699 */
    {0xf7549530e188c129, 0x2ed411a619710b83}, /* 1e-171 * 2^696 */
    {0x9a94dd3e8cf578ba, 0x7d448b07cfe6a731}, /* 1e-170 * 2^692 */
    {0xc13a148e3032d6e8, 0x1c95adc9c3e050fe}, /* 1e-169 * 2^689 */
    {0xf18899b1bc3f8ca2, 0x23bb193c34d8653e}, /* 1e-168 * 2^686 */
    {0x96f5600f15a7b7e6, 0xd654efc5a1073f46}, /* 1e-167 * 2^682 */
    {0xbcb2b812db11a5df, 0x8bea2bb709490f18}, /* 1e-166 * 2^679 */
    {0xebdf661791d60f57, 0xeee4b6a4cb9b52de}, /* 1e-165 * 2^676 */
    {0x936b9fcebb25c996, 0x354ef226ff4113cb}, /* 1e-164 * 2^672 */
    {0xb84687c269ef3bfc, 0xc2a2aeb0bf1158bd}, /* 1e-163 * 2^669 */
    {0xe65829b3046b0afb, 0xf34b5a5ceed5aeed}, /* 1e-162 * 2^666 */
    {0x8ff71a0fe2c2e6dd, 0xb80f187a15458d54}, /* 1e-161 * 2^662 */
    {0xb3f4e093db73a094, 0xa612de989a96f0a9}, /* 1e-160 * 2^659 */
    {0xe0f218b8d25088b9, 0xcf97963ec13cacd3}, /* 1e-159 * 2^656 */
    {0x8c974f7383725574, 0xe1bebde738c5ec04}, /* 1e-158 * 2^652 */
    {0xafbd2350644eead0, 0x1a2e6d6106f76705}, /* 1e-157 * 2^649 */
    {0xdbac6c247d62a584, 0x20ba08b948b540c6}, /* 1e-156 * 2^646 */
    {0x894bc396ce5da773, 0x94744573cd71487c}, /* 1e-155 * 2^642 */
    {0xab9eb47c81f51150, 0xf99156d0c0cd9a9b}, /* 1e-154 * 2^639 */
    {0xd686619ba27255a3, 0x37f5ac84f1010142}, /* 1e-153 * 2^636 */
    {0x8613fd0145877586, 0x42f98bd316a0a0c9}, /* 1e-152 * 2^632 */
    {0xa798fc4196e952e8, 0xd3b7eec7dc48c8fb}, /* 1e-151 * 2^629 */
    {0xd17f3b51fca3a7a1, 0x08a5ea79d35afb3a}, /* 1e-150 * 2^626 */
    {0x82ef85133de648c5, 0x6567b28c2418dd04}, /* 1e-149 * 2^622 */
    {0xa3ab66580d5fdaf6, 0x3ec19f2f2d1f1445}, /* 1e-148 * 2^619 */
    {0xcc963fee10b7d1b4, 0xce7206faf866d957}, /* 1e-147 * 2^616 */
    {0xffbbcfe994e5c620, 0x020e88b9b6808fad}, /* 1e-146 * 2^613 */
    {0x9fd561f1fd0f9bd4, 0x01491574121059cc}, /* 1e-145 * 2^609 */
    {0xc7caba6e7c5382c9, 0x019b5ad11694703f}, /* 1e-144 * 2^606 */
    {0xf9bd690a1b68637c, 0xc20231855c398c4f}, /* 1e-143 * 2^603 */
    {0x9c1661a651213e2e, 0xf9415ef359a3f7b1}, /* 1e-142 * 2^599 */
    {0xc31bfa0fe5698db9, 0xb791b6b0300cf59d}, /* 1e-141 * 2^596 */
    {0xf3e2f893dec3f127, 0xa576245c3c103305}, /* 1e-140 * 2^593 */
    {0x986ddb5c6b3a76b8, 0x0769d6b9a58a1fe3}, /* 1e-139 * 2^589 */
    {0xbe89523386091466, 0x09444c680eeca7dc}, /* 1e-138 * 2^586 */
    {0xee2ba6c0678b5980, 0x8b955f8212a7d1d3}, /* 1e-137 * 2^583 */
    {0x94db483840b717f0, 0x573d5bb14ba8e323}, /* 1e-136 * 2^579 */
    {0xba121a4650e4ddec, 0x6d0cb29d9e931bec}, /* 1e-135 * 2^576 */
    {0xe896a0d7e51e1567, 0x884fdf450637e2e8}, /* 1e-134 * 2^573 */
    {0x915e2486ef32cd61, 0xf531eb8b23e2edd1}, /* 1e-133 * 2^569 */
    {0xb5b5ada8aaff80b9, 0xf27e666decdba945}, /* 1e-132 * 2^566 */
    {0xe3231912d5bf60e7, 0xef1e000968129396}, /* 1e-131 * 2^563 */
    {0x8df5efabc5979c90, 0x3572c005e10b9c3e}, /* 1e-130 * 2^559 */
    {0xb1736b96b6fd83b4, 0x42cf7007594e834d}, /* 1e-129 * 2^556 */
    {0xddd0467c64bce4a1, 0x53834c092fa22421}, /* 1e-128 * 2^553 */
    {0x8aa22c0dbef60ee5, 0x94320f85bdc55694}, /* 1e-127 * 2^549 */
    {0xad4ab7112eb3929e, 0x793e93672d36ac39}, /* 1e-126 * 2^546 */
    {0xd89d64d57a607745, 0x178e3840f8845748}, /* 1e-125 * 2^543 */
    {0x87625f056c7c4a8c, 0xeeb8e3289b52b68d}, /* 1e-124 * 2^539 */
    {0xa93af6c6c79b5d2e, 0x2a671bf2c2276430}, /* 1e-123 * 2^536 */
    {0xd389b4787982347a, 0xb500e2ef72b13d3c}, /* 1e-122 * 2^533 */
    {0x843610cb4bf160cc, 0x31208dd5a7aec645}, /* 1e-121 * 2^529 */
    {0xa54394fe1eedb8ff, 0x3d68b14b119a77d7}, /* 1e-120 * 2^526 */
    {0xce947a3da6a9273f, 0x8cc2dd9dd60115cd}, /* 1e-119 * 2^523 */
    {0x811ccc668829b888, 0xf7f9ca82a5c0ada0}, /* 1e-118 * 2^519 */
    {0xa163ff802a3426a9, 0x35f83d234f30d908}, /* 1e-117 * 2^516 */
    {0xc9bcff6034c13053, 0x03764c6c22fd0f4a}, /* 1e-116 * 2^513 */
    {0xfc2c3f3841f17c68, 0x4453df872bbc531d}, /* 1e-115 * 2^510 */
    {0x9d9ba7832936edc1, 0x2ab46bb47b55b3f2}, /* 1e-114 * 2^506 */
    {0xc5029163f384a932, 0xf56186a19a2b20ee}, /* 1e-113 * 2^503 */
    {0xf64335bcf065d37e, 0xb2b9e84a00b5e92a}, /* 1e-112 * 2^500 */
    {0x99ea0196163fa42f, 0xafb4312e4071b1ba}, /* 1e-111 * 2^496 */
    {0xc06481fb9bcf8d3a, 0x1ba13d79d08e1e29}, /* 1e-110 * 2^493 */
    {0xf07da27a82c37089, 0xa2898cd844b1a5b3}, /* 1e-109 * 2^490 */
    {0x964e858c91ba2656, 0xc595f8072aef0790}, /* 1e-108 * 2^486 */
    {0xbbe226efb628afeb, 0x76fb7608f5aac974}, /* 1e-107 * 2^483 */
    {0xeadab0aba3b2dbe6, 0xd4ba538b33157bd1}, /* 1e-106 * 2^480 */
    {0x92c8ae6b464fc970, 0xc4f47436ffed6d62}, /* 1e-105 * 2^476 */
    {0xb77ada0617e3bbcc, 0xf6319144bfe8c8bb}, /* 1e-104 * 2^473 */
    {0xe55990879ddcaabe, 0x33bdf595efe2faea}, /* 1e-103 * 2^470 */
    {0x8f57fa54c2a9eab7, 0x6056b97db5eddcd2}, /* 1e-102 * 2^466 */
    {0xb32df8e9f3546565, 0xb86c67dd23695406}, /* 1e-101 * 2^463 */
    {0xdff9772470297ebe, 0xa68781d46c43a908}, /* 1e-100 * 2^460 */
    {0x8bfbea76c619ef37, 0xa814b124c3aa49a5}, /* 1e-99 * 2^456 */
    {0xaefae51477a06b04, 0x1219dd6df494dc0e}, /* 1e-98 * 2^453 */
    {0xdab99e59958885c5, 0x16a054c971ba1312}, /* 1e-97 * 2^450 */
    {0x88b402f7fd75539c, 0xee2434fde7144beb}, /* 1e-96 * 2^446 */
    {0xaae103b5fcd2a882, 0x29ad423d60d95ee6}, /* 1e-95 * 2^443 */
    {0xd59944a37c0752a3, 0xb41892ccb90fb6a0}, /* 1e-94 * 2^440 */
    {0x857fcae62d8493a6, 0x908f5bbff3a9d224}, /* 1e-93 * 2^436 */
    {0xa6dfbd9fb8e5b88f, 0x34b332aff09446ad}, /* 1e-92 * 2^433 */
    {0xd097ad07a71f26b3, 0x81dfff5becb95858}, /* 1e-91 * 2^430 */
    {0x825ecc24c8737830, 0x712bff9973f3d737}, /* 1e-90 * 2^426 */
    {0xa2f67f2dfa90563c, 0x8d76ff7fd0f0cd05}, /* 1e-89 * 2^423 */
    {0xcbb41ef979346bcb, 0xb0d4bf5fc52d0046}, /* 1e-88 * 2^420 */
    {0xfea126b7d78186bd, 0x1d09ef37b6784057}, /* 1e-87 * 2^417 */
    {0x9f24b832e6b0f437, 0xf2263582d20b2836}, /* 1e-86 * 2^413 */
    {0xc6ede63fa05d3144, 0x6eafc2e3868df244}, /* 1e-85 * 2^410 */
    {0xf8a95fcf88747d95, 0x8a5bb39c68316ed5}, /* 1e-84 * 2^407 */
    {0x9b69dbe1b548ce7d, 0x36795041c11ee545}, /* 1e-83 * 2^403 */
    {0xc24452da229b021c, 0x0417a45231669e97}, /* 1e-82 * 2^400 */
    {0xf2d56790ab41c2a3, 0x051d8d66bdc0463c}, /* 1e-81 * 2^397 */
    {0x97c560ba6b0919a6, 0x2332786036982be5}, /* 1e-80 * 2^393 */
    {0xbdb6b8e905cb6010, 0xabff1678443e36df}, /* 1e-79 * 2^390 */
    {0xed246723473e3814, 0xd6fedc16554dc497}, /* 1e-78 * 2^387 */
    {0x9436c0760c86e30c, 0x065f498df5509ade}, /* 1e-77 * 2^383 */
    {0xb94470938fa89bcf, 0x07f71bf172a4c196}, /* 1e-76 * 2^380 */
    {0xe7958cb87392c2c3, 0x49f4e2edcf4df1fb}, /* 1e-75 * 2^377 */
    {0x90bd77f3483bb9ba, 0x4e390dd4a190b73d}, /* 1e-74 * 2^373 */
    {0xb4ecd5f01a4aa829, 0xe1c75149c9f4e50c}, /* 1e-73 * 2^370 */
    {0xe2280b6c20dd5233, 0xda39259c3c721e4f}, /* 1e-72 * 2^367 */
    {0x8d590723948a5360, 0xa863b781a5c752f1}, /* 1e-71 * 2^363 */
    {0xb0af48ec79ace838, 0xd27ca5620f3927ae}, /* 1e-70 * 2^360 */
    {0xdcdb1b2798182245, 0x071bceba9307719a}, /* 1e-69 * 2^357 */
    {0x8a08f0f8bf0f156c, 0xe47161349be4a700}, /* 1e-68 * 2^353 */
    {0xac8b2d36eed2dac6, 0x1d8db981c2ddd0c0}, /* 1e-67 * 2^350 */
    {0xd7adf884aa879178, 0xa4f127e2339544f0}, /* 1e-66 * 2^347 */
    {0x86ccbb52ea94baeb, 0x6716b8ed603d4b16}, /* 1e-65 * 2^343 */
    {0xa87fea27a539e9a6, 0xc0dc6728b84c9ddb}, /* 1e-64 * 2^340 */
    {0xd29fe4b18e88640f, 0x711380f2e65fc552}, /* 1e-63 * 2^337 */
    {0x83a3eeeef9153e8a, 0xe6ac3097cffbdb53}, /* 1e-62 * 2^333 */
    {0xa48ceaaab75a8e2c, 0xa0573cbdc3fad228}, /* 1e-61 * 2^330 */
    {0xcdb02555653131b7, 0xc86d0bed34f986b2}, /* 1e-60 * 2^327 */
    {0x808e17555f3ebf12, 0x1d442774411bf42f}, /* 1e-59 * 2^323 */
    {0xa0b19d2ab70e6ed7, 0xa49531515162f13b}, /* 1e-58 * 2^320 */
    {0xc8de047564d20a8c, 0x0dba7da5a5bbad8a}, /* 1e-57 * 2^317 */
    {0xfb158592be068d2f, 0x11291d0f0f2a98ed}, /* 1e-56 * 2^314 */
    {0x9ced737bb6c4183e, 0xaab9b229697a9f94}, /* 1e-55 * 2^310 */
    {0xc428d05aa4751e4d, 0x55681eb3c3d94779}, /* 1e-54 * 2^307 */
    {0xf53304714d9265e0, 0x2ac22660b4cf9957}, /* 1e-53 * 2^304 */
    {0x993fe2c6d07b7fac, 0x1ab957fc7101bfd6}, /* 1e-52 * 2^300 */
    {0xbf8fdb78849a5f97, 0x2167adfb8d422fcc}, /* 1e-51 * 2^297 */
    {0xef73d256a5c0f77d, 0x69c1997a7092bbbf}, /* 1e-50 * 2^294 */
    {0x95a8637627989aae, 0x2218ffec865bb557}, /* 1e-49 * 2^290 */
    {0xbb127c53b17ec15a, 0xaa9f3fe7a7f2a2ad}, /* 1e-48 * 2^287 */
    {0xe9d71b689dde71b0, 0x55470fe191ef4b59}, /* 1e-47 * 2^284 */
    {0x9226712162ab070e, 0x354c69ecfb358f17}, /* 1e-46 * 2^280 */
    {0xb6b00d69bb55c8d2, 0xc29f84683a02f2dd}, /* 1e-45 * 2^277 */
    {0xe45c10c42a2b3b06, 0x734765824883af95}, /* 1e-44 * 2^274 */
    {0x8eb98a7a9a5b04e4, 0x880c9f716d524dbd}, /* 1e-43 * 2^270 */
    {0xb267ed1940f1c61d, 0xaa0fc74dc8a6e12c}, /* 1e-42 * 2^267 */
    {0xdf01e85f912e37a4, 0x9493b9213ad09977}, /* 1e-41 * 2^264 */
    {0x8b61313bbabce2c7, 0xdcdc53b4c4c25fea}, /* 1e-40 * 2^260 */
    {0xae397d8aa96c1b78, 0x541368a1f5f2f7e5}, /* 1e-39 * 2^257 */
    {0xd9c7dced53c72256, 0x691842ca736fb5de}, /* 1e-38 * 2^254 */
    {0x881cea14545c7576, 0x81af29be8825d1ab}, /* 1e-37 * 2^250 */
    {0xaa242499697392d3, 0x221af42e2a2f4616}, /* 1e-36 * 2^247 */
    {0xd4ad2dbfc3d07788, 0x6aa1b139b4bb179b}, /* 1e-35 * 2^244 */
    {0x84ec3c97da624ab5, 0x42a50ec410f4eec1}, /* 1e-34 * 2^240 */
    {0xa6274bbdd0fadd62, 0x134e527515322a71}, /* 1e-33 * 2^237 */
    {0xcfb11ead453994bb, 0x9821e7125a7eb50d}, /* 1e-32 * 2^234 */
    {0x81ceb32c4b43fcf5, 0x7f15306b788f3128}, /* 1e-31 * 2^230 */
    {0xa2425ff75e14fc32, 0x5eda7c8656b2fd72}, /* 1e-30 * 2^227 */
    {0xcad2f7f5359a3b3f, 0xf6911ba7ec5fbccf}, /* 1e-29 * 2^224 */
    {0xfd87b5f28300ca0e, 0x74356291e777ac03}, /* 1e-28 * 2^221 */
    {0x9e74d1b791e07e49, 0x88a15d9b30aacb82}, /* 1e-27 * 2^217 */
    {0xc612062576589ddb, 0x6ac9b501fcd57e62}, /* 1e-26 * 2^214 */
    {0xf79687aed3eec552, 0xc57c22427c0addfb}, /* 1e-25 * 2^211 */
    {0x9abe14cd44753b53, 0x3b6d95698d86cabd}, /* 1e-24 * 2^207 */
    {0xc16d9a0095928a28, 0x8a48fac3f0e87d6c}, /* 1e-23 * 2^204 */
    {0xf1c90080baf72cb2, 0xacdb3974ed229cc7}, /* 1e-22 * 2^201 */
    {0x971da05074da7bef, 0x2c0903e91435a1fc}, /* 1e-21 * 2^197 */
    {0xbce5086492111aeb, 0x770b44e359430a7b}, /* 1e-20 * 2^194 */
    {0xec1e4a7db69561a6, 0xd4ce161c2f93cd1a}, /* 1e-19 * 2^191 */
    {0x9392ee8e921d5d08, 0xc500cdd19dbc6030}, /* 1e-18 * 2^187 */
    {0xb877aa3236a4b44a, 0xf6410146052b783d}, /* 1e-17 * 2^184 */
    {0xe69594bec44de15c, 0xb3d141978676564c}, /* 1e-16 * 2^181 */
    {0x901d7cf73ab0acda, 0xf062c8feb409f5ef}, /* 1e-15 * 2^177 */
    {0xb424dc35095cd810, 0xac7b7b3e610c736b}, /* 1e-14 * 2^174 */
    {0xe12e13424bb40e14, 0xd79a5a0df94f9046}, /* 1e-13 * 2^171 */
    {0x8cbccc096f5088cc, 0x06c07848bbd1ba2c}, /* 1e-12 * 2^167 */
    {0xafebff0bcb24aaff, 0x0870965aeac628b7}, /* 1e-11 * 2^164 */
    {0xdbe6fecebdedd5bf, 0x4a8cbbf1a577b2e4}, /* 1e-10 * 2^161 */
    {0x89705f4136b4a598, 0xce97f577076acfcf}, /* 1e-9 * 2^157 */
    {0xabcc77118461cefd, 0x023df2d4c94583c2}, /* 1e-8 * 2^154 */
    {0xd6bf94d5e57a42bd, 0xc2cd6f89fb96e4b3}, /* 1e-7 * 2^151 */
    {0x8637bd05af6c69b6, 0x59c065b63d3e4ef0}, /* 1e-6 * 2^147 */
    {0xa7c5ac471b478424, 0xf0307f23cc8de2ac}, /* 1e-5 * 2^144 */
    {0xd1b71758e219652c, 0x2c3c9eecbfb15b57}, /* 1e-4 * 2^141 */
    {0x83126e978d4fdf3c, 0x9ba5e353f7ced916}, /* 1e-3 * 2^137 */
    {0xa3d70a3d70a3d70b, 0xc28f5c28f5c28f5c}, /* 1e-2 * 2^134 */
    {0xcccccccccccccccd, 0x3333333333333333}, /* 1e-1 * 2^131 */
    {0x8000000000000000, 0x0000000000000000}, /* 1e0 * 2^127 */
    {0xa000000000000000, 0x0000000000000000}, /* 1e1 * 2^124 */
    {0xc800000000000000, 0x0000000000000000}, /* 1e2 * 2^121 */
    {0xfa00000000000000, 0x0000000000000000}, /* 1e3 * 2^118 */
    {0x9c40000000000000, 0x0000000000000000}, /* 1e4 * 2^114 */
    {0xc350000000000000, 0x0000000000000000}, /* 1e5 * 2^111 */
    {0xf424000000000000, 0x0000000000000000}, /* 1e6 * 2^108 */
    {0x9896800000000000, 0x0000000000000000}, /* 1e7 * 2^104 */
    {0xbebc200000000000, 0x0000000000000000}, /* 1e8 * 2^101 */
    {0xee6b280000000000, 0x0000000000000000}, /* 1e9 * 2^98 */
    {0x9502f90000000000, 0x0000000000000000}, /* 1e10 * 2^94 */
    {0xba43b74000000000, 0x0000000000000000}, /* 1e11 * 2^91 */
    {0xe8d4a51000000000, 0x0000000000000000}, /* 1e12 * 2^88 */
    {0x9184e72a00000000, 0x0000000000000000}, /* 1e13 * 2^84 */
    {0xb5e620f480000000, 0x0000000000000000}, /* 1e14 * 2^81 */
    {0xe35fa931a0000000, 0x0000000000000000}, /* 1e15 * 2^78 */
    {0x8e1bc9bf04000000, 0x0000000000000000}, /* 1e16 * 2^74 */
    {0xb1a2bc2ec5000000, 0x0000000000000000}, /* 1e17 * 2^71 */
    {0xde0b6b3a76400000, 0x0000000000000000}, /* 1e18 * 2^68 */
    {0x8ac7230489e80000, 0x0000000000000000}, /* 1e19 * 2^64 */
    {0xad78ebc5ac620000, 0x0000000000000000}, /* 1e20 * 2^61 */
    {0xd8d726b7177a8000, 0x0000000000000000}, /* 1e21 * 2^58 */
    {0x878678326eac9000, 0x0000000000000000}, /* 1e22 * 2^54 */
    {0xa968163f0a57b400, 0x0000000000000000}, /* 1e23 * 2^51 */
    {0xd3c21bcecceda100, 0x0000000000000000}, /* 1e24 * 2^48 */
    {0x84595161401484a0, 0x0000000000000000}, /* 1e25 * 2^44 */
    {0xa56fa5b99019a5c8, 0x0000000000000000}, /* 1e26 * 2^41 */
    {0xcecb8f27f4200f3a, 0x0000000000000000}, /* 1e27 * 2^38 */
    {0x813f3978f8940985, 0xc000000000000000}, /* 1e28 * 2^34 */
    {0xa18f07d736b90be6, 0xb000000000000000}, /* 1e29 * 2^31 */
    {0xc9f2c9cd04674edf, 0x5c00000000000000}, /* 1e30 * 2^28 */
    {0xfc6f7c4045812297, 0xb300000000000000}, /* 1e31 * 2^25 */
    {0x9dc5ada82b70b59e, 0x0fe0000000000000}, /* 1e32 * 2^21 */
    {0xc5371912364ce306, 0x93d8000000000000}, /* 1e33 * 2^18 */
    {0xf684df56c3e01bc7, 0x38ce000000000000}, /* 1e34 * 2^15 */
    {0x9a130b963a6c115d, 0xc380c00000000000}, /* 1e35 * 2^11 */
    {0xc097ce7bc90715b4, 0xb460f00000000000}, /* 1e36 * 2^8 */
    {0xf0bdc21abb48db21, 0xe1792c0000000000}, /* 1e37 * 2^5 */
    {0x96769950b50d88f5, 0xecebbb8000000000}, /* 1e38 * 2^1 */
    {0xbc143fa4e250eb32, 0xe826aa6000000000}, /* 1e39 * 2^-2 */
    {0xeb194f8e1ae525fe, 0xa23054f800000000}, /* 1e40 * 2^-5 */
    {0x92efd1b8d0cf37bf, 0xa55e351b00000000}, /* 1e41 * 2^-9 */
    {0xb7abc627050305ae, 0x0eb5c261c0000000}, /* 1e42 * 2^-12 */
    {0xe596b7b0c643c71a, 0x926332fa30000000}, /* 1e43 * 2^-15 */
    {0x8f7e32ce7bea5c70, 0x1b7dffdc5e000000}, /* 1e44 * 2^-19 */
    {0xb35dbf821ae4f38c, 0x225d7fd375800000}, /* 1e45 * 2^-22 */
    {0xe0352f62a19e306f, 0x2af4dfc852e00000}, /* 1e46 * 2^-25 */
    {0x8c213d9da502de46, 0xbad90bdd33cc0000}, /* 1e47 * 2^-29 */
    {0xaf298d050e4395d7, 0x698f4ed480bf0000}, /* 1e48 * 2^-32 */
    {0xdaf3f04651d47b4d, 0xc3f32289a0eec000}, /* 1e49 * 2^-35 */
    {0x88d8762bf324cd10, 0x5a77f59604953800}, /* 1e50 * 2^-39 */
    {0xab0e93b6efee0054, 0x7115f2fb85ba8600}, /* 1e51 * 2^-42 */
    {0xd5d238a4abe98069, 0x8d5b6fba67292780}, /* 1e52 * 2^-45 */
    {0x85a36366eb71f042, 0xb85925d48079b8b0}, /* 1e53 * 2^-49 */
    {0xa70c3c40a64e6c52, 0x666f6f49a09826dc}, /* 1e54 * 2^-52 */
    {0xd0cf4b50cfe20766, 0x000b4b1c08be3093}, /* 1e55 * 2^-55 */
    {0x82818f1281ed44a0, 0x40070ef18576de5b}, /* 1e56 * 2^-59 */
    {0xa321f2d7226895c8, 0x5008d2ade6d495f2}, /* 1e57 * 2^-62 */
    {0xcbea6f8ceb02bb3a, 0x640b07596089bb6f}, /* 1e58 * 2^-65 */
    {0xfee50b7025c36a09, 0xfd0dc92fb8ac2a4b}, /* 1e59 * 2^-68 */
    {0x9f4f2726179a2246, 0xfe289dbdd36b9a6f}, /* 1e60 * 2^-72 */
    {0xc722f0ef9d80aad7, 0xbdb2c52d4846810a}, /* 1e61 * 2^-75 */
    {0xf8ebad2b84e0d58c, 0x2d1f76789a58214d}, /* 1e62 * 2^-78 */
    {0x9b934c3b330c8578, 0x9c33aa0b607714d0}, /* 1e63 * 2^-82 */
    {0xc2781f49ffcfa6d6, 0xc340948e3894da04}, /* 1e64 * 2^-85 */
    {0xf316271c7fc3908b, 0x7410b9b1c6ba1085}, /* 1e65 * 2^-88 */
    {0x97edd871cfda3a57, 0x688a740f1c344a53}, /* 1e66 * 2^-92 */
    {0xbde94e8e43d0c8ed, 0xc2ad1112e3415ce8}, /* 1e67 * 2^-95 */
    {0xed63a231d4c4fb28, 0xb35855579c11b422}, /* 1e68 * 2^-98 */
    {0x945e455f24fb1cf9, 0x70173556c18b1095}, /* 1e69 * 2^-102 */
    {0xb975d6b6ee39e437, 0x4c1d02ac71edd4bb}, /* 1e70 * 2^-105 */
    {0xe7d34c64a9c85d45, 0x9f2443578e6949e9}, /* 1e71 * 2^-108 */
    {0x90e40fbeea1d3a4b, 0x4376aa16b901ce32}, /* 1e72 * 2^-112 */
    {0xb51d13aea4a488de, 0x9454549c674241be}, /* 1e73 * 2^-115 */
    {0xe264589a4dcdab15, 0x396969c38112d22e}, /* 1e74 * 2^-118 */
    {0x8d7eb76070a08aed, 0x03e1e21a30abc35d}, /* 1e75 * 2^-122 */
    {0xb0de65388cc8ada9, 0xc4da5aa0bcd6b434}, /* 1e76 * 2^-125 */
    {0xdd15fe86affad913, 0xb610f148ec0c6141}, /* 1e77 * 2^-128 */
    {0x8a2dbf142dfcc7ac, 0x91ca96cd9387bcc8}, /* 1e78 * 2^-132 */
    {0xacb92ed9397bf997, 0xb63d3c80f869abfb}, /* 1e79 * 2^-135 */
    {0xd7e77a8f87daf7fc, 0x23cc8ba1368416f9}, /* 1e80 * 2^-138 */
    {0x86f0ac99b4e8dafe, 0x965fd744c2128e5c}, /* 1e81 * 2^-142 */
    {0xa8acd7c0222311bd, 0x3bf7cd15f29731f3}, /* 1e82 * 2^-145 */
    {0xd2d80db02aabd62c, 0x0af5c05b6f3cfe6f}, /* 1e83 * 2^-148 */
    {0x83c7088e1aab65dc, 0x86d9983925861f05}, /* 1e84 * 2^-152 */
    {0xa4b8cab1a1563f53, 0xa88ffe476ee7a6c7}, /* 1e85 * 2^-155 */
    {0xcde6fd5e09abcf27, 0x12b3fdd94aa19079}, /* 1e86 * 2^-158 */
    {0x80b05e5ac60b6179, 0xabb07ea7cea4fa4b}, /* 1e87 * 2^-162 */
    {0xa0dc75f1778e39d7, 0x969c9e51c24e38de}, /* 1e88 * 2^-165 */
    {0xc913936dd571c84d, 0xfc43c5e632e1c716}, /* 1e89 * 2^-168 */
    {0xfb5878494ace3a60, 0xfb54b75fbf9a38dc}, /* 1e90 * 2^-171 */
    {0x9d174b2dcec0e47c, 0x9d14f29bd7c06389}, /* 1e91 * 2^-175 */
    {0xc45d1df942711d9b, 0xc45a2f42cdb07c6b}, /* 1e92 * 2^-178 */
    {0xf5746577930d6501, 0x3570bb13811c9b86}, /* 1e93 * 2^-181 */
    {0x9968bf6abbe85f21, 0x816674ec30b1e134}, /* 1e94 * 2^-185 */
    {0xbfc2ef456ae276e9, 0x61c012273cde5981}, /* 1e95 * 2^-188 */
    {0xefb3ab16c59b14a3, 0x3a3016b10c15efe1}, /* 1e96 * 2^-191 */
    {0x95d04aee3b80ece6, 0x445e0e2ea78db5ed}, /* 1e97 * 2^-195 */
    {0xbb445da9ca612820, 0xd57591ba51712368}, /* 1e98 * 2^-198 */
    {0xea1575143cf97227, 0x0ad2f628e5cd6c42}, /* 1e99 * 2^-201 */
    {0x924d692ca61be759, 0xa6c3d9d98fa063a9}, /* 1e100 * 2^-205 */
    {0xb6e0c377cfa2e12f, 0x9074d04ff3887c93}, /* 1e101 * 2^-208 */
    {0xe498f455c38b997b, 0xf4920463f06a9bb8}, /* 1e102 * 2^-211 */
    {0x8edf98b59a373fed, 0xb8db42be7642a153}, /* 1e103 * 2^-215 */
    {0xb2977ee300c50fe8, 0xa712136e13d349a8}, /* 1e104 * 2^-218 */
    {0xdf3d5e9bc0f653e2, 0xd0d6984998c81c12}, /* 1e105 * 2^-221 */
    {0x8b865b215899f46d, 0x42861f2dff7d118b}, /* 1e106 * 2^-225 */
    {0xae67f1e9aec07188, 0x1327a6f97f5c55ee}, /* 1e107 * 2^-228 */
    {0xda01ee641a708dea, 0x17f190b7df336b6a}, /* 1e108 * 2^-231 */
    {0x884134fe908658b3, 0xcef6fa72eb802322}, /* 1e109 * 2^-235 */
    {0xaa51823e34a7eedf, 0x42b4b90fa6602bea}, /* 1e110 * 2^-238 */
    {0xd4e5e2cdc1d1ea97, 0x9361e7538ff836e5}, /* 1e111 * 2^-241 */
    {0x850fadc09923329f, 0xfc1d309439fb224f}, /* 1e112 * 2^-245 */
    {0xa6539930bf6bff46, 0x7b247cb94879eae3}, /* 1e113 * 2^-248 */
    {0xcfe87f7cef46ff17, 0x19ed9be79a98659c}, /* 1e114 * 2^-251 */
    {0x81f14fae158c5f6f, 0xb0348170c09f3f81}, /* 1e115 * 2^-255 */
    {0xa26da3999aef774a, 0x1c41a1ccf0c70f62}, /* 1e116 * 2^-258 */
    {0xcb090c8001ab551d, 0xa3520a402cf8d33a}, /* 1e117 * 2^-261 */
    {0xfdcb4fa002162a64, 0x8c268cd038370809}, /* 1e118 * 2^-264 */
    {0x9e9f11c4014dda7f, 0xd798180223226505}, /* 1e119 * 2^-268 */
    {0xc646d63501a1511e, 0x4d7e1e02abeafe47}, /* 1e120 * 2^-271 */
    {0xf7d88bc24209a566, 0xe0dda58356e5bdd9}, /* 1e121 * 2^-274 */
    {0x9ae7575969460760, 0xcc8a8772164f96a7}, /* 1e122 * 2^-278 */
    {0xc1a12d2fc3978938, 0xffad294e9be37c51}, /* 1e123 * 2^-281 */
    {0xf209787bb47d6b85, 0x3f9873a242dc5b65}, /* 1e124 * 2^-284 */
    {0x9745eb4d50ce6333, 0x07bf484569c9b91f}, /* 1e125 * 2^-288 */
    {0xbd176620a501fc00, 0x49af1a56c43c2767}, /* 1e126 * 2^-291 */
    {0xec5d3fa8ce427b00, 0x5c1ae0ec754b3141}, /* 1e127 * 2^-294 */
    {0x93ba47c980e98ce0, 0x3990cc93c94efec8}, /* 1e128 * 2^-298 */
    {0xb8a8d9bbe123f018, 0x47f4ffb8bba2be7b}, /* 1e129 * 2^-301 */
    {0xe6d3102ad96cec1e, 0x59f23fa6ea8b6e1a}, /* 1e130 * 2^-304 */
    {0x9043ea1ac7e41393, 0x783767c8529724d0}, /* 1e131 * 2^-308 */
    {0xb454e4a179dd1878, 0xd64541ba673cee04}, /* 1e132 * 2^-311 */
    {0xe16a1dc9d8545e95, 0x0bd69229010c2985}, /* 1e133 * 2^-314 */
    {0x8ce2529e2734bb1e, 0xe7661b59a0a799f3}, /* 1e134 * 2^-318 */
    {0xb01ae745b101e9e5, 0xa13fa23008d18070}, /* 1e135 * 2^-321 */
    {0xdc21a1171d42645e, 0x898f8abc0b05e08c}, /* 1e136 * 2^-324 */
    {0x899504ae72497ebb, 0x95f9b6b586e3ac57}, /* 1e137 * 2^-328 */
    {0xabfa45da0edbde6a, 0xfb782462e89c976d}, /* 1e138 * 2^-331 */
    {0xd6f8d7509292d604, 0xba562d7ba2c3bd49}, /* 1e139 * 2^-334 */
    {0x865b86925b9bc5c3, 0xf475dc6d45ba564d}, /* 1e140 * 2^-338 */
    {0xa7f26836f282b733, 0x719353889728ebe1}, /* 1e141 * 2^-341 */
    {0xd1ef0244af236500, 0xcdf8286abcf326d9}, /* 1e142 * 2^-344 */
    {0x8335616aed761f20, 0x80bb1942b617f847}, /* 1e143 * 2^-348 */
    {0xa402b9c5a8d3a6e8, 0xa0e9df93639df659}, /* 1e144 * 2^-351 */
    {0xcd036837130890a2, 0xc92457783c8573f0}, /* 1e145 * 2^-354 */
    {0x802221226be55a65, 0x3db6b6ab25d36876}, /* 1e146 * 2^-358 */
    {0xa02aa96b06deb0fe, 0x0d246455ef484293}, /* 1e147 * 2^-361 */
    {0xc83553c5c8965d3e, 0x906d7d6b6b1a5338}, /* 1e148 * 2^-364 */
    {0xfa42a8b73abbf48d, 0x3488dcc645e0e806}, /* 1e149 * 2^-367 */
    {0x9c69a97284b578d8, 0x00d589fbebac9104}, /* 1e150 * 2^-371 */
    {0xc38413cf25e2d70e, 0x010aec7ae697b545}, /* 1e151 * 2^-374 */
    {0xf46518c2ef5b8cd2, 0x814da799a03da296}, /* 1e152 * 2^-377 */
    {0x98bf2f79d5993803, 0x10d088c00426859e}, /* 1e153 * 2^-381 */
    {0xbeeefb584aff8604, 0x5504aaf005302705}, /* 1e154 * 2^-384 */
    {0xeeaaba2e5dbf6785, 0x6a45d5ac067c30c7}, /* 1e155 * 2^-387 */
    {0x952ab45cfa97a0b3, 0x226ba58b840d9e7c}, /* 1e156 * 2^-391 */
    {0xba756174393d88e0, 0x6b068eee6511061b}, /* 1e157 * 2^-394 */
    {0xe912b9d1478ceb18, 0x85c832a9fe5547a2}, /* 1e158 * 2^-397 */
    {0x91abb422ccb812ef, 0x539d1faa3ef54cc5}, /* 1e159 * 2^-401 */
    {0xb616a12b7fe617ab, 0xa8846794ceb29ff6}, /* 1e160 * 2^-404 */
    {0xe39c49765fdf9d95, 0x12a5817a025f47f4}, /* 1e161 * 2^-407 */
    {0x8e41ade9fbebc27e, 0xeba770ec417b8cf8}, /* 1e162 * 2^-411 */
    {0xb1d219647ae6b31d, 0xa6914d2751da7037}, /* 1e163 * 2^-414 */
    {0xde469fbd99a05fe4, 0x9035a07126510c44}, /* 1e164 * 2^-417 */
    {0x8aec23d680043bef, 0xda218446b7f2a7ab}, /* 1e165 * 2^-421 */
    {0xada72ccc20054aea, 0x50a9e55865ef5195}, /* 1e166 * 2^-424 */
    {0xd910f7ff28069da5, 0xe4d45eae7f6b25fb}, /* 1e167 * 2^-427 */
    {0x87aa9aff79042287, 0x6f04bb2d0fa2f7bd}, /* 1e168 * 2^-431 */
    {0xa99541bf57452b29, 0xcac5e9f8538bb5ac}, /* 1e169 * 2^-434 */
    {0xd3fa922f2d1675f3, 0xbd776476686ea317}, /* 1e170 * 2^-437 */
    {0x847c9b5d7c2e09b8, 0x966a9eca014525ee}, /* 1e171 * 2^-441 */
    {0xa59bc234db398c26, 0xbc05467c81966f6a}, /* 1e172 * 2^-444 */
    {0xcf02b2c21207ef2f, 0x6b06981ba1fc0b44}, /* 1e173 * 2^-447 */
    {0x8161afb94b44f57e, 0xe2e41f11453d870a}, /* 1e174 * 2^-451 */
    {0xa1ba1ba79e1632dd, 0x9b9d26d5968ce8cd}, /* 1e175 * 2^-454 */
    {0xca28a291859bbf94, 0x8284708afc302301}, /* 1e176 * 2^-457 */
    {0xfcb2cb35e702af79, 0xa3258cadbb3c2bc1}, /* 1e177 * 2^-460 */
    {0x9defbf01b061adac, 0xc5f777ec95059b58}, /* 1e178 * 2^-464 */
    {0xc56baec21c7a1917, 0xf77555e7ba47022f}, /* 1e179 * 2^-467 */
    {0xf6c69a72a3989f5c, 0x7552ab61a8d8c2ba}, /* 1e180 * 2^-470 */
    {0x9a3c2087a63f639a, 0xc953ab1d098779b4}, /* 1e181 * 2^-474 */
    {0xc0cb28a98fcf3c80, 0x7ba895e44be95822}, /* 1e182 * 2^-477 */
    {0xf0fdf2d3f3c30ba0, 0x9a92bb5d5ee3ae2a}, /* 1e183 * 2^-480 */
    {0x969eb7c47859e744, 0x609bb51a5b4e4cda}, /* 1e184 * 2^-484 */
    {0xbc4665b596706115, 0x78c2a260f221e011}, /* 1e185 * 2^-487 */
    {0xeb57ff22fc0c795a, 0x56f34af92eaa5815}, /* 1e186 * 2^-490 */
    {0x9316ff75dd87cbd9, 0xf6580edbbd2a770d}, /* 1e187 * 2^-494 */
    {0xb7dcbf5354e9becf, 0xf3ee1292ac7514d0}, /* 1e188 * 2^-497 */
    {0xe5d3ef282a242e82, 0x70e9973757925a05}, /* 1e189 * 2^-500 */
    {0x8fa475791a569d11, 0x0691fe8296bb7843}, /* 1e190 * 2^-504 */
    {0xb38d92d760ec4456, 0xc8367e233c6a5653}, /* 1e191 * 2^-507 */
    {0xe070f78d3927556b, 0x7a441dac0b84ebe8}, /* 1e192 * 2^-510 */
    {0x8c469ab843b89563, 0x6c6a928b87331371}, /* 1e193 * 2^-514 */
    {0xaf58416654a6babc, 0xc785372e68ffd84d}, /* 1e194 * 2^-517 */
    {0xdb2e51bfe9d0696b, 0xf96684fa033fce61}, /* 1e195 * 2^-520 */
    {0x88fcf317f22241e3, 0xbbe0131c4207e0fc}, /* 1e196 * 2^-524 */
    {0xab3c2fddeeaad25b, 0x2ad817e35289d93c}, /* 1e197 * 2^-527 */
    {0xd60b3bd56a5586f2, 0x758e1ddc272c4f8b}, /* 1e198 * 2^-530 */
    {0x85c7056562757457, 0x0978d2a9987bb1b6}, /* 1e199 * 2^-534 */
    {0xa738c6bebb12d16d, 0x4bd70753fe9a9e24}, /* 1e200 * 2^-537 */
    {0xd106f86e69d785c8, 0x1eccc928fe4145ad}, /* 1e201 * 2^-540 */
    {0x82a45b450226b39d, 0x133ffdb99ee8cb8c}, /* 1e202 * 2^-544 */
    {0xa34d721642b06085, 0xd80ffd2806a2fe6f}, /* 1e203 * 2^-547 */
    {0xcc20ce9bd35c78a6, 0xce13fc72084bbe0b}, /* 1e204 * 2^-550 */
    {0xff290242c83396cf, 0x8198fb8e8a5ead8e}, /* 1e205 * 2^-553 */
    {0x9f79a169bd203e42, 0xf0ff9d39167b2c79}, /* 1e206 * 2^-557 */
    {0xc75809c42c684dd2, 0xad3f84875c19f797}, /* 1e207 * 2^-560 */
    {0xf92e0c3537826146, 0x588f65a93320757d}, /* 1e208 * 2^-563 */
    {0x9bbcc7a142b17ccc, 0x77599f89bff4496e}, /* 1e209 * 2^-567 */
    {0xc2abf989935ddbff, 0x9530076c2ff15bca}, /* 1e210 * 2^-570 */
    {0xf356f7ebf83552ff, 0xfa7c09473bedb2bc}, /* 1e211 * 2^-573 */
    {0x98165af37b2153df, 0x3c8d85cc85748fb5}, /* 1e212 * 2^-577 */
    {0xbe1bf1b059e9a8d7, 0x8bb0e73fa6d1b3a3}, /* 1e213 * 2^-580 */
    {0xeda2ee1c7064130d, 0xee9d210f9086208c}, /* 1e214 * 2^-583 */
    {0x9485d4d1c63e8be8, 0x752234a9ba53d457}, /* 1e215 * 2^-587 */
    {0xb9a74a0637ce2ee2, 0x926ac1d428e8c96d}, /* 1e216 * 2^-590 */
    {0xe8111c87c5c1ba9a, 0x370572493322fbc8}, /* 1e217 * 2^-593 */
    {0x910ab1d4db9914a1, 0xe263676dbff5dd5d}, /* 1e218 * 2^-597 */
    {0xb54d5e4a127f59c9, 0xdafc41492ff354b4}, /* 1e219 * 2^-600 */
    {0xe2a0b5dc971f303b, 0xd1bb519b7bf029e2}, /* 1e220 * 2^-603 */
    {0x8da471a9de737e25, 0xa31513012d761a2d}, /* 1e221 * 2^-607 */
    {0xb10d8e1456105dae, 0x8bda57c178d3a0b8}, /* 1e222 * 2^-610 */
    {0xdd50f1996b947519, 0x2ed0edb1d70888e6}, /* 1e223 * 2^-613 */
    {0x8a5296ffe33cc930, 0x7d42948f26655590}, /* 1e224 * 2^-617 */
    {0xace73cbfdc0bfb7c, 0x9c9339b2effeaaf4}, /* 1e225 * 2^-620 */
    {0xd8210befd30efa5b, 0xc3b8081fabfe55b1}, /* 1e226 * 2^-623 */
    {0x8714a775e3e95c79, 0x9a530513cb7ef58e}, /* 1e227 * 2^-627 */
    {0xa8d9d1535ce3b397, 0x80e7c658be5eb2f2}, /* 1e228 * 2^-630 */
    {0xd31045a8341ca07d, 0xe121b7eeedf65faf}, /* 1e229 * 2^-633 */
    {0x83ea2b892091e44e, 0x6cb512f554b9fbcd}, /* 1e230 * 2^-637 */
    {0xa4e4b66b68b65d61, 0x07e257b2a9e87ac0}, /* 1e231 * 2^-640 */
    {0xce1de40642e3f4ba, 0xc9daed9f54629971}, /* 1e232 * 2^-643 */
    {0x80d2ae83e9ce78f4, 0x3e28d48394bd9fe6}, /* 1e233 * 2^-647 */
    {0xa1075a24e4421731, 0x4db309a479ed07e0}, /* 1e234 * 2^-650 */
    {0xc94930ae1d529cfd, 0x211fcc0d986849d8}, /* 1e235 * 2^-653 */
    {0xfb9b7cd9a4a7443d, 0xe967bf10fe825c4e}, /* 1e236 * 2^-656 */
    {0x9d412e0806e88aa6, 0x71e0d76a9f1179b1}, /* 1e237 * 2^-660 */
    {0xc491798a08a2ad4f, 0x0e590d4546d5d81d}, /* 1e238 * 2^-663 */
    {0xf5b5d7ec8acb58a3, 0x51ef5096988b4e24}, /* 1e239 * 2^-666 */
    {0x9991a6f3d6bf1766, 0x5335925e1f5710d6}, /* 1e240 * 2^-670 */
    {0xbff610b0cc6edd40, 0xe802f6f5a72cd50c}, /* 1e241 * 2^-673 */
    {0xeff394dcff8a948f, 0x2203b4b310f80a4f}, /* 1e242 * 2^-676 */
    {0x95f83d0a1fb69cda, 0xb54250efea9b0671}, /* 1e243 * 2^-680 */
    {0xbb764c4ca7a44410, 0x6292e52be541c80e}, /* 1e244 * 2^-683 */
    {0xea53df5fd18d5514, 0x7b379e76de923a12}, /* 1e245 * 2^-686 */
    {0x92746b9be2f8552d, 0xcd02c30a4b1b644b}, /* 1e246 * 2^-690 */
    {0xb7118682dbb66a78, 0xc04373ccdde23d5e}, /* 1e247 * 2^-693 */
    {0xe4d5e82392a40516, 0xf05450c0155accb5}, /* 1e248 * 2^-696 */
    {0x8f05b1163ba6832e, 0xd634b2780d58bff1}, /* 1e249 * 2^-700 */
    {0xb2c71d5bca9023f9, 0x8bc1df1610aeefed}, /* 1e250 * 2^-703 */
    {0xdf78e4b2bd342cf7, 0x6eb256db94daabe9}, /* 1e251 * 2^-706 */
    {0x8bab8eefb6409c1b, 0xe52f76493d08ab71}, /* 1e252 * 2^-710 */
    {0xae9672aba3d0c321, 0x5e7b53db8c4ad64e}, /* 1e253 * 2^-713 */
    {0xda3c0f568cc4f3e9, 0x361a28d26f5d8be1}, /* 1e254 * 2^-716 */
    {0x8865899617fb1872, 0x81d05983859a776d}, /* 1e255 * 2^-720 */
    {0xaa7eebfb9df9de8e, 0x22446fe467011548}, /* 1e256 * 2^-723 */
    {0xd51ea6fa85785632, 0xaad58bdd80c15a9a}, /* 1e257 * 2^-726 */
    {0x8533285c936b35df, 0x2ac5776a7078d8a0}, /* 1e258 * 2^-730 */
    {0xa67ff273b8460357, 0x7576d5450c970ec8}, /* 1e259 * 2^-733 */
    {0xd01fef10a657842d, 0xd2d48a964fbcd27a}, /* 1e260 * 2^-736 */
    {0x8213f56a67f6b29c, 0x63c4d69df1d6038c}, /* 1e261 * 2^-740 */
    {0xa298f2c501f45f43, 0x7cb60c456e4b8470}, /* 1e262 * 2^-743 */
    {0xcb3f2f7642717714, 0xdbe38f56c9de658c}, /* 1e263 * 2^-746 */
    {0xfe0efb53d30dd4d8, 0x12dc732c7c55feef}, /* 1e264 * 2^-749 */
    {0x9ec95d1463e8a507, 0x0bc9c7fbcdb5bf55}, /* 1e265 * 2^-753 */
    {0xc67bb4597ce2ce49, 0x4ebc39fac1232f2a}, /* 1e266 * 2^-756 */
    {0xf81aa16fdc1b81db, 0x226b4879716bfaf5}, /* 1e267 * 2^-759 */
    {0x9b10a4e5e9913129, 0x35830d4be6e37cd9}, /* 1e268 * 2^-763 */
    {0xc1d4ce1f63f57d73, 0x02e3d09ee09c5c0f}, /* 1e269 * 2^-766 */
    {0xf24a01a73cf2dcd0, 0x439cc4c698c37313}, /* 1e270 * 2^-769 */
    {0x976e41088617ca02, 0x2a41fafc1f7a27ec}, /* 1e271 * 2^-773 */
    {0xbd49d14aa79dbc83, 0xb4d279bb2758b1e7}, /* 1e272 * 2^-776 */
    {0xec9c459d51852ba3, 0x22071829f12ede61}, /* 1e273 * 2^-779 */
    {0x93e1ab8252f33b46, 0x35446f1a36bd4afc}, /* 1e274 * 2^-783 */
    {0xb8da1662e7b00a18, 0xc2958ae0c46c9dbc}, /* 1e275 * 2^-786 */
    {0xe7109bfba19c0c9e, 0xf33aed98f587c52b}, /* 1e276 * 2^-789 */
    {0x906a617d450187e3, 0xd804d47f9974db3a}, /* 1e277 * 2^-793 */
    {0xb484f9dc9641e9db, 0x4e06099f7fd21209}, /* 1e278 * 2^-796 */
    {0xe1a63853bbd26452, 0xa1878c075fc6968c}, /* 1e279 * 2^-799 */
    {0x8d07e33455637eb3, 0x24f4b7849bdc1e17}, /* 1e280 * 2^-803 */
    {0xb049dc016abc5e60, 0x6e31e565c2d3259d}, /* 1e281 * 2^-806 */
    {0xdc5c5301c56b75f8, 0x89be5ebf3387ef04}, /* 1e282 * 2^-809 */
    {0x89b9b3e11b6329bb, 0x5616fb378034f562}, /* 1e283 * 2^-813 */
    {0xac2820d9623bf42a, 0xab9cba05604232bb}, /* 1e284 * 2^-816 */
    {0xd732290fbacaf134, 0x5683e886b852bf6a}, /* 1e285 * 2^-819 */
    {0x867f59a9d4bed6c1, 0xb61271543333b7a2}, /* 1e286 * 2^-823 */
    {0xa81f301449ee8c71, 0xa3970da94000a58b}, /* 1e287 * 2^-826 */
    {0xd226fc195c6a2f8d, 0x8c7cd1139000ceee}, /* 1e288 * 2^-829 */
    {0x83585d8fd9c25db8, 0x37ce02ac3a008154}, /* 1e289 * 2^-833 */
    {0xa42e74f3d032f526, 0x45c183574880a1aa}, /* 1e290 * 2^-836 */
    {0xcd3a1230c43fb270, 0xd731e42d1aa0ca14}, /* 1e291 * 2^-839 */
    {0x80444b5e7aa7cf86, 0x867f2e9c30a47e4c}, /* 1e292 * 2^-843 */
    {0xa0555e361951c367, 0x281efa433ccd9de0}, /* 1e293 * 2^-846 */
    {0xc86ab5c39fa63441, 0x7226b8d40c010558}, /* 1e294 * 2^-849 */
    {0xfa856334878fc151, 0x4eb067090f0146ae}, /* 1e295 * 2^-852 */
    {0x9c935e00d4b9d8d3, 0x912e4065a960cc2c}, /* 1e296 * 2^-856 */
    {0xc3b8358109e84f08, 0xf579d07f13b8ff37}, /* 1e297 * 2^-859 */
    {0xf4a642e14c6262c9, 0x32d8449ed8a73f05}, /* 1e298 * 2^-862 */
    {0x98e7e9cccfbd7dbe, 0x7fc72ae347688763}, /* 1e299 * 2^-866 */
    {0xbf21e44003acdd2d, 0x1fb8f59c1942a93c}, /* 1e300 * 2^-869 */
    {0xeeea5d5004981479, 0xe7a733031f93538b}, /* 1e301 * 2^-872 */
    {0x95527a5202df0ccc, 0xf0c87fe1f3bc1437}, /* 1e302 * 2^-876 */
    {0xbaa718e68396cffe, 0x2cfa9fda70ab1945}, /* 1e303 * 2^-879 */
    {0xe950df20247c83fe, 0xb83947d10cd5df96}, /* 1e304 * 2^-882 */
    {0x91d28b7416cdd27f, 0xb323cce2a805abbe}, /* 1e305 * 2^-886 */
    {0xb6472e511c81471e, 0x1fecc01b520716ad}, /* 1e306 * 2^-889 */
    {0xe3d8f9e563a198e6, 0xa7e7f0222688dc59}, /* 1e307 * 2^-892 */
    {0x8e679c2f5e44ff90, 0xa8f0f615581589b7}, /* 1e308 * 2^-896 */
    {0xb201833b35d63f74, 0xd32d339aae1aec25}, /* 1e309 * 2^-899 */
    {0xde81e40a034bcf50, 0x07f8808159a1a72e}, /* 1e310 * 2^-902 */
    {0x8b112e86420f6192, 0x04fb5050d805087d}, /* 1e311 * 2^-906 */
    {0xadd57a27d29339f7, 0x863a24650e064a9c}, /* 1e312 * 2^-909 */
    {0xd94ad8b1c7380875, 0xe7c8ad7e5187dd43}, /* 1e313 * 2^-912 */
    {0x87cec76f1c830549, 0x70dd6c6ef2f4ea4a}, /* 1e314 * 2^-916 */
    {0xa9c2794ae3a3c69b, 0x4d14c78aafb224dd}, /* 1e315 * 2^-919 */
    {0xd433179d9c8cb842, 0xa059f96d5b9eae14}, /* 1e316 * 2^-922 */
    {0x849feec281d7f329, 0x24383be459432ccc}, /* 1e317 * 2^-926 */
    {0xa5c7ea73224deff4, 0xed464add6f93f7ff}, /* 1e318 * 2^-929 */
    {0xcf39e50feae16bf0, 0x2897dd94cb78f5ff}, /* 1e319 * 2^-932 */
    {0x81842f29f2cce376, 0x195eea7cff2b99bf}, /* 1e320 * 2^-936 */
    {0xa1e53af46f801c54, 0x9fb6a51c3ef6802f}, /* 1e321 * 2^-939 */
    {0xca5e89b18b602369, 0xc7a44e634eb4203b}, /* 1e322 * 2^-942 */
    {0xfcf62c1dee382c43, 0xb98d61fc2261284a}, /* 1e323 * 2^-945 */
    {0x9e19db92b4e31baa, 0x93f85d3d957cb92e}, /* 1e324 * 2^-949 */
    {0xc5a05277621be294, 0x38f6748cfadbe77a}, /* 1e325 * 2^-952 */
    {0xf70867153aa2db39, 0x473411b03992e158}, /* 1e326 * 2^-955 */
    {0x9a65406d44a5c904, 0x8c808b0e23fbccd7}, /* 1e327 * 2^-959 */
    {0xc0fe908895cf3b45, 0xafa0add1acfac00d}, /* 1e328 * 2^-962 */
    {0xf13e34aabb430a16, 0x9b88d94618397010}, /* 1e329 * 2^-965 */
    {0x96c6e0eab509e64e, 0xa13587cbcf23e60a}, /* 1e330 * 2^-969 */
    {0xbc789925624c5fe1, 0x4982e9bec2ecdf8d}, /* 1e331 * 2^-972 */
    {0xeb96bf6ebadf77d9, 0x1be3a42e73a81770}, /* 1e332 * 2^-975 */
    {0x933e37a534cbaae8, 0x716e469d08490ea6}, /* 1e333 * 2^-979 */
    {0xb80dc58e81fe95a2, 0x8dc9d8444a5b524f}, /* 1e334 * 2^-982 */
    {0xe61136f2227e3b0a, 0x313c4e555cf226e3}, /* 1e335 * 2^-985 */
    {0x8fcac257558ee4e7, 0xdec5b0f55a17584e}, /* 1e336 * 2^-989 */
    {0xb3bd72ed2af29e20, 0x56771d32b09d2e62}, /* 1e337 * 2^-992 */
    {0xe0accfa875af45a8, 0x6c14e47f5cc479fa}, /* 1e338 * 2^-995 */
    {0x8c6c01c9498d8b89, 0x438d0ecf99facc3c}, /* 1e339 * 2^-999 */
    {0xaf87023b9bf0ee6b, 0x1470528380797f4b}, /* 1e340 * 2^-1002 */
    {0xdb68c2ca82ed2a06, 0x598c67246097df1e}, /* 1e341 * 2^-1005 */
    {0x892179be91d43a44, 0x77f7c076bc5eeb73}, /* 1e342 * 2^-1009 */
    {0xab69d82e364948d5, 0x95f5b0946b76a64f}, /* 1e343 * 2^-1012 */
    {0xd6444e39c3db9b0a, 0x7b731cb986544fe3}, /* 1e344 * 2^-1015 */
    {0x85eab0e41a6940e6, 0x0d27f1f3f3f4b1ee}, /* 1e345 * 2^-1019 */
    {0xa7655d1d21039120, 0x9071ee70f0f1de6a}, /* 1e346 * 2^-1022 */
    {0xd13eb46469447568, 0xb48e6a0d2d2e5604}, /* 1e347 * 2^-1025 */
};
/* BYN_POW10 end */

/* The scaling constants for x · 2^e · 10^p: the table entry and the shift. lp must be log2_pow10(p). */
typedef struct byn_fp_scaler {
    uint64_t pm_hi;
    uint64_t pm_lo;
    int s;
} byn_fp_scaler;

static inline byn_fp_scaler byn_fp_prescale(int e, int p, int lp) {
#ifdef BYN_DEBUG
    if (p < BYN_POW10_MIN || p > BYN_POW10_MAX) byn_panic("float engine: a power of ten outside the table", NULL, 0);
#endif
    byn_fp_scaler c;
    c.pm_hi = byn_pow10_tab[p - BYN_POW10_MIN][0];
    c.pm_lo = byn_pow10_tab[p - BYN_POW10_MIN][1];
    c.s = -(e + lp + 3);
    return c;
}

/* unround(x · 2^e · 10^p) for the prescaled (e, p); x is left-justified (its high bit set) and c.s < 64. The table
 * entry is pm_hi · 2^64 − pm_lo with pm_hi rounded up: the low product can only matter when the low s bits of hi are
 * all zero, and then it is subtracted with its borrow. The guard is only correct with this convention. */
static inline byn_fp_unrounded byn_fp_uscale(uint64_t x, byn_fp_scaler c) {
    uint64_t mid;
    uint64_t hi = byn_fp_mul64(x, c.pm_hi, &mid);
    int s = c.s & 63;
    if (hi >> s << s != hi) return hi >> s | 1;
    uint64_t lo;
    uint64_t mid2 = byn_fp_mul64(x, c.pm_lo, &lo);
    hi -= (uint64_t)(mid < mid2);
    return hi >> s | (uint64_t)(mid - mid2 > 1);
}

/* The number of decimal digits of d >= 1. */
static inline int byn_fp_num_digits(uint64_t d) {
    int nd = byn_fp_log10_pow2(byn_fp_len64(d));
    return nd + (d >= byn_fp_pow10_u64[nd]);
}

/* A float's parameters: f64 (52, 11, -1023, -1085) or f32 (23, 8, -127, -189). min_exp is the exponent of the least
 * normal value written as a left-justified 64-bit mantissa. */
typedef struct byn_fp_kind {
    int mant_bits;
    int exp_bits;
    int bias;
    int min_exp;
} byn_fp_kind;

static const byn_fp_kind byn_fp_f64 = {52, 11, -1023, -1085};
static const byn_fp_kind byn_fp_f32 = {23, 8, -127, -189};

/* A finite float split into sign, the mantissa with its implicit bit, and the exponent with the bias removed (value =
 * mant · 2^(exp − mant_bits)). Returns false for nan and ±inf. */
typedef struct byn_fp_parts {
    bool neg;
    bool nan;
    uint64_t mant;
    int exp;
} byn_fp_parts;

static bool byn_fp_split(uint64_t bits, const byn_fp_kind* k, byn_fp_parts* out) {
    int top = k->exp_bits + k->mant_bits;
    out->neg = (bits >> top & 1) != 0;
    int exp = (int)(bits >> k->mant_bits) & ((1 << k->exp_bits) - 1);
    uint64_t mant = bits & (((uint64_t)1 << k->mant_bits) - 1);
    out->nan = exp == (1 << k->exp_bits) - 1 && mant != 0;
    if (exp == (1 << k->exp_bits) - 1) return false;
    if (exp == 0) exp++;
    else mant |= (uint64_t)1 << k->mant_bits;
    out->mant = mant;
    out->exp = exp + k->bias;
    return true;
}

/* The shortest digits d (with p, value = d · 10^p) that read back as m · 2^e, m left-justified (Go's shortFloat). Of
 * equally short candidates, the correctly rounded one (ties to even); a candidate ending in zero is taken when one
 * exists. d may end in zeros. */
static uint64_t byn_fp_short(uint64_t m, int e, const byn_fp_kind* k, int* p_out) {
    int z = 63 - k->mant_bits, p;
    uint64_t lo, hi;
    int odd;
    if (m == (uint64_t)1 << 63 && e > k->min_exp) {
        p = -byn_fp_skewed(e + z);
        lo = m - ((uint64_t)1 << (z - 2)); /* m − 1/4 · 2^(e+z): a power of two's lower neighbour is closer */
        hi = m + ((uint64_t)1 << (z - 1));
    } else {
        if (e < k->min_exp) z += k->min_exp - e;
        p = -byn_fp_log10_pow2(e + z);
        lo = m - ((uint64_t)1 << (z - 1));
        hi = m + ((uint64_t)1 << (z - 1));
    }
    odd = (int)(m >> z) & 1;
    byn_fp_scaler c = byn_fp_prescale(e, p, byn_fp_log2_pow10(p));
    uint64_t dmin = byn_fp_ceil(byn_fp_nudge(byn_fp_uscale(lo, c), +odd));
    uint64_t dmax = byn_fp_floor(byn_fp_nudge(byn_fp_uscale(hi, c), -odd));
    uint64_t d = dmax / 10;
    if (d * 10 >= dmin) {
        *p_out = -(p - 1);
        return d;
    }
    d = dmin;
    if (d < dmax) d = byn_fp_round(byn_fp_uscale(m, c));
    *p_out = -p;
    return d;
}

/* m · 2^e rounded to n significant digits (n <= 18) as d · 10^-p (Go's fixedWidthFloat). With fixed, n is an upper
 * bound on the digits and digits are dropped until p == prec: the value rounded to prec fractional digits. */
static uint64_t byn_fp_fixed_width(uint64_t m, int e, int n, int prec, bool fixed, int* p_out) {
    int p = n - 1 - byn_fp_log10_pow2(e + 63);
    byn_fp_unrounded u = byn_fp_uscale(m, byn_fp_prescale(e, p, byn_fp_log2_pow10(p)));
    if (u >= byn_fp_unmin(byn_fp_pow10_u64[n])) {
        u = byn_fp_div(u, 10);
        p--;
    }
    if (fixed) {
        while (p > prec) {
            u = byn_fp_div(u, 10);
            p--;
        }
    }
    *p_out = p;
    return byn_fp_round_digits(u);
}

/* ── The decimal buffer (Go's decimal.go): a multiprecision decimal for the exact `digits:` path and the parse
 * fallback. 800 digits hold every finite f64 exactly (at most 767 significant digits), so formatting never truncates;
 * a parse input keeps its first 800 significant digits and a sticky flag for any nonzero digit past them. */
#define BYN_FP_DEC_DIGITS 800
typedef struct byn_fp_dec {
    uint8_t d[BYN_FP_DEC_DIGITS]; /* digits, most significant first, as '0'..'9' */
    int nd;                      /* digits in use */
    int dp;                      /* the decimal point: value = 0.d[0]d[1]… · 10^dp */
    bool neg;
    bool trunc; /* nonzero digits were dropped past d[nd - 1] */
} byn_fp_dec;

static void byn_fp_dec_trim(byn_fp_dec* a) {
    while (a->nd > 0 && a->d[a->nd - 1] == '0') a->nd--;
    if (a->nd == 0) a->dp = 0;
}

static void byn_fp_dec_assign(byn_fp_dec* a, uint64_t v) {
    uint8_t buf[24];
    int n = 0;
    while (v > 0) {
        uint64_t v1 = v / 10;
        buf[n++] = (uint8_t)('0' + (v - 10 * v1));
        v = v1;
    }
    a->nd = 0;
    for (n--; n >= 0; n--) a->d[a->nd++] = buf[n];
    a->dp = a->nd;
    byn_fp_dec_trim(a);
}

#define BYN_FP_MAX_SHIFT 60 /* 9 << k must fit a uint64_t */

static void byn_fp_dec_rshift(byn_fp_dec* a, unsigned k) {
    int r = 0, w = 0;
    uint64_t n = 0;
    for (; n >> k == 0; r++) {
        if (r >= a->nd) {
            if (n == 0) {
                a->nd = 0;
                return;
            }
            while (n >> k == 0) {
                n *= 10;
                r++;
            }
            break;
        }
        n = n * 10 + (uint64_t)(a->d[r] - '0');
    }
    a->dp -= r - 1;
    uint64_t mask = ((uint64_t)1 << k) - 1;
    for (; r < a->nd; r++) {
        uint64_t c = a->d[r];
        uint64_t dig = n >> k;
        n &= mask;
        a->d[w++] = (uint8_t)(dig + '0');
        n = n * 10 + c - '0';
    }
    while (n > 0) {
        uint64_t dig = n >> k;
        n &= mask;
        if (w < BYN_FP_DEC_DIGITS) a->d[w++] = (uint8_t)(dig + '0');
        else if (dig > 0) a->trunc = true;
        n *= 10;
    }
    a->nd = w;
    byn_fp_dec_trim(a);
}

/* For a left shift by k: the digits it adds, one fewer when the number is below the cutoff (the leading digits of
 * 5^k). Copied from Go's leftcheats. */
static const struct {
    int delta;
    const char* cutoff;
} byn_fp_left_cheats[BYN_FP_MAX_SHIFT + 1] = {
    {0, ""},
    {1, "5"},
    {1, "25"},
    {1, "125"},
    {2, "625"},
    {2, "3125"},
    {2, "15625"},
    {3, "78125"},
    {3, "390625"},
    {3, "1953125"},
    {4, "9765625"},
    {4, "48828125"},
    {4, "244140625"},
    {4, "1220703125"},
    {5, "6103515625"},
    {5, "30517578125"},
    {5, "152587890625"},
    {6, "762939453125"},
    {6, "3814697265625"},
    {6, "19073486328125"},
    {7, "95367431640625"},
    {7, "476837158203125"},
    {7, "2384185791015625"},
    {7, "11920928955078125"},
    {8, "59604644775390625"},
    {8, "298023223876953125"},
    {8, "1490116119384765625"},
    {9, "7450580596923828125"},
    {9, "37252902984619140625"},
    {9, "186264514923095703125"},
    {10, "931322574615478515625"},
    {10, "4656612873077392578125"},
    {10, "23283064365386962890625"},
    {10, "116415321826934814453125"},
    {11, "582076609134674072265625"},
    {11, "2910383045673370361328125"},
    {11, "14551915228366851806640625"},
    {12, "72759576141834259033203125"},
    {12, "363797880709171295166015625"},
    {12, "1818989403545856475830078125"},
    {13, "9094947017729282379150390625"},
    {13, "45474735088646411895751953125"},
    {13, "227373675443232059478759765625"},
    {13, "1136868377216160297393798828125"},
    {14, "5684341886080801486968994140625"},
    {14, "28421709430404007434844970703125"},
    {14, "142108547152020037174224853515625"},
    {15, "710542735760100185871124267578125"},
    {15, "3552713678800500929355621337890625"},
    {15, "17763568394002504646778106689453125"},
    {16, "88817841970012523233890533447265625"},
    {16, "444089209850062616169452667236328125"},
    {16, "2220446049250313080847263336181640625"},
    {16, "11102230246251565404236316680908203125"},
    {17, "55511151231257827021181583404541015625"},
    {17, "277555756156289135105907917022705078125"},
    {17, "1387778780781445675529539585113525390625"},
    {18, "6938893903907228377647697925567626953125"},
    {18, "34694469519536141888238489627838134765625"},
    {18, "173472347597680709441192448139190673828125"},
    {19, "867361737988403547205962240695953369140625"},
};

static bool byn_fp_prefix_less(const byn_fp_dec* a, const char* s) {
    for (int i = 0; s[i] != 0; i++) {
        if (i >= a->nd) return true;
        if (a->d[i] != (uint8_t)s[i]) return a->d[i] < (uint8_t)s[i];
    }
    return false;
}

static void byn_fp_dec_lshift(byn_fp_dec* a, unsigned k) {
    int delta = byn_fp_left_cheats[k].delta;
    if (byn_fp_prefix_less(a, byn_fp_left_cheats[k].cutoff)) delta--;
    int r = a->nd, w = a->nd + delta;
    uint64_t n = 0;
    for (r--; r >= 0; r--) {
        n += (uint64_t)(a->d[r] - '0') << k;
        uint64_t quo = n / 10, rem = n - 10 * quo;
        w--;
        if (w < BYN_FP_DEC_DIGITS) a->d[w] = (uint8_t)(rem + '0');
        else if (rem != 0) a->trunc = true;
        n = quo;
    }
    while (n > 0) {
        uint64_t quo = n / 10, rem = n - 10 * quo;
        w--;
        if (w < BYN_FP_DEC_DIGITS) a->d[w] = (uint8_t)(rem + '0');
        else if (rem != 0) a->trunc = true;
        n = quo;
    }
    a->nd += delta;
    if (a->nd >= BYN_FP_DEC_DIGITS) a->nd = BYN_FP_DEC_DIGITS;
    a->dp += delta;
    byn_fp_dec_trim(a);
}

/* Multiplies by 2^k (k > 0) or divides by 2^-k. */
static void byn_fp_dec_shift(byn_fp_dec* a, int k) {
    if (a->nd == 0) return;
    if (k > 0) {
        for (; k > BYN_FP_MAX_SHIFT; k -= BYN_FP_MAX_SHIFT) byn_fp_dec_lshift(a, BYN_FP_MAX_SHIFT);
        byn_fp_dec_lshift(a, (unsigned)k);
    } else if (k < 0) {
        for (; k < -BYN_FP_MAX_SHIFT; k += BYN_FP_MAX_SHIFT) byn_fp_dec_rshift(a, BYN_FP_MAX_SHIFT);
        byn_fp_dec_rshift(a, (unsigned)-k);
    }
}

/* Whether cutting at nd digits rounds up; an exact half follows ties_even (else it rounds up), a truncated tail makes
 * a recorded half more than half. */
static bool byn_fp_dec_round_up(const byn_fp_dec* a, int nd, bool ties_even) {
    if (nd < 0 || nd >= a->nd) return false;
    if (a->d[nd] == '5' && nd + 1 == a->nd) {
        if (a->trunc || !ties_even) return true;
        return nd > 0 && (a->d[nd - 1] - '0') % 2 != 0;
    }
    return a->d[nd] >= '5';
}

/* Rounds to nd digits (or fewer); nd == 0 rounds just left of the digits, as 0.09 to 0.1. */
static void byn_fp_dec_round(byn_fp_dec* a, int nd, bool ties_even) {
    if (nd < 0 || nd >= a->nd) return;
    if (!byn_fp_dec_round_up(a, nd, ties_even)) {
        a->nd = nd;
        byn_fp_dec_trim(a);
        return;
    }
    for (int i = nd - 1; i >= 0; i--) {
        if (a->d[i] < '9') {
            a->d[i]++;
            a->nd = i + 1;
            return;
        }
    }
    a->d[0] = '1';
    a->nd = 1;
    a->dp++;
}

/* The integer part, rounded to nearest, ties to even (parse rounding is always IEEE's). */
static uint64_t byn_fp_dec_rounded_integer(const byn_fp_dec* a) {
    if (a->dp > 20) return UINT64_MAX;
    int i;
    uint64_t n = 0;
    for (i = 0; i < a->dp && i < a->nd; i++) n = n * 10 + (uint64_t)(a->d[i] - '0');
    for (; i < a->dp; i++) n *= 10;
    if (byn_fp_dec_round_up(a, a->dp, true)) n++;
    return n;
}

/* ── Writing. Digits go out two at a time from a 200-byte table. */
static const char byn_fp_digit_pairs[201] =
    "00010203040506070809101112131415161718192021222324252627282930313233343536373839"
    "40414243444546474849505152535455565758596061626364656667686970717273747576777879"
    "8081828384858687888990919293949596979899";

/* Writes d's nd decimal digits (leading zeros included) into out[0..nd). */
static void byn_fp_put_digits(uint8_t* out, uint64_t d, int nd) {
    int i = nd;
    while (i >= 2) {
        uint64_t q = d / 100;
        int r = (int)(d - q * 100);
        out[--i] = (uint8_t)byn_fp_digit_pairs[2 * r + 1];
        out[--i] = (uint8_t)byn_fp_digit_pairs[2 * r];
        d = q;
    }
    if (i == 1) out[0] = (uint8_t)('0' + d % 10);
}

/* The longest shortest-mode text: sign, 17 digits, point, `e-308` (`-1.2345678901234567e-308`), or the fixed
 * `-0.000010000000000000003` (bits bee4f8b588e368f2): 24 bytes either way; the tests assert it. */
#define BYN_FP_SHORT_MAX 24

/* Lays out sign, digits (nd > 0, no trailing zero) and the decimal exponent of the first digit as SPEC §6.6 does:
 * fixed for -5 <= exp < 15, else d.ddde<exp>. Returns the length written into out[BYN_FP_SHORT_MAX]. */
static int byn_fp_layout(uint8_t* out, bool neg, const uint8_t* dig, int nd, int exp) {
    int len = 0;
    if (neg) out[len++] = '-';
    if (exp >= 15 || exp < -5) {
        out[len++] = dig[0];
        if (nd > 1) {
            out[len++] = '.';
            for (int k = 1; k < nd; k++) out[len++] = dig[k];
        }
        out[len++] = 'e';
        int x = exp;
        if (x < 0) {
            out[len++] = '-';
            x = -x;
        }
        int xn = x >= 100 ? 3 : x >= 10 ? 2 : 1;
        byn_fp_put_digits(out + len, (uint64_t)x, xn);
        len += xn;
    } else if (exp < 0) {
        out[len++] = '0';
        out[len++] = '.';
        for (int k = 0; k < -exp - 1; k++) out[len++] = '0';
        for (int k = 0; k < nd; k++) out[len++] = dig[k];
    } else {
        for (int k = 0; k <= exp || k < nd; k++) {
            if (k == exp + 1) out[len++] = '.';
            out[len++] = k < nd ? dig[k] : '0';
        }
    }
    return len;
}

/* The shortest text of the float with these bits (f32 when single) into out; returns its length. */
static int byn_fp_short_text(uint8_t* out, uint64_t bits, bool single) {
    const byn_fp_kind* k = single ? &byn_fp_f32 : &byn_fp_f64;
    byn_fp_parts f;
    if (!byn_fp_split(bits, k, &f)) {
        if (f.nan) {
            memcpy(out, "nan", 3);
            return 3;
        }
        if (f.neg) {
            memcpy(out, "-inf", 4);
            return 4;
        }
        memcpy(out, "inf", 3);
        return 3;
    }
    if (f.mant == 0) {
        if (f.neg) {
            memcpy(out, "-0", 2);
            return 2;
        }
        out[0] = '0';
        return 1;
    }
    int s = 64 - byn_fp_len64(f.mant), p;
    uint64_t d = byn_fp_short(f.mant << s, f.exp - s - k->mant_bits, k, &p);
    uint8_t dig[20];
    int nd = byn_fp_num_digits(d);
    byn_fp_put_digits(dig, d, nd);
    int exp = nd + p - 1;
    while (nd > 1 && dig[nd - 1] == '0') nd--;
    return byn_fp_layout(out, f.neg, dig, nd, exp);
}

void byn_fp_w_short(byn_writer* w, uint64_t bits, bool single) {
    uint8_t out[BYN_FP_SHORT_MAX];
    byn_w_bytes(w, out, byn_fp_short_text(out, bits, single));
}

static void byn_fp_w_zeros(byn_writer* w, int64_t n) {
    static const uint8_t zeros[64] = "0000000000000000000000000000000000000000000000000000000000000000";
    for (; n > 0; n -= 64) byn_w_bytes(w, zeros, n < 64 ? n : 64);
}

/* Writes sign, the integer part and `digits` fractional digits of 0.dig[0..nd) · 10^dp; digits past nd are zeros. */
static void byn_fp_w_fixed(byn_writer* w, bool neg, const uint8_t* dig, int nd, int dp, int64_t digits) {
    if (neg) byn_w_bytes(w, (const uint8_t*)"-", 1);
    if (dp <= 0) byn_w_bytes(w, (const uint8_t*)"0", 1);
    else {
        int have = dp < nd ? dp : nd;
        byn_w_bytes(w, dig, have);
        byn_fp_w_zeros(w, dp - have);
    }
    if (digits == 0) return;
    byn_w_bytes(w, (const uint8_t*)".", 1);
    /* fractional digit i is dig[dp + i] */
    int64_t lead = dp < 0 ? -(int64_t)dp : 0;
    if (lead > digits) lead = digits;
    byn_fp_w_zeros(w, lead);
    int64_t from = dp + lead, take = nd - from;
    if (take < 0) take = 0;
    if (take > digits - lead) take = digits - lead;
    if (take > 0) byn_w_bytes(w, dig + from, take);
    byn_fp_w_zeros(w, digits - lead - take);
}

/* The value rounded to `digits` fractional digits, written fixed. exact forces the decimal-buffer path (the tests'
 * fast-vs-exact differential). Go's ftoa 'f': the fast path when the estimated significant digits are at most 18. */
static void byn_fp_w_digits_by(byn_writer* w, uint64_t bits, bool single, int64_t digits, bool exact) {
    if (digits < 0) digits = 0;
    const byn_fp_kind* k = single ? &byn_fp_f32 : &byn_fp_f64;
    byn_fp_parts f;
    byn_fp_split(bits, k, &f);
    if (f.mant == 0) {
        byn_fp_w_fixed(w, f.neg, NULL, 0, 0, digits);
        return;
    }
    /* An upper bound on the significant digits: the integer digits plus `digits`. At most 0 means the value is below
     * half a unit in the last place: all zeros. Past 1100 fractional digits every binary float is exact, so skipping
     * `sig` and `cut` avoids int64/int32 overflow for very large `digits`. */
    if (digits <= 1100) {
        int64_t sig = f.exp >= 0 ? 1 + byn_fp_log10_pow2(1 + f.exp) + digits : 1 + digits - byn_fp_log10_pow2(-f.exp);
        if (!exact && sig <= 18) {
            uint8_t dig[20];
            int nd = 0, dp = 0;
            if (sig > 0) {
                int s = 64 - byn_fp_len64(f.mant), p;
                uint64_t d = byn_fp_fixed_width(f.mant << s, f.exp - s - k->mant_bits, (int)sig, (int)digits, true, &p);
                if (d != 0) {
                    nd = byn_fp_num_digits(d);
                    byn_fp_put_digits(dig, d, nd);
                    dp = nd - p;
                }
            }
            byn_fp_w_fixed(w, f.neg, dig, nd, dp, digits);
            return;
        }
    }
    byn_fp_dec a;
    a.neg = f.neg;
    a.trunc = false;
    byn_fp_dec_assign(&a, f.mant);
    byn_fp_dec_shift(&a, f.exp - k->mant_bits);
    /* Every digit of the exact value is at a fractional place <= 1074 (f32: 149): a larger `digits` rounds nothing. */
    if (digits <= 1100) {
        int64_t cut = (int64_t)a.dp + digits;
        if (cut < a.nd) byn_fp_dec_round(&a, (int)cut, byn_fp_digits_ties_even);
    }
    byn_fp_w_fixed(w, f.neg, a.d, a.nd, a.dp, digits);
}

/* Revision 0030: always fixed notation; nan, inf and -inf ignore `digits:` and print as the shortest form does. */
void byn_fp_w_digits(byn_writer* w, uint64_t bits, bool single, int64_t digits) {
    byn_fp_parts f;
    if (!byn_fp_split(bits, single ? &byn_fp_f32 : &byn_fp_f64, &f)) byn_fp_w_short(w, bits, single);
    else byn_fp_w_digits_by(w, bits, single, digits, false);
}

/* ── Parsing. */

/* d · 10^p (d >= 1, at most 19 digits) rounded once to the nearest float of kind k, ties to even, with the sign
 * bit. Overflow gives ±inf, underflow ±0 or a subnormal (Go's parseFloat64 / parseFloat32). */
static uint64_t byn_fp_parse_short(uint64_t d, int p, uint64_t sign, const byn_fp_kind* k) {
    int b = byn_fp_len64(d), lp = byn_fp_log2_pow10(p);
    int bits = k->mant_bits + 1, max_shift = k->mant_bits - k->bias - 1; /* 53 and 1074, 24 and 149 */
    int e = bits - b - lp;
    if (e > max_shift) e = max_shift;
    byn_fp_scaler c = byn_fp_prescale(e - (64 - b), p, lp);
    if (c.s >= 64) return sign;
    byn_fp_unrounded u = byn_fp_uscale(d << (64 - b), c);
    int s = u >= byn_fp_unmin((uint64_t)1 << bits);
    u = byn_fp_rsh(u, s);
    e -= s;
    uint64_t m = byn_fp_round(u);
    /* pack: m has bits + 1 bits only after rounding up past the top; then the exponent field absorbs it */
    if ((m & ((uint64_t)1 << k->mant_bits)) == 0) return sign | m;
    int field = k->mant_bits - k->bias - e; /* the biased exponent: 1075 − e for f64 */
    if (field >= (1 << k->exp_bits) - 1) return sign | (uint64_t)((1 << k->exp_bits) - 1) << k->mant_bits;
    return sign | (m & ~((uint64_t)1 << k->mant_bits)) | (uint64_t)field << k->mant_bits;
}

/* Saturating decimal exponent arithmetic: no input length or exponent can wrap (Go caps at 10000, which a long run of
 * zeros can outweigh; this cap cannot be reached by a string that fits in memory). */
#define BYN_FP_EXP_CAP ((int64_t)1 << 60)
static inline int64_t byn_fp_exp_clamp(int64_t v) {
    return v > BYN_FP_EXP_CAP ? BYN_FP_EXP_CAP : v < -BYN_FP_EXP_CAP ? -BYN_FP_EXP_CAP : v;
}

/* Reads the exponent after `e` at s[i..): sign and digits, saturating at the cap. */
static int64_t byn_fp_read_exp(byn_str s, int64_t i) {
    int64_t sign = 1, e = 0;
    if (s.ptr[i] == '+') i++;
    else if (s.ptr[i] == '-') {
        sign = -1;
        i++;
    }
    for (; i < s.len; i++) {
        e = e <= (BYN_FP_EXP_CAP - 9) / 10 ? e * 10 + (s.ptr[i] - '0') : BYN_FP_EXP_CAP;
    }
    return sign * byn_fp_exp_clamp(e);
}

/* The decimal buffer from a grammar-checked input: the first 800 significant digits, trunc for any nonzero digit past
 * them, the point placed by the (saturated) exponent. */
static void byn_fp_dec_set(byn_fp_dec* a, byn_str s) {
    int64_t i = 0, dp = 0, nd = 0;
    bool dot = false;
    a->neg = s.ptr[0] == '-';
    if (a->neg) i++;
    a->nd = 0;
    a->trunc = false;
    for (; i < s.len; i++) {
        uint8_t c = s.ptr[i];
        if (c == '.') {
            dot = true;
            dp = nd;
            continue;
        }
        if (c < '0' || c > '9') break;
        if (c == '0' && a->nd == 0) {
            dp--;
            continue;
        }
        nd++;
        if (a->nd < BYN_FP_DEC_DIGITS) a->d[a->nd++] = c;
        else if (c != '0') a->trunc = true;
    }
    if (!dot) dp = nd;
    if (i < s.len) dp = byn_fp_exp_clamp(dp + byn_fp_read_exp(s, i + 1));
    /* past ±400 the result is decided (inf or 0); keep dp in int range */
    a->dp = dp > 100000 ? 100000 : dp < -100000 ? -100000 : (int)dp;
}

/* The decimal buffer to the nearest float of kind k (Go's floatBits). */
static uint64_t byn_fp_dec_bits(byn_fp_dec* a, const byn_fp_kind* k) {
    static const int powtab[] = {1, 3, 6, 9, 13, 16, 19, 23, 26};
    int exp = 0;
    uint64_t mant = 0;
    if (a->nd == 0 || a->dp < -330) {
        exp = k->bias;
        goto out;
    }
    if (a->dp > 310) goto overflow;
    while (a->dp > 0) {
        int n = a->dp >= 9 ? 27 : powtab[a->dp];
        byn_fp_dec_shift(a, -n);
        exp += n;
    }
    while (a->dp < 0 || (a->dp == 0 && a->d[0] < '5')) {
        int n = -a->dp >= 9 ? 27 : powtab[-a->dp];
        byn_fp_dec_shift(a, n);
        exp -= n;
    }
    exp--; /* [0.5, 1) to [1, 2) */
    if (exp < k->bias + 1) {
        int n = k->bias + 1 - exp;
        byn_fp_dec_shift(a, -n);
        exp += n;
    }
    if (exp - k->bias >= (1 << k->exp_bits) - 1) goto overflow;
    byn_fp_dec_shift(a, 1 + k->mant_bits);
    mant = byn_fp_dec_rounded_integer(a);
    if (mant == (uint64_t)2 << k->mant_bits) {
        mant >>= 1;
        exp++;
        if (exp - k->bias >= (1 << k->exp_bits) - 1) goto overflow;
    }
    if ((mant & ((uint64_t)1 << k->mant_bits)) == 0) exp = k->bias;
    goto out;
overflow:
    mant = 0;
    exp = (1 << k->exp_bits) - 1 + k->bias;
out:;
    uint64_t bits = mant & (((uint64_t)1 << k->mant_bits) - 1);
    bits |= (uint64_t)((exp - k->bias) & ((1 << k->exp_bits) - 1)) << k->mant_bits;
    if (a->neg) bits |= (uint64_t)1 << (k->mant_bits + k->exp_bits);
    return bits;
}

static bool byn_float_form(byn_str s);

/* The bits of the nearest float of kind k to a grammar-checked input. ≤19 significant digits: one uscale. More: the
 * first 19, and the same plus one in the last place; equal results decide. Else the decimal buffer. */
static uint64_t byn_fp_parse_bits(byn_str s, const byn_fp_kind* k, bool exact) {
    int64_t i = 0, nd = 0, nd_mant = 0, dp = 0;
    uint64_t d = 0;
    bool neg = s.ptr[0] == '-', trunc = false, dot = false;
    if (neg) i++;
    for (; i < s.len; i++) {
        uint8_t c = s.ptr[i];
        if (c == '.') {
            dot = true;
            dp = nd;
            continue;
        }
        if (c < '0' || c > '9') break;
        if (c == '0' && nd == 0) {
            dp--;
            continue;
        }
        nd++;
        if (nd_mant < 19) {
            d = d * 10 + (uint64_t)(c - '0');
            nd_mant++;
        } else if (c != '0') trunc = true;
    }
    if (!dot) dp = nd;
    if (i < s.len) dp = byn_fp_exp_clamp(dp + byn_fp_read_exp(s, i + 1));
    int top = k->mant_bits + k->exp_bits;
    uint64_t sign = (uint64_t)neg << top;
    if (d == 0) return sign;
    int64_t p = dp - nd_mant;
    bool single = k->mant_bits == 23;
    if (p > (single ? 40 : 310)) return sign | (uint64_t)((1 << k->exp_bits) - 1) << k->mant_bits;
    if (p < (single ? -70 : -345)) return sign;
    if (!exact) {
        uint64_t r = byn_fp_parse_short(d, (int)p, sign, k);
        if (!trunc) return r;
        if (byn_fp_parse_short(d + 1, (int)p, sign, k) == r) return r;
    }
    byn_fp_dec a;
    byn_fp_dec_set(&a, s);
    return byn_fp_dec_bits(&a, k);
}

bool byn_fp_parse(byn_str s, bool single, double* out) {
    if (!byn_float_form(s)) return false;
    if (single) {
        uint32_t b = (uint32_t)byn_fp_parse_bits(s, &byn_fp_f32, false);
        float f;
        memcpy(&f, &b, sizeof f);
        *out = f;
    } else {
        uint64_t b = byn_fp_parse_bits(s, &byn_fp_f64, false);
        memcpy(out, &b, sizeof *out);
    }
    return true;
}

/* Shortest text that reads back as the same value, in SPEC §6.6 form: the float text engine (docs/float.md F3). */
void byn_w_f64(byn_writer* w, double v) {
    uint64_t b;
    memcpy(&b, &v, sizeof b);
    byn_fp_w_short(w, b, false);
}

void byn_w_f32(byn_writer* w, float v) {
    uint32_t b;
    memcpy(&b, &v, sizeof b);
    byn_fp_w_short(w, b, true);
}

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
static void byn_sort_merge(uint8_t* p, int64_t lo, int64_t m, int64_t hi, int64_t size, bool (*less)(void*, const void*, const void*), void* ctx) {
    if (m - lo == 1) {
        int64_t i = m, j = hi;
        while (i < j) {
            int64_t h = i + (j - i) / 2;
            if (less(ctx, p + h * size, p + lo * size)) i = h + 1;
            else j = h;
        }
        byn_sort_rotate(p, lo, lo + 1, i, size);
        return;
    }
    if (hi - m == 1) {
        int64_t i = lo, j = m;
        while (i < j) {
            int64_t h = i + (j - i) / 2;
            if (!less(ctx, p + m * size, p + h * size)) i = h + 1;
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
        if (!less(ctx, p + (last - c) * size, p + c * size)) start = c + 1;
        else r = c;
    }
    int64_t end = n - start;
    if (start < m && m < end) byn_sort_rotate(p, start, m, end, size);
    if (lo < start && start < mid) byn_sort_merge(p, lo, start, mid, size, less, ctx);
    if (mid < end && end < hi) byn_sort_merge(p, mid, end, hi, size, less, ctx);
}

void byn_sort_ctx(void* base, int64_t n, int64_t size, bool (*less)(void* ctx, const void* a, const void* b), void* ctx) {
    enum { run = 20 };
    uint8_t* p = (uint8_t*)base;
    for (int64_t lo = 0; lo < n; lo += run) {
        int64_t hi = lo + run < n ? lo + run : n;
        for (int64_t i = lo + 1; i < hi; i++)
            for (int64_t j = i; j > lo && less(ctx, p + j * size, p + (j - 1) * size); j--) byn_sort_reverse(p, j - 1, j + 1, size);
    }
    for (int64_t w = run; w < n; w *= 2)
        for (int64_t lo = 0; lo + w < n; lo += 2 * w) byn_sort_merge(p, lo, lo + w, lo + 2 * w < n ? lo + 2 * w : n, size, less, ctx);
}

typedef struct {
    bool (*less)(const void* a, const void* b);
} byn_sort_plain_ctx;

static bool byn_sort_plain(void* ctx, const void* a, const void* b) {
    return ((byn_sort_plain_ctx*)ctx)->less(a, b);
}

void byn_sort(void* base, int64_t n, int64_t size, bool (*less)(const void* a, const void* b)) {
    byn_sort_plain_ctx ctx = {less};
    byn_sort_ctx(base, n, size, byn_sort_plain, &ctx);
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

/* The process ceiling (plan 033, plan 036): a program stops with a panic when its footprint passes the limit. Highest
 * first: `Memory.setLimit`; $BAYAN_MAX_MEMORY, read once at the first check: digits with an optional K, M or G (either
 * case, 1024-based), a bare number in bytes, 0 for no limit; the `memoryLimit` of the program's package.byn, which
 * `main` bakes in (same syntax); 4 GiB. Each thread counts the bytes it asks General for and the arena chunks it mallocs; past
 * min(64 MiB, limit/16) since its last check it reads the footprint: macOS phys_footprint, Linux VmRSS + VmSwap, Windows
 * PrivateUsage. Elsewhere (wasm32) there is none, and nothing is checked. Over the limit, the limit is raised by 256 MiB
 * (so the other fibers of the panicking worker, which keep running, do not trip at the same point, and a leak that goes
 * on trips again) and the panic is a normal one. */
#define BYN_MEM_DEFAULT ((int64_t)4 << 30)
#define BYN_MEM_STEP ((int64_t)64 << 20)
#define BYN_MEM_RAISE ((int64_t)256 << 20)

/* Shared by the workers, so read and raised atomically; the check is rare, the counting below is not atomic. */
static int64_t byn_mem_limit = -1; /* bytes, 0 for none; -1 until the first check reads it */
static int64_t byn_mem_read;       /* set by the first thread to warn about a malformed $BAYAN_MAX_MEMORY */
static int64_t byn_mem_baked = -1; /* the package's `memoryLimit` in bytes, -1 when it sets none */
static int64_t byn_mem_by_call;    /* set once `Memory.setLimit` chose the limit */
#ifndef BYN_FIBER_THREAD
static _Thread_local int64_t byn_mem_count; /* bytes asked for since this thread's last check */
static _Thread_local int64_t byn_mem_step;  /* 0 until this thread's first check */
static _Thread_local bool byn_mem_checking;
#endif

/* `s` ($BAYAN_MAX_MEMORY) in bytes; null or empty is the default. Anything else that is not a size, or one past
 * INT64_MAX, clears *ok and gives the default. */
static int64_t byn_mem_parse(const char* s, bool* ok) {
    *ok = true;
    if (!s || !*s) return BYN_MEM_DEFAULT;
    if (*s < '0' || *s > '9') goto bad;
    int64_t n = 0;
    for (; *s >= '0' && *s <= '9'; s++) {
        int d = *s - '0';
        if (n > (INT64_MAX - d) / 10) goto bad;
        n = n * 10 + d;
    }
    int shift = 0;
    if (*s == 'k' || *s == 'K') shift = 10;
    else if (*s == 'm' || *s == 'M') shift = 20;
    else if (*s == 'g' || *s == 'G') shift = 30;
    if (shift) s++;
    if (*s || n > (INT64_MAX >> shift)) goto bad;
    return n << shift;
bad:
    *ok = false;
    return BYN_MEM_DEFAULT;
}

/* `bytes` as the size syntax reads it back (4G, 64M, 2K, 1000) into `out`. */
static void byn_mem_size_text(char* out, size_t size, int64_t bytes) {
    if (bytes > 0 && bytes % ((int64_t)1 << 30) == 0) snprintf(out, size, "%lldG", (long long)(bytes >> 30));
    else if (bytes > 0 && bytes % ((int64_t)1 << 20) == 0) snprintf(out, size, "%lldM", (long long)(bytes >> 20));
    else if (bytes > 0 && bytes % ((int64_t)1 << 10) == 0) snprintf(out, size, "%lldK", (long long)(bytes >> 10));
    else snprintf(out, size, "%lld", (long long)bytes);
}

/* The limit: $BAYAN_MAX_MEMORY when it is set and not empty, else the baked `memoryLimit`, else 4 GiB; a malformed
 * $BAYAN_MAX_MEMORY warns once and falls back to the baked one or 4 GiB. `Memory.setLimit` stores over all of them. */
static int64_t byn_mem_limit_now(void) {
    int64_t limit = byn_atomic_load(&byn_mem_limit);
    if (limit >= 0) return limit;
    const char* text = getenv("BAYAN_MAX_MEMORY");
    int64_t baked = byn_atomic_load(&byn_mem_baked);
    int64_t fallback = baked >= 0 ? baked : BYN_MEM_DEFAULT;
    bool ok = true;
    limit = text && *text ? byn_mem_parse(text, &ok) : fallback;
    if (!ok) limit = fallback;
    /* Stored only over the unread -1, so a raise another thread made meanwhile is kept; only the first reader warns. */
    byn_atomic64_compare_exchange((uint64_t*)&byn_mem_limit, (uint64_t)-1, (uint64_t)limit);
    if (!ok && byn_atomic_exchange(&byn_mem_read, 1) == 0) {
        char shown[32];
        byn_mem_size_text(shown, sizeof shown, fallback);
        byn_stdio_binary();
        fprintf(stderr, "bayan: BAYAN_MAX_MEMORY=%s is not a size; using %s\n", text, shown);
        fflush(stderr);
    }
    return limit;
}

void byn_mem_bake(int64_t bytes) {
    byn_atomic_store(&byn_mem_baked, bytes);
}

void byn_mem_set_limit(int64_t bytes) {
    if (bytes < 0) {
        char msg[96];
        int len = snprintf(msg, sizeof msg, "`Memory.setLimit`: %lld is not a size", (long long)bytes);
        if (len < 0) len = 0;
        if ((size_t)len >= sizeof msg) len = (int)sizeof msg - 1;
        byn_panic_str((byn_str){(const uint8_t*)msg, (int64_t)len}, NULL, 0);
    }
    byn_atomic_store(&byn_mem_by_call, 1);
    byn_atomic_store(&byn_mem_limit, bytes);
    /* This thread checks at its next allocation; the others within their step. */
    byn_mem_step = 0;
}

int64_t byn_mem_get_limit(void) {
    return byn_mem_limit_now();
}

#if defined(__linux__) && !defined(__wasm__)
/* The kB number after `name` in /proc/self/status text `s`, else -1. */
static int64_t byn_mem_status_kb(const char* s, const char* name) {
    for (; *s; s++) {
        size_t k = 0;
        while (name[k] && s[k] == name[k]) k++;
        if (name[k]) continue;
        s += k;
        while (*s == ' ' || *s == '\t') s++;
        if (*s < '0' || *s > '9') return -1;
        int64_t n = 0;
        for (; *s >= '0' && *s <= '9' && n < INT64_MAX / 1024 / 10; s++) n = n * 10 + (*s - '0');
        return n;
    }
    return -1;
}
#endif

/* The process footprint in bytes, else -1 (no way to read it here, or the read failed). Allocates nothing. */
static int64_t byn_mem_footprint(void) {
#if defined(__APPLE__)
    task_vm_info_data_t info;
    mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
    if (task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&info, &count) != KERN_SUCCESS) return -1;
    return (int64_t)info.phys_footprint;
#elif defined(__linux__) && !defined(__wasm__)
    char buf[4096];
    int fd = open("/proc/self/status", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    size_t len = 0;
    while (len < sizeof buf - 1) {
        ssize_t n = read(fd, buf + len, sizeof buf - 1 - len);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        len += (size_t)n;
    }
    close(fd);
    buf[len] = 0;
    int64_t rss = byn_mem_status_kb(buf, "\nVmRSS:");
    int64_t swap = byn_mem_status_kb(buf, "\nVmSwap:");
    if (rss < 0) return -1;
    return (rss + (swap > 0 ? swap : 0)) * 1024;
#elif defined(_WIN32)
    PROCESS_MEMORY_COUNTERS_EX c;
    memset(&c, 0, sizeof c);
    c.cb = sizeof c;
    if (!K32GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&c, sizeof c)) return -1;
    return (int64_t)c.PrivateUsage;
#else
    return -1;
#endif
}

static BYN_NORETURN void byn_mem_exceeded(int64_t held, int64_t limit) {
    const int64_t gib = (int64_t)1 << 30;
    const int64_t mib = (int64_t)1 << 20;
    char shown[64];
    const char* given = getenv("BAYAN_MAX_MEMORY");
    bool by_call = byn_atomic_load(&byn_mem_by_call) != 0;
    bool ok;
    if (!by_call && given && *given && byn_mem_parse(given, &ok) == limit && ok) snprintf(shown, sizeof shown, "%s", given);
    else if (limit % gib == 0) snprintf(shown, sizeof shown, "%lld GB", (long long)(limit / gib));
    else if (limit % mib == 0) snprintf(shown, sizeof shown, "%lld MB", (long long)(limit / mib));
    else snprintf(shown, sizeof shown, "%.1f GB", (double)limit / (double)gib);
    char msg[256];
    int len = snprintf(msg, sizeof msg, "memory limit exceeded: this process holds %.1f GB, the limit is %s (%s)",
                       (double)held / (double)gib, shown,
                       by_call ? "set by Memory.setLimit" : "set BAYAN_MAX_MEMORY, e.g. 16G, or 0 for no limit");
    if (len < 0) len = 0;
    if ((size_t)len >= sizeof msg) len = (int)sizeof msg - 1;
    byn_atomic_store(&byn_mem_limit, limit > INT64_MAX - BYN_MEM_RAISE ? INT64_MAX : limit + BYN_MEM_RAISE);
    byn_panic_str((byn_str){(const uint8_t*)msg, (int64_t)len}, NULL, 0);
}

/* Reads the limit and the footprint and panics when the one passes the other; neither allocates. Not while a panic
 * runs, and not again inside itself on this thread. */
static BYN_COLD void byn_memory_check(void) {
    if (byn_mem_checking || byn_panicking) return;
    byn_mem_checking = true;
    byn_mem_count = 0;
    int64_t limit = byn_mem_limit_now();
    if (limit == 0) {
        /* Still looked at every step, so a later `Memory.setLimit` reaches every thread. */
        byn_mem_step = BYN_MEM_STEP;
        byn_mem_checking = false;
        return;
    }
    byn_mem_step = limit / 16 < BYN_MEM_STEP ? limit / 16 : BYN_MEM_STEP;
    int64_t held = byn_mem_footprint();
    byn_mem_checking = false;
    if (held > limit) byn_mem_exceeded(held, limit);
}

static inline void byn_mem_note(int64_t bytes) {
    byn_mem_count += bytes;
    if (BYN_UNLIKELY(byn_mem_count > byn_mem_step)) byn_memory_check();
}

static void* byn_general_resize(byn_alloc* self, void* old, int64_t old_size, int64_t new_size) {
    (void)self;
    (void)old_size;
#ifdef BYN_ALLOC_STATS
    byn_stats_hook();
    byn_atomic_add_relaxed(&byn_stats_alloc_calls, 1);
    byn_atomic_add_relaxed(&byn_stats_alloc_bytes, new_size);
    if (old) byn_stats_live_add(-byn_stats_block_size(old));
#endif
    /* Checked before realloc: a panic after it would leave the caller holding the freed `old`. */
    byn_mem_note(new_size);
    void* p = realloc(old, (size_t)new_size);
    if (!p) byn_panic("out of memory", NULL, 0);
#ifdef BYN_ALLOC_STATS
    byn_stats_live_add(byn_stats_block_size(p));
#endif
    return p;
}

byn_alloc byn_general = {byn_general_resize};
#ifndef BYN_FIBER_THREAD
_Thread_local byn_alloc* byn_context = &byn_general;
#endif

void byn_release(byn_alloc* from, void* p) {
    if (from != &byn_general) return;
#ifdef BYN_ALLOC_STATS
    if (p) byn_atomic_add_relaxed(&byn_stats_live, -byn_stats_block_size(p));
#endif
    free(p);
}

typedef struct byn_rel_item {
    byn_rel_fn fn;
    size_t size;
} byn_rel_item;

/* The largest value set aside: a `List` is 32 bytes, a `Map` 80, a box 8. */
#define BYN_REL_MAX 128

bool byn_rel_defer(byn_rel* w, byn_rel_fn fn, const void* v, size_t size) {
    if (size > BYN_REL_MAX) return false;
    size_t need = w->len + size + sizeof(byn_rel_item);
    if (need > w->cap) {
        /* Not from General: a release must not panic on the memory limit. */
        size_t cap = w->cap ? w->cap * 2 : 1024;
        unsigned char* items = realloc(w->items, cap);
        if (!items) return false;
        w->items = items;
        w->cap = cap;
    }
    byn_rel_item item = {fn, size};
    memcpy(w->items + w->len, v, size);
    memcpy(w->items + w->len + size, &item, sizeof item);
    w->len = need;
    return true;
}

void byn_rel_drain(byn_rel* w) {
    while (w->len > 0) {
        byn_rel_item item;
        union {
            int64_t align;
            void* pointer;
            unsigned char bytes[BYN_REL_MAX];
        } v;
        w->len -= sizeof item;
        memcpy(&item, w->items + w->len, sizeof item);
        w->len -= item.size;
        memcpy(&v, w->items + w->len, item.size);
        w->depth = 0;
        item.fn(&v, w);
    }
    free(w->items);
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

/* Fails to compile when the registry may have more slots than keys can index. */
typedef char byn_cb_slots_fit_keys[((uint64_t)BYN_CB_CAP <= ((uint64_t)1 << BYN_CB_KEY_BITS)) ? 1 : -1];

typedef struct byn_cb_slot {
    uint64_t index;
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

/* The slot table is a table of chunks: chunk k holds BYN_CB_CHUNK0 << k slots, so the chunks double and hold
 * BYN_CB_CHUNK0 * (2^k - 1) slots before it. A chunk is allocated once, zeroed (state FREE), and never moves or is
 * freed: callers hold slot pointers while byn_cb_lock is given back. */
#define BYN_CB_CHUNK0 4096
#define BYN_CB_MAX_CHUNKS 40
static byn_cb_slot* byn_cb_chunks[BYN_CB_MAX_CHUNKS];
static int byn_cb_nchunks;
static uint64_t byn_cb_have; /* slots in the allocated chunks */
static uint64_t byn_cb_hint; /* no slot below this index is free */
static bool byn_cb_closed;
static bool byn_cb_at_exit_set;
/* Guards every slot and byn_cb_closed: workers reserve and release concurrently, and a foreign thread's call must reach
 * its panic without racing the owner. It is never held across a handler call, a handler drop or a panic. */
static byn_lock byn_cb_lock = BYN_LOCK_INIT;
/* Its address names the calling thread; it is never read. */
#ifndef BYN_FIBER_THREAD
static _Thread_local int byn_cb_thread_anchor;
#endif
#define BYN_CB_THIS_THREAD ((const void*)&byn_cb_thread_anchor)

static uint64_t byn_cb_key_index(void* key) { return (uint64_t)(uintptr_t)key >> BYN_CB_KEY_BITS; }
static uint64_t byn_cb_key_gen(void* key) { return (uint64_t)(uintptr_t)key & BYN_CB_GEN_MAX; }
uint64_t byn_cb_index_of(void* key) { return byn_cb_key_index(key); }

static void* byn_cb_make_key(uint64_t index, uint64_t gen) {
    return (void*)(uintptr_t)((index << BYN_CB_KEY_BITS) | gen);
}

/* The slot a key names, or NULL for a key that cannot name one (out of range, or generation 0, which no slot has once
 * reserved). The slot may hold another generation: callers compare. */
static byn_cb_slot* byn_cb_slot_at(uint64_t index) {
    if (index >= byn_cb_have) return NULL;
    uint64_t q = index / BYN_CB_CHUNK0 + 1;
    int k = 0;
    while ((q >> (k + 1)) != 0) k++;
    return &byn_cb_chunks[k][index - (uint64_t)BYN_CB_CHUNK0 * (((uint64_t)1 << k) - 1)];
}

/* Under byn_cb_lock: the chunk table grows under it. */
static byn_cb_slot* byn_cb_slot_of(void* key) {
    if (byn_cb_key_gen(key) == 0) return NULL;
    return byn_cb_slot_at(byn_cb_key_index(key));
}

/* The generation the key's slot holds now (0 for a key that names no slot). */
uint64_t byn_cb_generation_of(void* key) {
    byn_lock_take(&byn_cb_lock);
    byn_cb_slot* s = byn_cb_slot_of(key);
    uint64_t gen = s ? s->gen : 0;
    byn_lock_give(&byn_cb_lock);
    return gen;
}

/* A key names a current registration: its slot has the same generation. Under byn_cb_lock. */
static byn_cb_slot* byn_cb_current(void* key) {
    byn_cb_slot* s = byn_cb_slot_of(key);
    return s && s->gen == byn_cb_key_gen(key) ? s : NULL;
}

/* A handler taken out of its slot, to drop once byn_cb_lock is given back. */
typedef struct byn_cb_doomed {
    void* ptr;
    void (*drop)(void* ptr);
    byn_alloc* alloc;
} byn_cb_doomed;

/* Takes the handler out of its slot (under byn_cb_lock). */
static byn_cb_doomed byn_cb_take_handler(byn_cb_slot* s) {
    byn_cb_doomed d = {s->ptr, s->drop, s->alloc};
    s->ptr = NULL;
    s->drop = NULL;
    s->alloc = NULL;
    return d;
}

/* Ends a slot's use: free, or retired once its generation has reached the maximum. Under byn_cb_lock. */
static void byn_cb_finish(byn_cb_slot* s) {
    s->state = s->gen >= BYN_CB_GEN_MAX ? BYN_CB_RETIRED : BYN_CB_FREE;
    if (s->state == BYN_CB_FREE && s->index < byn_cb_hint) byn_cb_hint = s->index;
    s->depth = 0;
    s->ptr = NULL;
    s->drop = NULL;
    s->alloc = NULL;
}

/* Drops a taken handler through its vtable, then frees it with the allocator that made it. Outside byn_cb_lock: the
 * drop may release other registrations. */
static void byn_cb_drop_handler(byn_cb_doomed d) {
    if (!d.ptr) return;
    if (d.drop) d.drop(d.ptr);
    byn_release(d.alloc, d.ptr);
}

/* Rule 20 on a normal exit: a program that leaves `main` (or a C `exit`) closes the registry before the other exit
 * hooks registered earlier. */
static void byn_cb_close_atexit(void) { byn_cb_close_at_exit(); }

void* byn_cb_reserve(byn_cb_handler h, const char* file, int line) {
    byn_lock_take(&byn_cb_lock);
    if (!byn_cb_at_exit_set) {
        byn_cb_at_exit_set = true;
        atexit(byn_cb_close_atexit);
    }
    for (uint64_t i = byn_cb_hint; i < (uint64_t)BYN_CB_CAP; i++) {
        if (i >= byn_cb_have) { /* every allocated slot is taken: add the next chunk, up to the key limit */
            uint64_t size = (uint64_t)BYN_CB_CHUNK0 << byn_cb_nchunks;
            byn_cb_slot* chunk = NULL;
            if (byn_cb_nchunks < BYN_CB_MAX_CHUNKS && byn_cb_have < (uint64_t)BYN_CB_CAP)
                chunk = (byn_cb_slot*)calloc((size_t)size, sizeof(byn_cb_slot));
            if (!chunk) break;
            byn_cb_chunks[byn_cb_nchunks++] = chunk;
            byn_cb_have += size;
        }
        byn_cb_slot* s = byn_cb_slot_at(i);
        if (s->state != BYN_CB_FREE) continue;
        byn_cb_hint = i + 1;
        s->index = i;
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
        void* key = byn_cb_make_key(i, s->gen);
        byn_lock_give(&byn_cb_lock);
        return key;
    }
    byn_cb_hint = byn_cb_have;
    byn_lock_give(&byn_cb_lock);
    byn_panic("callback registry full", file, line);
}

void byn_cb_release(void* key) {
    byn_cb_doomed d = {NULL, NULL, NULL};
    byn_lock_take(&byn_cb_lock);
    byn_cb_slot* s = byn_cb_current(key);
    if (s) { /* rule 10: a stale key does nothing, in every build mode */
        s->gen++;
        if (s->state == BYN_CB_TOMBSTONE) { /* the handler was dropped when it became a tombstone */
            byn_cb_finish(s);
        } else if (s->depth > 0) {
            s->state = BYN_CB_DRAINING; /* rule 14: the drop waits for the outermost return */
        } else {
            d = byn_cb_take_handler(s);
            byn_cb_finish(s);
        }
    }
    byn_lock_give(&byn_cb_lock);
    byn_cb_drop_handler(d);
}

bool byn_cb_begin_close(void* key) {
    byn_lock_take(&byn_cb_lock);
    byn_cb_slot* s = byn_cb_current(key);
    bool ok = s && (s->state == BYN_CB_LIVE || s->state == BYN_CB_CLOSING);
    if (ok) s->state = BYN_CB_CLOSING;
    byn_lock_give(&byn_cb_lock);
    return ok;
}

bool byn_cb_tombstone(void* key) {
    byn_cb_doomed d = {NULL, NULL, NULL};
    byn_lock_take(&byn_cb_lock);
    byn_cb_slot* s = byn_cb_current(key);
    bool ok = s && s->state == BYN_CB_CLOSING;
    if (ok && s->depth > 0) { /* the call in progress is the one C makes: release at its return (rule 11) */
        s->gen++;
        s->state = BYN_CB_DRAINING;
    } else if (ok) {
        d = byn_cb_take_handler(s);
        s->state = BYN_CB_TOMBSTONE;
    }
    byn_lock_give(&byn_cb_lock);
    byn_cb_drop_handler(d);
    return ok;
}

bool byn_cb_enter(void* key, bool ref_this, void** handler, const char* file, int line) {
    byn_lock_take(&byn_cb_lock);
    const char* refused = NULL;
    bool entered = false;
    byn_cb_slot* s = byn_cb_slot_of(key);
    /* Misuse is checked before the closed registry short-circuits, so it panics during shutdown too. */
    if (s && s->state == BYN_CB_TOMBSTONE && s->gen == byn_cb_key_gen(key)) {
        if (!byn_cb_closed) {
            /* rule 13: C's one call. The key goes stale, and the slot is free for reuse. */
            s->gen++;
            byn_cb_finish(s);
        }
    } else if (!s || s->gen != byn_cb_key_gen(key)) {
        refused = "callback on a released registration";
    } else if (s->thread != BYN_CB_THIS_THREAD) {
        refused = "callback on a foreign thread";
    } else if (byn_cb_closed) {
        /* rule 13: registry closed */
    } else if (ref_this && s->depth > 0) {
        refused = "callback re-entered";
    } else {
        s->depth++;
        *handler = s->ptr;
        entered = true;
    }
    byn_lock_give(&byn_cb_lock);
    if (refused) byn_panic(refused, file, line);
    return entered;
}

void byn_cb_exit(void* key) {
    byn_cb_doomed d = {NULL, NULL, NULL};
    byn_lock_take(&byn_cb_lock);
    byn_cb_slot* s = byn_cb_slot_of(key);
    /* The key's generation: current, or one behind a slot released while this call was in progress (DRAINING). */
    bool mine = s && (s->gen == byn_cb_key_gen(key) || (s->state == BYN_CB_DRAINING && s->gen == byn_cb_key_gen(key) + 1));
    if (mine && s->depth > 0 && --s->depth == 0 && s->state == BYN_CB_DRAINING) {
        d = byn_cb_take_handler(s);
        byn_cb_finish(s);
    }
    byn_lock_give(&byn_cb_lock);
    byn_cb_drop_handler(d);
}

/* Reports each live or closing slot that is not permanent, and each tombstone; returns the leaks. Under byn_cb_lock. */
static int byn_cb_report(void) {
    int leaks = 0;
    for (uint64_t i = 0; i < byn_cb_have; i++) {
        byn_cb_slot* s = byn_cb_slot_at(i);
        const char* where_file = s->file ? s->file : "?";
        if ((s->state == BYN_CB_LIVE || s->state == BYN_CB_CLOSING) && !s->permanent) {
            fprintf(stderr, "callback leak: reserved at %s:%d\n", where_file, s->line);
            leaks++;
        } else if (s->state == BYN_CB_TOMBSTONE) {
            fprintf(stderr, "callback tombstone: reserved at %s:%d\n", where_file, s->line);
        }
    }
    return leaks;
}

/* Closes the registry once; `report` lists what is left. Returns the leaks reported. */
static int byn_cb_close(bool report) {
    byn_lock_take(&byn_cb_lock);
    int leaks = 0;
    if (!byn_cb_closed) { /* once: a panic's resume calls it for each handler it runs */
        byn_cb_closed = true;
        if (report) leaks = byn_cb_report();
    }
    byn_lock_give(&byn_cb_lock);
    return leaks;
}

void byn_cb_close_at_exit(void) {
#ifdef BYN_DEBUG
    (void)byn_cb_close(true);
#else
    (void)byn_cb_close(false);
#endif
}

int byn_cb_close_test(void) { return byn_cb_close(true); }

byn_cb_state byn_cb_state_of(void* key) {
    byn_lock_take(&byn_cb_lock);
    byn_cb_slot* s = byn_cb_slot_of(key);
    byn_cb_state state = s ? s->state : BYN_CB_FREE;
    byn_lock_give(&byn_cb_lock);
    return state;
}

int64_t byn_cb_depth_of(void* key) {
    byn_lock_take(&byn_cb_lock);
    byn_cb_slot* s = byn_cb_slot_of(key);
    int64_t depth = s ? s->depth : 0;
    byn_lock_give(&byn_cb_lock);
    return depth;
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
        byn_mem_note((int64_t)sizeof(byn_chunk) + size);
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

byn_text byn_text_copy(byn_str s, byn_alloc* to) {
    return (byn_text){(const uint8_t*)byn_copy_bytes(s.ptr, s.len, to), s.len, to};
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

bool byn_float_parse(byn_str s, bool single, double* out) { return byn_fp_parse(s, single, out); }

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

byn_writer byn_strbuf_sized(int64_t n, byn_alloc* alloc) {
    byn_writer w = byn_strbuf_grow(alloc);
    if (n <= 0) return w;
    if (n >= BYN_STRBUF_MAX) byn_panic("out of memory", NULL, 0);
    w.buf = (uint8_t*)alloc->resize(alloc, NULL, 0, n + 1);
    w.buf[n] = 0;
    w.cap = n;
    w.mode = BYN_WRITE_OWN;
    return w;
}

byn_writer byn_strbuf_copy(byn_writer w, byn_alloc* to) {
    byn_writer r = byn_strbuf_sized(w.len, to);
    if (w.len > 0) memcpy(r.buf, w.buf, (size_t)w.len);
    r.len = w.len;
    return r;
}

byn_text byn_strbuf_to_text(byn_writer* w, byn_alloc* to) {
    if (w->mode == BYN_WRITE_OWN && w->buf && !byn_strbuf_viewed(w)
        && (w->alloc == to || w->alloc == &byn_general)) {
        if (w->len == 0) {
            byn_strbuf_release(w);
            w->buf = NULL;
            w->cap = 0;
            w->len = 0;
            w->mode = BYN_WRITE_GROW;
            return (byn_text){NULL, 0, to};
        }
#ifdef BYN_DEBUG
        byn_own_release(w->buf);
#endif
        byn_text t = {w->buf, w->len, w->alloc};
        w->buf = NULL;
        w->cap = 0;
        w->len = 0;
        w->mode = BYN_WRITE_GROW;
        return t;
    }
    return byn_text_copy((byn_str){w->buf, w->len}, to);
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

/* The memory-limit check panics, and a panic inside byn_sym_lock leaves the lock held: a `defer panicking` body or
 * another fiber of this thread that interns would then wait forever. The check is held off while the lock is held
 * and runs at the next allocation outside it. */
static bool byn_sym_enter(void) {
    byn_lock_take(&byn_sym_lock);
    bool was = byn_mem_checking;
    byn_mem_checking = true;
    return was;
}

static void byn_sym_leave(bool was) {
    byn_mem_checking = was;
    byn_lock_give(&byn_sym_lock);
}

void byn_sym_init(const byn_str* lits, uint32_t n) {
    bool was = byn_sym_enter();
    for (uint32_t i = 0; i < n; i++) byn_sym_add(lits[i], byn_hash_bytes(lits[i].ptr, lits[i].len));
    byn_sym_leave(was);
}

byn_sym byn_sym_intern(byn_str s) {
    uint64_t hash = byn_hash_bytes(s.ptr, s.len);
    bool was = byn_sym_enter();
    if (byn_sym_cap > 0) {
        uint64_t mask = (uint64_t)byn_sym_cap * 2 - 1;
        for (uint64_t i = hash & mask; byn_sym_index[i] != UINT32_MAX; i = (i + 1) & mask) {
            uint32_t id = byn_sym_index[i];
            if (byn_sym_hashes[id] == hash && byn_str_eq(byn_sym_texts[id], s)) {
                byn_sym_leave(was);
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
    byn_sym_leave(was);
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

/* The array `byn_args` made and its count, freed at exit (after `main` has returned and its workers stopped). */
static byn_str* byn_args_made;
static int byn_args_count;

static void byn_args_free(void) {
#ifdef _WIN32
    /* each argument was converted from UTF-16 into its own block */
    for (int i = 0; i < byn_args_count; i++) free((void*)byn_args_made[i].ptr);
#else
    (void)byn_args_count; /* the arguments point into `argv` */
#endif
    free(byn_args_made);
    byn_args_made = NULL;
}

/* Records `args` (`n` of them) for `byn_args_free`; the first call registers it. */
static byn_str* byn_args_keep(byn_str* args, int n) {
    if (!byn_args_made) atexit(byn_args_free);
    byn_args_made = args;
    byn_args_count = n;
    return args;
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
    return byn_args_keep(args, n);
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
    return byn_args_keep(args, n);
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

/* Opens a UTF-8 path, `mode` "rb" or "wb"; NULL with errno set on failure. On POSIX the descriptor is close-on-exec from
 * the start, so a program that another thread starts meanwhile is not given it. */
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
    int fd = open(cpath, mode[0] == 'r' ? O_RDONLY | O_CLOEXEC : O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
    free(cpath);
    if (fd < 0) return NULL;
    FILE* f = fdopen(fd, mode);
    if (!f) {
        int e = errno;
        close(fd);
        errno = e;
    }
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
        errno = 0;
        size_t got = fread(buf + n, 1, (size_t)(cap - n), f);
        n += (int64_t)got;
        if (got == 0) break;
    }
    bool failed = ferror(f) != 0;
    int e = failed ? errno : 0;
    if (fclose(f) != 0 && !failed) failed = true, e = errno;
    if (failed) {
        byn_release(alloc, buf);
        return byn_io_error(e);
    }
    *ptr = buf;
    *len = n;
    return 0;
}

/* The `n` bytes read into `p` as a text. An empty text has no owner to free its buffer, so it gets none. */
static void byn_text_read(uint8_t* p, int64_t n, byn_str* out, byn_alloc* alloc) {
    if (n == 0) byn_release(alloc, p), p = NULL;
    if (out) *out = (byn_str){p, n};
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
    byn_text_read(p, n, out, alloc);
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
    byn_text_read(p, n, out, alloc);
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
    errno = 0;
    size_t put = len > 0 ? fwrite(ptr, 1, (size_t)len, f) : 0;
    bool failed = (int64_t)put != len;
    int e = failed ? errno : 0;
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
    byn_mem_note(grown);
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
    /* Plan 006 W1: reject an interior NUL instead of silently truncating the variable name at `\0`. */
    if (name.len > 0 && memchr(name.ptr, 0, (size_t)name.len)) return false;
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
    /* A name with `=` is never found (interior NUL already rejected above). */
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

static void byn_list_dir_free(byn_str* names, int64_t n, byn_alloc* alloc) {
    for (int64_t i = 0; i < n; i++) byn_release(alloc, (void*)names[i].ptr);
    byn_release(alloc, names);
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
        DWORD e = GetLastError();
        free(wpath);
        return byn_win_error(e);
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
    DWORD find_err = h == INVALID_HANDLE_VALUE ? GetLastError() : 0;
    free(pattern);
    if (h == INVALID_HANDLE_VALUE) {
        if (find_err != ERROR_FILE_NOT_FOUND) return byn_win_error(find_err);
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
        if (err != 0) {
            byn_list_dir_free(names, n, alloc);
            return err;
        }
        if (e != ERROR_NO_MORE_FILES) {
            byn_list_dir_free(names, n, alloc);
            return byn_win_error(e);
        }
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
            byn_list_dir_free(names, n, alloc);
            return BYN_IO_INVALID_UTF8;
        }
    }
    closedir(d);
    if (e != 0) {
        byn_list_dir_free(names, n, alloc);
        return byn_io_error(e);
    }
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

/* A handle to `path`, a file or a directory, opened for `access`; INVALID_HANDLE_VALUE, with the error kept for GetLastError, on failure.
   `self`: a link itself, not what it points to. */
static HANDLE byn_fs_handle_of(byn_str path, DWORD access, bool self) {
    wchar_t* w = byn_wide(path.ptr, path.len);
    HANDLE h = CreateFileW(w, access, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | (self ? FILE_FLAG_OPEN_REPARSE_POINT : 0), NULL);
    DWORD e = h == INVALID_HANDLE_VALUE ? GetLastError() : 0;
    free(w);
    if (h == INVALID_HANDLE_VALUE) SetLastError(e);
    return h;
}

static HANDLE byn_fs_handle(byn_str path, DWORD access) {
    return byn_fs_handle_of(path, access, false);
}

/* Closes `h`: `r`, or the close's error when `r` is 0 and the close fails. */
static uint32_t byn_fs_close(HANDLE h, uint32_t r) {
    if (!CloseHandle(h) && r == 0) return byn_win_error(GetLastError());
    return r;
}
#endif

#ifdef _WIN32
/* Whether `wfrom` and `wto` name the same directory entry (same file/dir object, not two distinct hard links). */
static bool byn_fs_same_win_entry(const wchar_t* wfrom, const wchar_t* wto, bool* is_dir) {
    HANDLE hf = CreateFileW(wfrom, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
                            FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (hf == INVALID_HANDLE_VALUE) return false;
    HANDLE ht = CreateFileW(wto, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
                            FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (ht == INVALID_HANDLE_VALUE) {
        CloseHandle(hf);
        return false;
    }
    BY_HANDLE_FILE_INFORMATION ifrom, ito;
    BOOL okf = GetFileInformationByHandle(hf, &ifrom);
    BOOL okt = GetFileInformationByHandle(ht, &ito);
    CloseHandle(hf);
    CloseHandle(ht);
    if (!okf || !okt) return false;
    if (ifrom.dwVolumeSerialNumber != ito.dwVolumeSerialNumber || ifrom.nFileIndexHigh != ito.nFileIndexHigh ||
        ifrom.nFileIndexLow != ito.nFileIndexLow)
        return false;
    *is_dir = (ifrom.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    if (*is_dir || ifrom.nNumberOfLinks <= 1) return true;
    return CompareStringOrdinal(wfrom, -1, wto, -1, TRUE) == CSTR_EQUAL;
}
#elif defined(__linux__) && defined(SYS_renameat2)
/* Splits `p` (trailing slashes trimmed, except root) into parent directory slice and basename slice. */
static void byn_fs_split_parent(const char* p, const char** dir, size_t* dir_len, const char** base, size_t* base_len) {
    size_t n = strlen(p);
    while (n > 1 && p[n - 1] == '/') n--;
    size_t slash = n;
    while (slash > 0 && p[slash - 1] != '/') slash--;
    if (slash == 0) {
        *dir = ".";
        *dir_len = 1;
        *base = p;
        *base_len = n;
    } else if (slash == 1) {
        *dir = "/";
        *dir_len = 1;
        *base = p + 1;
        *base_len = n - 1;
    } else {
        *dir = p;
        *dir_len = slash - 1;
        *base = p + slash;
        *base_len = n - slash;
    }
}

/* Whether `from` and `to` name the same directory entry (Q1423): identical inode, and either no other hard links
 * exist (covers case-only rename on a case-insensitive mount) or both resolve to the same parent dir and basename. */
static bool byn_fs_same_entry(const char* from, const char* to, bool* same_name) {
    *same_name = false;
    struct stat sf, st;
    if (lstat(from, &sf) != 0 || lstat(to, &st) != 0) return false;
    if (sf.st_dev != st.st_dev || sf.st_ino != st.st_ino) return false;
    const char *df, *bf, *dt, *bt;
    size_t dfl, bfl, dtl, btl;
    byn_fs_split_parent(from, &df, &dfl, &bf, &bfl);
    byn_fs_split_parent(to, &dt, &dtl, &bt, &btl);
    bool same_parent = false;
    char* pdf = (char*)malloc(dfl + 1);
    char* pdt = (char*)malloc(dtl + 1);
    if (pdf && pdt) {
        memcpy(pdf, df, dfl);
        pdf[dfl] = 0;
        memcpy(pdt, dt, dtl);
        pdt[dtl] = 0;
        struct stat spf, spt;
        if (stat(pdf, &spf) == 0 && stat(pdt, &spt) == 0 && spf.st_dev == spt.st_dev && spf.st_ino == spt.st_ino)
            same_parent = true;
    }
    free(pdf);
    free(pdt);
    *same_name = same_parent && bfl == btl && memcmp(bf, bt, bfl) == 0;
    if (*same_name) return true;
    return same_parent && ((sf.st_mode & S_IFMT) == S_IFDIR || sf.st_nlink <= 1);
}
#endif

uint32_t byn_fs_rename(byn_str path, byn_str dest) {
    if (byn_has_nul(path) || byn_has_nul(dest)) return BYN_IO_INVALID_INPUT;
#ifdef _WIN32
    wchar_t* wfrom = byn_wide(path.ptr, path.len);
    wchar_t* wto = byn_wide(dest.ptr, dest.len);
    BOOL ok = MoveFileExW(wfrom, wto, MOVEFILE_REPLACE_EXISTING);
    DWORD e = ok ? 0 : GetLastError();
    bool same = false;
    bool is_dir = false;
    if (!ok && e == ERROR_ACCESS_DENIED) same = byn_fs_same_win_entry(wfrom, wto, &is_dir);
    free(wfrom);
    free(wto);
    if (ok || same) return 0;
    if (e == ERROR_ALREADY_EXISTS || e == ERROR_FILE_EXISTS || e == ERROR_DIR_NOT_EMPTY) return BYN_IO_ALREADY_EXISTS;
    if (e == ERROR_ACCESS_DENIED) {
        /* MoveFileExW does not replace a directory; it fails access denied when `dest` is one. */
        wchar_t* wd = byn_wide(dest.ptr, dest.len);
        DWORD a = GetFileAttributesW(wd);
        free(wd);
        if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY)) return BYN_IO_ALREADY_EXISTS;
    }
    return e == ERROR_NOT_SAME_DEVICE ? BYN_IO_CROSS_DEVICE : byn_win_error(e);
#else
    char* from = byn_cstr(path);
    char* to = byn_cstr(dest);
    int rc = rename(from, to);
    int e = rc == 0 ? 0 : errno;
    free(from);
    free(to);
    if (rc == 0) return 0;
    if (e == EEXIST || e == ENOTEMPTY) return BYN_IO_ALREADY_EXISTS;
    return e == EXDEV ? BYN_IO_CROSS_DEVICE : byn_io_error(e);
#endif
}

uint32_t byn_fs_rename_to(byn_str path, byn_str dest, bool replacing) {
    if (replacing) return byn_fs_rename(path, dest);
    if (byn_has_nul(path) || byn_has_nul(dest)) return BYN_IO_INVALID_INPUT;
#ifdef _WIN32
    /* No MOVEFILE_REPLACE_EXISTING: the file system itself refuses an existing `dest`, a file or a directory. */
    wchar_t* wfrom = byn_wide(path.ptr, path.len);
    wchar_t* wto = byn_wide(dest.ptr, dest.len);
    BOOL ok = MoveFileExW(wfrom, wto, 0);
    DWORD e = ok ? 0 : GetLastError();
    if (!ok && (e == ERROR_ALREADY_EXISTS || e == ERROR_FILE_EXISTS || e == ERROR_ACCESS_DENIED)) {
        bool is_dir = false;
        if (byn_fs_same_win_entry(wfrom, wto, &is_dir)) {
            if (is_dir) {
                ok = TRUE;
                e = 0;
            } else {
                ok = MoveFileExW(wfrom, wto, MOVEFILE_REPLACE_EXISTING);
                e = ok ? 0 : GetLastError();
            }
        }
    }
    free(wfrom);
    free(wto);
    if (ok) return 0;
    if (e == ERROR_ALREADY_EXISTS || e == ERROR_FILE_EXISTS) return BYN_IO_ALREADY_EXISTS;
    return e == ERROR_NOT_SAME_DEVICE ? BYN_IO_CROSS_DEVICE : byn_win_error(e);
#else
    char* from = byn_cstr(path);
    char* to = byn_cstr(dest);
    int rc = -1;
    int e = ENOTSUP;
#ifdef __APPLE__
    rc = renameatx_np(AT_FDCWD, from, AT_FDCWD, to, RENAME_EXCL);
    e = rc == 0 ? 0 : errno;
#elif defined(__linux__) && defined(SYS_renameat2)
    /* The system call itself: glibc before 2.28 and older musl have no renameat2. The flag is RENAME_NOREPLACE. */
    rc = (int)syscall(SYS_renameat2, AT_FDCWD, from, AT_FDCWD, to, 1u);
    e = rc == 0 ? 0 : errno;
    if (rc != 0 && e == EEXIST) {
        bool same_name = false;
        if (byn_fs_same_entry(from, to, &same_name)) {
            if (same_name) {
                rc = 0;
                e = 0;
            } else {
                rc = rename(from, to);
                e = rc == 0 ? 0 : errno;
            }
        }
    }
    /* EINVAL is a file system without the flag, and also a directory moved into itself, which stays EINVAL as on macOS
     * when the paths show it; ENOSYS is a kernel before 3.15. */
    size_t held = strlen(from);
    int inside = held > 0 && strlen(to) >= held && memcmp(from, to, held) == 0 && (to[held] == '/' || from[held - 1] == '/');
    if ((e == EINVAL && !inside) || e == ENOSYS) e = ENOTSUP;
#endif
    free(from);
    free(to);
    if (rc == 0) return 0;
    if (e == EEXIST || e == ENOTEMPTY) return BYN_IO_ALREADY_EXISTS;
    if (e == ENOTSUP || e == EOPNOTSUPP) return BYN_IO_UNSUPPORTED;
    return e == EXDEV ? BYN_IO_CROSS_DEVICE : byn_io_error(e);
#endif
}

uint32_t byn_fs_swap(byn_str path, byn_str other) {
    if (byn_has_nul(path) || byn_has_nul(other)) return BYN_IO_INVALID_INPUT;
#ifdef _WIN32
    return BYN_IO_UNSUPPORTED;
#else
    char* a = byn_cstr(path);
    char* b = byn_cstr(other);
    int rc = -1;
    int e = ENOTSUP;
#ifdef __APPLE__
    rc = renameatx_np(AT_FDCWD, a, AT_FDCWD, b, RENAME_SWAP);
    e = rc == 0 ? 0 : errno;
#elif defined(__linux__) && defined(SYS_renameat2)
    /* RENAME_EXCHANGE = 2u. */
    rc = (int)syscall(SYS_renameat2, AT_FDCWD, a, AT_FDCWD, b, 2u);
    e = rc == 0 ? 0 : errno;
    if (e == EINVAL || e == ENOSYS) e = ENOTSUP;
#endif
    free(a);
    free(b);
    if (rc == 0) return 0;
    if (e == ENOTSUP || e == EOPNOTSUPP) return BYN_IO_UNSUPPORTED;
    return e == EXDEV ? BYN_IO_CROSS_DEVICE : byn_io_error(e);
#endif
}

uint32_t byn_fs_case_rule(byn_str dir, int32_t* out) {
    if (byn_has_nul(dir)) return BYN_IO_INVALID_INPUT;
#ifdef _WIN32
    wchar_t* w = byn_wide(dir.ptr, dir.len);
    HANDLE h = CreateFileW(
        w,
        FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        NULL,
        OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS,
        NULL
    );
    DWORD e = h == INVALID_HANDLE_VALUE ? GetLastError() : 0;
    free(w);
    if (h == INVALID_HANDLE_VALUE) return byn_win_error(e);
    int32_t rule = BYN_CASE_UNKNOWN;
    /* FileCaseSensitiveInfo = 23, FILE_CS_FLAG_CASE_SENSITIVE_DIR = 0x1 (Windows 10 1803+). */
    struct { ULONG Flags; } info = {0};
    if (GetFileInformationByHandleEx(h, (FILE_INFO_BY_HANDLE_CLASS)23, &info, (DWORD)sizeof(info))) {
        rule = (info.Flags & 0x1u) ? BYN_CASE_SENSITIVE : BYN_CASE_INSENSITIVE;
    }
    CloseHandle(h);
    if (out) *out = rule;
    return 0;
#elif defined(__APPLE__)
    char* c = byn_cstr(dir);
    struct stat st;
    if (stat(c, &st) != 0) {
        int e = errno;
        free(c);
        return byn_io_error(e);
    }
    errno = 0;
    long v = pathconf(c, _PC_CASE_SENSITIVE);
    int e = errno;
    free(c);
    int32_t rule = BYN_CASE_UNKNOWN;
    if (v > 0) rule = BYN_CASE_SENSITIVE;
    else if (v == 0) rule = BYN_CASE_INSENSITIVE;
    else if (e != 0 && e != EINVAL && e != ENOTSUP && e != EOPNOTSUPP) return byn_io_error(e);
    if (out) *out = rule;
    return 0;
#elif defined(__linux__)
    char* c = byn_cstr(dir);
    int fd;
    do fd = open(c, O_RDONLY | O_CLOEXEC);
    while (fd < 0 && errno == EINTR);
    int e = fd < 0 ? errno : 0;
    free(c);
    if (fd < 0) return byn_io_error(e);
    int flags = 0;
    int rc = ioctl(fd, BYN_FS_IOC_GETFLAGS, &flags);
    e = rc == 0 ? 0 : errno;
    close(fd);
    int32_t rule = BYN_CASE_UNKNOWN;
    if (rc == 0) {
        rule = (flags & FS_CASEFOLD_FL) ? BYN_CASE_INSENSITIVE : BYN_CASE_SENSITIVE;
    } else if (e != ENOTTY && e != EOPNOTSUPP && e != ENOSYS && e != EINVAL) {
        return byn_io_error(e);
    }
    if (out) *out = rule;
    return 0;
#else
    char* c = byn_cstr(dir);
    struct stat st;
    int rc = stat(c, &st);
    int e = rc == 0 ? 0 : errno;
    free(c);
    if (rc != 0) return byn_io_error(e);
    if (out) *out = BYN_CASE_UNKNOWN;
    return 0;
#endif
}

uint32_t byn_fs_clone(byn_str path, byn_str dest) {
    if (byn_has_nul(path) || byn_has_nul(dest)) return BYN_IO_INVALID_INPUT;
#ifdef __APPLE__
    /* Through an open file, so what was checked is what is cloned. O_NONBLOCK: a fifo does not wait for a writer. */
    char* from = byn_cstr(path);
    int fd;
    do fd = open(from, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
    while (fd < 0 && errno == EINTR);
    int e = fd < 0 ? errno : 0;
    free(from);
    if (fd < 0) return byn_io_error(e);
    struct stat st;
    if (fstat(fd, &st) != 0) {
        e = errno;
        close(fd);
        return byn_io_error(e);
    }
    if (!S_ISREG(st.st_mode)) {
        close(fd);
        return S_ISDIR(st.st_mode) ? BYN_IO_IS_DIRECTORY : BYN_IO_INVALID_INPUT;
    }
    char* to = byn_cstr(dest);
    int rc = fclonefileat(fd, AT_FDCWD, to, 0);
    e = rc == 0 ? 0 : errno;
    free(to);
    close(fd);
    if (rc == 0) return 0;
    if (e == EEXIST) return BYN_IO_ALREADY_EXISTS;
    if (e == ENOTSUP) return BYN_IO_UNSUPPORTED;
    return e == EXDEV ? BYN_IO_CROSS_DEVICE : byn_io_error(e);
#else
    return BYN_IO_UNSUPPORTED;
#endif
}

uint32_t byn_fs_sync_directory(byn_str path) {
    if (byn_has_nul(path)) return BYN_IO_INVALID_INPUT;
#ifdef _WIN32
    /* Nothing to flush: Windows has no call that flushes one directory (FlushFileBuffers needs a handle open for writing,
       which a directory handle is not), and NTFS writes a rename to its journal, so after a crash it is there whole or not
       at all. The path is still checked, so a wrong one fails here as it does on POSIX. */
    wchar_t* w = byn_wide(path.ptr, path.len);
    DWORD attrs = GetFileAttributesW(w);
    DWORD e = attrs == INVALID_FILE_ATTRIBUTES ? GetLastError() : 0;
    free(w);
    if (attrs == INVALID_FILE_ATTRIBUTES) return byn_win_error(e);
    return (attrs & FILE_ATTRIBUTE_DIRECTORY) ? 0 : BYN_IO_NOT_A_DIRECTORY;
#else
    char* c = byn_cstr(path);
    int fd;
    do fd = open(c, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    while (fd < 0 && errno == EINTR);
    int e = fd < 0 ? errno : 0;
    free(c);
    if (fd < 0) return byn_io_error(e);
    int rc;
    do rc = fsync(fd);
    while (rc != 0 && errno == EINTR);
    e = rc != 0 ? errno : 0;
    close(fd);
    if (rc == 0) return 0;
    /* A file system that cannot flush a directory answers EINVAL. */
    return e == EINVAL || e == ENOTSUP ? BYN_IO_UNSUPPORTED : byn_io_error(e);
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
    } else if (S_ISREG(dst.st_mode) && ftruncate(out, 0) != 0) {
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
    if (e == 0 && S_ISREG(dst.st_mode) && fchmod(out, st->st_mode & 07777) != 0) e = errno;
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

#ifndef _WIN32
/* Seconds and nanoseconds since 1970 as nanoseconds, saturated at the int64 range (past the years 1677 and 2262). */
static inline int64_t byn_ns_from_parts(int64_t sec, int64_t nsec) {
    if (sec > INT64_MAX / 1000000000) return INT64_MAX;
    if (sec < INT64_MIN / 1000000000) return INT64_MIN;
    int64_t base = sec * 1000000000;
    if (nsec > 0 && base > INT64_MAX - nsec) return INT64_MAX;
    if (nsec < 0 && base < INT64_MIN - nsec) return INT64_MIN;
    return base + nsec;
}
#endif

/* Built off Windows only for a test that defines BYN_RT_WIN_TEST before including bayan-rt.c (runtime/tests/file-bounds.c). */
#if defined(_WIN32) || defined(BYN_RT_WIN_TEST)
/* A FILETIME (100 ns ticks since 1601) as nanoseconds since 1970, saturated at the int64 range (1677 to 2262). */
static inline int64_t byn_ns_from_filetime(uint64_t ticks) {
    const uint64_t epoch = 116444736000000000u;
    /* The difference is taken in uint64 (no signed overflow), then clamped. */
    if (ticks >= epoch) {
        uint64_t since = ticks - epoch;
        if (since > (uint64_t)(INT64_MAX / 100)) return INT64_MAX;
        return (int64_t)since * 100;
    }
    uint64_t before = epoch - ticks;
    if (before > (uint64_t)(INT64_MAX / 100)) return INT64_MIN;
    return -(int64_t)before * 100;
}
#endif

uint32_t byn_fs_modified(byn_str path, byn_time* out) {
    if (byn_has_nul(path)) return BYN_IO_INVALID_INPUT;
#ifdef _WIN32
    HANDLE h = byn_fs_handle(path, FILE_READ_ATTRIBUTES);
    if (h == INVALID_HANDLE_VALUE) return byn_win_error(GetLastError());
    FILETIME ft;
    if (!GetFileTime(h, NULL, NULL, &ft)) return byn_fs_close(h, byn_win_error(GetLastError()));
    uint32_t r = byn_fs_close(h, 0);
    if (r == 0 && out) out->nanos = byn_ns_from_filetime(((uint64_t)ft.dwHighDateTime << 32) | ft.dwLowDateTime);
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
    if (out) out->nanos = byn_ns_from_parts(sec, nsec);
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

/* ── Fs.entries ──────────────────────────────────────────────────────────── */

static void byn_fs_entries_free(byn_fs_entry* items, int64_t n, byn_alloc* alloc) {
    for (int64_t i = 0; i < n; i++) byn_release(alloc, (void*)items[i].name.ptr);
    byn_release(alloc, items);
}

static int byn_fs_entry_order(const void* a, const void* b) {
    return byn_str_order(&((const byn_fs_entry*)a)->name, &((const byn_fs_entry*)b)->name);
}

/* Appends an entry with a copy of `name` from `alloc`; false if the name is not UTF-8. */
static bool byn_fs_entries_add(byn_fs_entry** ptr, int64_t* len, int64_t* cap, const char* name, int64_t n, byn_fs_entry e, byn_alloc* alloc) {
    if (!byn_utf8_valid((const uint8_t*)name, n)) return false;
    byn_list_reserve((void**)ptr, cap, *len + 1, (int64_t)sizeof(byn_fs_entry), alloc);
    e.name = byn_str_copy((byn_str){(const uint8_t*)name, n}, alloc);
    (*ptr)[(*len)++] = e;
    return true;
}

/* A byte count as an i64: a count past INT64_MAX saturates there instead of wrapping negative. */
static int64_t byn_fs_size_i64(uint64_t size) {
    return size > (uint64_t)INT64_MAX ? INT64_MAX : (int64_t)size;
}

/* An entry's kind from its Windows attributes and, for a reparse point, its tag (WIN32_FIND_DATAW.dwReserved0). Only
   a symbolic link (IO_REPARSE_TAG_SYMLINK) or a junction (IO_REPARSE_TAG_MOUNT_POINT) is a link; an AF_UNIX socket
   and the WSL fifo, character and block device tags are `.other`, as POSIX reports them; any other reparse point (a
   cloud placeholder, a deduplicated file) is the file or folder its attributes name. The values are the Windows
   headers', so a test that defines BYN_RT_WIN_TEST before including bayan-rt.c builds it on any system. */
#if defined(_WIN32) || defined(BYN_RT_WIN_TEST)
static int32_t byn_fs_win_entry_kind(uint32_t attrs, uint32_t tag) {
    if (attrs & 0x400u /* FILE_ATTRIBUTE_REPARSE_POINT */) {
        if (tag == 0xA000000Cu /* SYMLINK */ || tag == 0xA0000003u /* MOUNT_POINT */) return BYN_FS_ENTRY_SYMLINK;
        if (tag == 0x80000023u /* AF_UNIX */ || tag == 0x80000024u /* LX_FIFO */ || tag == 0x80000025u /* LX_CHR */
            || tag == 0x80000026u /* LX_BLK */)
            return BYN_FS_ENTRY_OTHER;
    }
    if (attrs & 0x10u /* FILE_ATTRIBUTE_DIRECTORY */) return BYN_FS_ENTRY_DIRECTORY;
    if (attrs & 0x40u /* FILE_ATTRIBUTE_DEVICE */) return BYN_FS_ENTRY_OTHER;
    return BYN_FS_ENTRY_FILE;
}
#endif

#ifdef _WIN32
/* The folder `path` names, made full with GetFullPathNameW as .NET's `Directory.EnumerateFileSystemEntries` does: a
   relative path joins the working directory, and a drive-relative one joins that drive's working directory, so `C:`
   is the folder `C:.` names, not `C:\`. A full path that, with the `\*` the search adds, would reach MAX_PATH gets
   `\\?\` (`\\?\UNC\` for `\\server\share`); a path already `\\?\` or `\\.\` is used as given. Returns
   the folder (from malloc) with room for 2 more units, its length in `*wn`; NULL with `*err` set if the path cannot be
   made full. */
static wchar_t* byn_fs_entries_folder(byn_str path, size_t* wn, uint32_t* err) {
    wchar_t* w = byn_wide(path.ptr, path.len);
    if (w[0] == L'\\' && w[1] == L'\\' && (w[2] == L'?' || w[2] == L'.') && w[3] == L'\\') {
        size_t n = wcslen(w);
        wchar_t* out = (wchar_t*)malloc(sizeof(wchar_t) * (n + 3));
        if (!out) byn_panic("out of memory", NULL, 0);
        memcpy(out, w, sizeof(wchar_t) * (n + 1));
        free(w);
        *wn = n;
        return out;
    }
    DWORD need = w[0] ? GetFullPathNameW(w, 0, NULL, NULL) : 0;
    if (need == 0) {
        DWORD e = w[0] ? GetLastError() : ERROR_PATH_NOT_FOUND;
        free(w);
        *err = byn_win_error(e);
        return NULL;
    }
    /* Room for the `\\?\UNC\` prefix (6 more units than the `\\` it replaces), `\*` and the NUL. */
    wchar_t* out = (wchar_t*)malloc(sizeof(wchar_t) * ((size_t)need + 9));
    if (!out) byn_panic("out of memory", NULL, 0);
    DWORD got = GetFullPathNameW(w, need, out + 6, NULL);
    DWORD e = GetLastError();
    free(w);
    if (got == 0 || got >= need) {
        free(out);
        *err = got == 0 ? byn_win_error(e) : BYN_IO_OTHER;
        return NULL;
    }
    wchar_t* full = out + 6;
    size_t n = got;
    if (n + 2 >= MAX_PATH) {
        if (n >= 2 && full[0] == L'\\' && full[1] == L'\\') {
            memcpy(out, L"\\\\?\\UNC", sizeof(wchar_t) * 7); /* the second `\\` of `\\server` follows */
            memmove(out + 7, full + 1, sizeof(wchar_t) * n);
            n += 6;
        } else {
            memcpy(out, L"\\\\?\\", sizeof(wchar_t) * 4);
            memmove(out + 4, full, sizeof(wchar_t) * (n + 1));
            n += 4;
        }
    } else {
        memmove(out, full, sizeof(wchar_t) * (n + 1));
    }
    *wn = n;
    return out;
}
#endif

#ifdef __APPLE__
#define BYN_UF_HIDDEN 0x00008000u /* <sys/stat.h> UF_HIDDEN, which _POSIX_C_SOURCE hides */
#endif

#ifndef _WIN32
/* Reads the entry `name` of the open folder `dfd` itself, not a link's target: 0 or an errno. */
static int byn_fs_entry_stat(int dfd, const char* name, byn_fs_entry* out) {
    struct stat st;
    if (fstatat(dfd, name, &st, AT_SYMLINK_NOFOLLOW) != 0) return errno;
    byn_fs_entry entry = {0};
    if (S_ISLNK(st.st_mode)) {
        entry.kind = BYN_FS_ENTRY_SYMLINK;
    } else if (S_ISDIR(st.st_mode)) {
        entry.kind = BYN_FS_ENTRY_DIRECTORY;
    } else if (S_ISREG(st.st_mode)) {
        entry.kind = BYN_FS_ENTRY_FILE;
        entry.size = st.st_size < 0 ? 0 : byn_fs_size_i64((uint64_t)st.st_size);
    } else {
        entry.kind = BYN_FS_ENTRY_OTHER;
    }
#ifdef __APPLE__
    entry.modified = byn_ns_from_parts(st.st_mtime, st.st_mtimensec);
    entry.hidden = (st.st_flags & BYN_UF_HIDDEN) != 0;
#else
    entry.modified = byn_ns_from_parts(st.st_mtim.tv_sec, st.st_mtim.tv_nsec);
#endif
    *out = entry;
    return 0;
}

/* What reading a folder adds to: the entries so far, and why it stopped. */
typedef struct {
    byn_fs_entry* items;
    int64_t n, cap;
    byn_alloc* alloc;
    bool invalid; /* a name that is not UTF-8 */
} byn_fs_listing;

/* Every entry of `d`, one fstatat per name: 0, or an errno (with `l->invalid`, any value but 0). */
static int byn_fs_entries_each(DIR* d, int dfd, byn_fs_listing* l) {
    for (;;) {
        errno = 0;
        struct dirent* ent = readdir(d);
        if (!ent) return errno;
        const char* name = ent->d_name;
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
        byn_fs_entry entry;
        int e = byn_fs_entry_stat(dfd, name, &entry);
        /* An entry removed since readdir named it is left out. */
        if (e == ENOENT) continue;
        if (e != 0) return e;
        entry.hidden = entry.hidden || name[0] == '.';
        if (!byn_fs_entries_add(&l->items, &l->n, &l->cap, name, (int64_t)strlen(name), entry, l->alloc)) {
            l->invalid = true;
            return EILSEQ;
        }
    }
}

#ifdef __APPLE__
#define BYN_FS_BULK_BUFFER 65536
/* Reads the `n` bytes at `*p` into `to` and steps over them; false when fewer are left before `stop`. */
static bool byn_fs_bulk_take(const char** p, const char* stop, void* to, size_t n) {
    if ((size_t)(stop - *p) < n) return false;
    memcpy(to, *p, n);
    *p += n;
    return true;
}

/* Every entry of the open folder `dfd`, many per system call with getattrlistbulk, as byn_fs_entries_each gives them. The call
   answers for the folder's own record of a name, which for three kinds of entry is not what fstatat reads: a mount point (the
   covered folder, not the mounted one), a trigger that mounts when looked at, and a firmlink. Those, an entry whose attributes
   could not be read, and one the file system did not answer in full, are read with fstatat. 0 or an errno; ENOTSUP when the file
   system has no such call, EIO when a record does not hold what it says it does. */
static int byn_fs_entries_bulk(int dfd, byn_fs_listing* l) {
    /* From <sys/vnode.h> (VREG, VDIR, VLNK) and <sys/stat.h> (SF_FIRMLINK), which _POSIX_C_SOURCE hides. */
    enum { VNODE_FILE = 1, VNODE_DIRECTORY = 2, VNODE_LINK = 5 };
    const uint32_t firmlink = 0x00800000u;
    const uint32_t common = BYN_ATTR_NAME | BYN_ATTR_OBJTYPE | BYN_ATTR_MODTIME | BYN_ATTR_FLAGS;
    byn_attr_list want = {5, 0, {BYN_ATTR_RETURNED | BYN_ATTR_ERROR | common, 0, BYN_ATTR_DIR_MOUNT, BYN_ATTR_FILE_LENGTH, 0}};
    char* buffer = (char*)malloc(BYN_FS_BULK_BUFFER);
    if (!buffer) byn_panic("out of memory", NULL, 0);
    int e = 0;
    for (;;) {
        int count;
        do count = getattrlistbulk(dfd, &want, buffer, BYN_FS_BULK_BUFFER, 0);
        while (count < 0 && errno == EINTR);
        if (count < 0) e = errno;
        if (count <= 0) break;
        const char *record = buffer, *end = buffer + BYN_FS_BULK_BUFFER;
        for (int i = 0; i < count && e == 0; i++) {
            /* The attributes asked for and returned follow each other in bit order, each on a 4-byte boundary. */
            uint32_t length = 0;
            const char* p = record;
            byn_attr_set got = {0};
            if (!byn_fs_bulk_take(&p, end, &length, sizeof length) || length < sizeof length + sizeof got
                || length > (size_t)(end - record)) {
                e = EIO;
                break;
            }
            const char* stop = record + length;
            byn_fs_bulk_take(&p, stop, &got, sizeof got);
            uint32_t failed = 0;
            bool held = !(got.common & BYN_ATTR_ERROR) || byn_fs_bulk_take(&p, stop, &failed, sizeof failed);
            if (!(got.common & BYN_ATTR_NAME)) {
                e = failed != 0 ? (int)failed : EIO;
                break;
            }
            /* An attrreference_t: where the name's bytes are, from here, and their count with the NUL. */
            struct { int32_t offset; uint32_t length; } at = {0, 0};
            const char* base = p;
            held = held && byn_fs_bulk_take(&p, stop, &at, sizeof at);
            uint32_t type = 0, flags = 0, mount = 0;
            struct timespec modified = {0, 0};
            off_t size = 0;
            if (got.common & BYN_ATTR_OBJTYPE) held = held && byn_fs_bulk_take(&p, stop, &type, sizeof type);
            if (got.common & BYN_ATTR_MODTIME) held = held && byn_fs_bulk_take(&p, stop, &modified, sizeof modified);
            if (got.common & BYN_ATTR_FLAGS) held = held && byn_fs_bulk_take(&p, stop, &flags, sizeof flags);
            if (got.dir & BYN_ATTR_DIR_MOUNT) held = held && byn_fs_bulk_take(&p, stop, &mount, sizeof mount);
            if (got.file & BYN_ATTR_FILE_LENGTH) held = held && byn_fs_bulk_take(&p, stop, &size, sizeof size);
            if (!held || at.offset < 0 || at.offset >= stop - base || at.length > (size_t)(stop - base - at.offset)
                || !memchr(base + at.offset, 0, at.length)) {
                e = EIO;
                break;
            }
            const char* name = base + at.offset;
            record += length;
            if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
            byn_fs_entry entry = {0};
            bool whole = failed == 0 && (got.common & common) == common && (flags & firmlink) == 0
                && (type != VNODE_FILE || (got.file & BYN_ATTR_FILE_LENGTH))
                && (type != VNODE_DIRECTORY || ((got.dir & BYN_ATTR_DIR_MOUNT) && mount == 0));
            if (whole) {
                entry.kind = type == VNODE_FILE ? BYN_FS_ENTRY_FILE
                    : type == VNODE_DIRECTORY ? BYN_FS_ENTRY_DIRECTORY
                    : type == VNODE_LINK ? BYN_FS_ENTRY_SYMLINK : BYN_FS_ENTRY_OTHER;
                if (type == VNODE_FILE && size > 0) entry.size = byn_fs_size_i64((uint64_t)size);
                entry.modified = byn_ns_from_parts(modified.tv_sec, modified.tv_nsec);
                entry.hidden = (flags & BYN_UF_HIDDEN) != 0;
            } else {
                int one = byn_fs_entry_stat(dfd, name, &entry);
                /* Removed since the folder named it. */
                if (one == ENOENT) continue;
                if (one != 0) {
                    e = one;
                    break;
                }
            }
            entry.hidden = entry.hidden || name[0] == '.';
            if (!byn_fs_entries_add(&l->items, &l->n, &l->cap, name, (int64_t)strlen(name), entry, l->alloc)) {
                l->invalid = true;
                e = EILSEQ;
            }
        }
        if (e != 0) break;
    }
    free(buffer);
    return e;
}
#endif
#endif

uint32_t byn_fs_entries(byn_str path, byn_fs_entry** ptr, int64_t* len, byn_alloc* alloc) {
    byn_fs_entry* items = NULL;
    int64_t n = 0;
    if (byn_has_nul(path)) return BYN_IO_INVALID_INPUT;
#ifdef _WIN32
    int64_t cap = 0;
    size_t wn = 0;
    uint32_t ferr = 0;
    wchar_t* pattern = byn_fs_entries_folder(path, &wn, &ferr);
    if (!pattern) return ferr;
    DWORD attrs = GetFileAttributesW(pattern);
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        DWORD e = GetLastError();
        free(pattern);
        return byn_win_error(e);
    }
    if (!(attrs & FILE_ATTRIBUTE_DIRECTORY)) {
        free(pattern);
        return BYN_IO_NOT_A_DIRECTORY;
    }
    if (wn > 0 && pattern[wn - 1] != L'\\' && pattern[wn - 1] != L'/') pattern[wn++] = L'\\';
    pattern[wn++] = L'*';
    pattern[wn] = 0;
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
            byn_fs_entry e = {0};
            DWORD a = fd.dwFileAttributes;
            /* dwReserved0 holds the reparse tag when the entry is a reparse point. */
            e.kind = byn_fs_win_entry_kind((uint32_t)a, (a & FILE_ATTRIBUTE_REPARSE_POINT) ? (uint32_t)fd.dwReserved0 : 0);
            if (e.kind == BYN_FS_ENTRY_FILE) e.size = byn_fs_size_i64(((uint64_t)fd.nFileSizeHigh << 32) | fd.nFileSizeLow);
            e.modified = byn_ns_from_filetime(((uint64_t)fd.ftLastWriteTime.dwHighDateTime << 32) | fd.ftLastWriteTime.dwLowDateTime);
            e.hidden = (a & FILE_ATTRIBUTE_HIDDEN) != 0;
            if (un <= 0 || !byn_fs_entries_add(&items, &n, &cap, name, un - 1, e, alloc)) {
                err = BYN_IO_INVALID_UTF8;
                break;
            }
        } while (FindNextFileW(h, &fd));
        DWORD e = GetLastError();
        FindClose(h);
        if (err != 0) {
            byn_fs_entries_free(items, n, alloc);
            return err;
        }
        if (e != ERROR_NO_MORE_FILES) {
            byn_fs_entries_free(items, n, alloc);
            return byn_win_error(e);
        }
    }
#else
    char* cpath = byn_cstr(path);
    DIR* d = opendir(cpath);
    int e = errno;
    free(cpath);
    if (!d) return byn_io_error(e);
    /* Each entry is read through the open folder: no joined path to build, to outgrow PATH_MAX or to name another
       folder if a component of `path` is replaced while the list is read. */
    int dfd = dirfd(d);
    if (dfd < 0) {
        e = errno;
        closedir(d);
        return byn_io_error(e);
    }
    byn_fs_listing l = {NULL, 0, 0, alloc, false};
#ifdef __APPLE__
    e = byn_fs_entries_bulk(dfd, &l);
    if (e == ENOTSUP) {
        /* Only this answer, "the file system has no bulk call", takes the other road; any other error is the result. */
        byn_fs_entries_free(l.items, l.n, alloc);
        l = (byn_fs_listing){NULL, 0, 0, alloc, false};
        rewinddir(d);
        e = byn_fs_entries_each(d, dfd, &l);
    }
#else
    e = byn_fs_entries_each(d, dfd, &l);
#endif
    closedir(d);
    if (e != 0) {
        byn_fs_entries_free(l.items, l.n, alloc);
        return l.invalid ? BYN_IO_INVALID_UTF8 : byn_io_error(e);
    }
    items = l.items;
    n = l.n;
#endif
    if (n > 1) qsort(items, (size_t)n, sizeof(byn_fs_entry), byn_fs_entry_order);
    *ptr = items;
    *len = n;
    return 0;
}

/* ── Links and Fs.info ───────────────────────────────────────────────────── */

#if defined(_WIN32) || defined(BYN_RT_WIN_TEST)
/* A path's `FileKind` on Windows, from what byn_fs_win_entry_kind reads. */
static int32_t byn_fs_win_file_kind(uint32_t attrs, uint32_t tag) {
    switch (byn_fs_win_entry_kind(attrs, tag)) {
    case BYN_FS_ENTRY_FILE: return BYN_FS_FILE;
    case BYN_FS_ENTRY_DIRECTORY: return BYN_FS_DIRECTORY;
    case BYN_FS_ENTRY_SYMLINK: return BYN_FS_SYMLINK;
    default: break;
    }
    if (attrs & 0x400u /* FILE_ATTRIBUTE_REPARSE_POINT */) {
        if (tag == 0x80000023u /* AF_UNIX */) return BYN_FS_SOCKET;
        if (tag == 0x80000024u /* LX_FIFO */) return BYN_FS_FIFO;
        if (tag == 0x80000025u /* LX_CHR */) return BYN_FS_CHARACTER_DEVICE;
        if (tag == 0x80000026u /* LX_BLK */) return BYN_FS_BLOCK_DEVICE;
    }
    return BYN_FS_OTHER;
}

static uint32_t byn_fs_le(const uint8_t* p, int n) {
    uint32_t v = 0;
    for (int i = n - 1; i >= 0; i--) v = (v << 8) | p[i];
    return v;
}

/* The target in a REPARSE_DATA_BUFFER of `n` bytes, a symbolic link's or a junction's, as UTF-16 units into `out` (room for
   n / 2 units): the substitute name, an absolute one without the NT prefix (`\??\C:\x` is `C:\x`, `\??\UNC\server\share` is
   `\\server\share`, `\??\Volume{…}` is `\\?\Volume{…}`). The count, or -1 for another kind of reparse point or a buffer that
   does not hold what it says. */
static int64_t byn_fs_win_link_target(const uint8_t* b, size_t n, uint16_t* out) {
    if (n < 16) return -1;
    uint32_t tag = byn_fs_le(b, 4);
    bool link = tag == 0xA000000Cu;
    if (!link && tag != 0xA0000003u) return -1;
    size_t base = link ? 20 : 16; /* a symbolic link has a flags word before its names */
    size_t offset = byn_fs_le(b + 8, 2), bytes = byn_fs_le(b + 10, 2);
    if (bytes % 2 != 0 || base + offset + bytes > n) return -1;
    bool relative = link && (byn_fs_le(b + 16, 4) & 1u) != 0; /* SYMLINK_FLAG_RELATIVE */
    const uint8_t* p = b + base + offset;
    size_t units = bytes / 2, at = 0;
#define BYN_UNIT(i) byn_fs_le(p + 2 * (i), 2)
    if (!relative && units >= 4 && BYN_UNIT(0) == '\\' && BYN_UNIT(1) == '?' && BYN_UNIT(2) == '?' && BYN_UNIT(3) == '\\') {
        bool unc = units >= 8 && BYN_UNIT(4) == 'U' && BYN_UNIT(5) == 'N' && BYN_UNIT(6) == 'C' && BYN_UNIT(7) == '\\';
        bool drive = units >= 6 && BYN_UNIT(5) == ':';
        size_t skip = unc ? 8 : 4;
        const char* prefix = unc ? "\\\\" : drive ? "" : "\\\\?\\";
        for (; *prefix; prefix++) out[at++] = (uint16_t)*prefix;
        p += 2 * skip;
        units -= skip;
    }
    for (size_t i = 0; i < units; i++) out[at++] = (uint16_t)BYN_UNIT(i);
#undef BYN_UNIT
    return (int64_t)at;
}
#endif

uint32_t byn_fs_read_link(byn_str path, byn_str* out, byn_alloc* alloc) {
    if (byn_has_nul(path)) return BYN_IO_INVALID_INPUT;
#ifdef _WIN32
    HANDLE h = byn_fs_handle_of(path, FILE_READ_ATTRIBUTES, true);
    if (h == INVALID_HANDLE_VALUE) return byn_win_error(GetLastError());
    enum { LIMIT = 16384 }; /* MAXIMUM_REPARSE_DATA_BUFFER_SIZE */
    uint8_t* raw = (uint8_t*)malloc(LIMIT);
    uint16_t* units = (uint16_t*)malloc(LIMIT);
    if (!raw || !units) byn_panic("out of memory", NULL, 0);
    DWORD got = 0;
    uint32_t r = 0;
    int64_t n = -1;
    if (!DeviceIoControl(h, 0x000900A8 /* FSCTL_GET_REPARSE_POINT */, NULL, 0, raw, LIMIT, &got, NULL)) {
        DWORD e = GetLastError();
        r = e == 4390 /* ERROR_NOT_A_REPARSE_POINT */ ? BYN_IO_INVALID_INPUT : byn_win_error(e);
    } else {
        n = byn_fs_win_link_target(raw, got, units);
        if (n < 0) r = BYN_IO_INVALID_INPUT;
    }
    r = byn_fs_close(h, r);
    int un = r == 0 && n > 0 ? WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, (const wchar_t*)units, (int)n, NULL, 0, NULL, NULL) : 0;
    if (r == 0 && n > 0 && un <= 0) r = BYN_IO_INVALID_UTF8;
    char* s = un > 0 ? (char*)malloc((size_t)un) : NULL;
    if (un > 0 && !s) byn_panic("out of memory", NULL, 0);
    if (un > 0) WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, (const wchar_t*)units, (int)n, s, un, NULL, NULL);
    if (r == 0 && out) *out = byn_str_copy((byn_str){(const uint8_t*)s, un}, alloc);
    free(s);
    free(units);
    free(raw);
    return r;
#else
    char* c = byn_cstr(path);
    size_t cap = 256;
    for (;;) {
        char* target = (char*)malloc(cap);
        if (!target) byn_panic("out of memory", NULL, 0);
        ssize_t n = readlink(c, target, cap);
        int e = n < 0 ? errno : 0;
        if (n >= 0 && (size_t)n == cap) { /* it may be cut short */
            free(target);
            cap *= 2;
            continue;
        }
        free(c);
        uint32_t r = 0;
        if (n < 0) r = e == EINVAL ? BYN_IO_INVALID_INPUT : byn_io_error(e);
        else if (!byn_utf8_valid((const uint8_t*)target, (int64_t)n)) r = BYN_IO_INVALID_UTF8;
        else if (out) *out = byn_str_copy((byn_str){(const uint8_t*)target, (int64_t)n}, alloc);
        free(target);
        return r;
    }
#endif
}

uint32_t byn_fs_symlink(byn_str path, byn_str target) {
    if (byn_has_nul(path) || byn_has_nul(target)) return BYN_IO_INVALID_INPUT;
#ifdef _WIN32
    if (target.len == 0) return BYN_IO_NOT_FOUND; /* as POSIX symlink(2) */
    wchar_t* wpath = byn_wide(path.ptr, path.len);
    wchar_t* wtarget = byn_wide(target.ptr, target.len);
    /* `/` is not a separator inside a link. */
    for (wchar_t* p = wtarget; *p; p++)
        if (*p == L'/') *p = L'\\';
    /* Windows keeps in the link whether it leads to a file or a folder, so the target is looked at: a relative one from the
       link's own folder. One that does not exist makes a file link. */
    size_t pn = wcslen(wpath), tn = wcslen(wtarget), folder = 0;
    bool whole = wtarget[0] == L'\\' || (wtarget[0] && wtarget[1] == L':');
    if (!whole)
        for (size_t i = 0; i < pn; i++)
            if (wpath[i] == L'\\' || wpath[i] == L'/' || (i == 1 && wpath[i] == L':')) folder = i + 1;
    wchar_t* full = (wchar_t*)malloc(sizeof(wchar_t) * (folder + tn + 1));
    if (!full) byn_panic("out of memory", NULL, 0);
    memcpy(full, wpath, sizeof(wchar_t) * folder);
    memcpy(full + folder, wtarget, sizeof(wchar_t) * (tn + 1));
    DWORD attrs = GetFileAttributesW(full);
    free(full);
    DWORD flags = 0x2; /* SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE: enough in developer mode */
    if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY)) flags |= 0x1; /* SYMBOLIC_LINK_FLAG_DIRECTORY */
    BOOL ok = CreateSymbolicLinkW(wpath, wtarget, flags) != 0;
    DWORD e = ok ? 0 : GetLastError();
    free(wpath);
    free(wtarget);
    if (ok) return 0;
    if (e == ERROR_ALREADY_EXISTS || e == ERROR_FILE_EXISTS) return BYN_IO_ALREADY_EXISTS;
    if (e == ERROR_PRIVILEGE_NOT_HELD) return BYN_IO_PERMISSION_DENIED;
    /* A file system without links, such as FAT. */
    return e == ERROR_INVALID_FUNCTION || e == ERROR_NOT_SUPPORTED ? BYN_IO_UNSUPPORTED : byn_win_error(e);
#else
    char* cpath = byn_cstr(path);
    char* ctarget = byn_cstr(target);
    int rc = symlink(ctarget, cpath);
    int e = rc == 0 ? 0 : errno;
    free(cpath);
    free(ctarget);
    if (rc == 0) return 0;
    if (e == EEXIST) return BYN_IO_ALREADY_EXISTS;
    return e == ENOTSUP ? BYN_IO_UNSUPPORTED : byn_io_error(e);
#endif
}

uint32_t byn_fs_info_of(byn_str path, bool follow, byn_fs_info* out) {
    if (byn_has_nul(path)) return BYN_IO_INVALID_INPUT;
    byn_fs_info info = {0};
#ifdef _WIN32
    /* The path itself first. Only a link is followed: a socket or another reparse point is read as it is, since opening
       through it can fail (AF_UNIX) or fetch a cloud file. */
    HANDLE h = byn_fs_handle_of(path, FILE_READ_ATTRIBUTES, true);
    if (h == INVALID_HANDLE_VALUE) return byn_win_error(GetLastError());
    BY_HANDLE_FILE_INFORMATION b;
    for (;;) {
        if (!GetFileInformationByHandle(h, &b)) return byn_fs_close(h, byn_win_error(GetLastError()));
        FILE_ATTRIBUTE_TAG_INFO t = {0};
        if ((b.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)
            && !GetFileInformationByHandleEx(h, FileAttributeTagInfo, &t, sizeof t))
            return byn_fs_close(h, byn_win_error(GetLastError()));
        info.kind = byn_fs_win_file_kind(b.dwFileAttributes, t.ReparseTag);
        if (!follow || info.kind != BYN_FS_SYMLINK) break;
        follow = false;
        uint32_t closed = byn_fs_close(h, 0);
        if (closed != 0) return closed;
        h = byn_fs_handle_of(path, FILE_READ_ATTRIBUTES, false);
        if (h == INVALID_HANDLE_VALUE) return byn_win_error(GetLastError());
    }
    FILE_BASIC_INFO times;
    if (!GetFileInformationByHandleEx(h, FileBasicInfo, &times, sizeof times)) return byn_fs_close(h, byn_win_error(GetLastError()));
    uint32_t r = byn_fs_close(h, 0);
    if (r != 0) return r;
    if (info.kind == BYN_FS_FILE) info.size = byn_fs_size_i64(((uint64_t)b.nFileSizeHigh << 32) | b.nFileSizeLow);
    info.modified = byn_ns_from_filetime((uint64_t)times.LastWriteTime.QuadPart);
    info.accessed = byn_ns_from_filetime((uint64_t)times.LastAccessTime.QuadPart);
    /* 0 is a time the file system does not keep. */
    info.has_changed = times.ChangeTime.QuadPart != 0;
    if (info.has_changed) info.changed = byn_ns_from_filetime((uint64_t)times.ChangeTime.QuadPart);
    info.has_created = times.CreationTime.QuadPart != 0;
    if (info.has_created) info.created = byn_ns_from_filetime((uint64_t)times.CreationTime.QuadPart);
    info.device = b.dwVolumeSerialNumber;
    info.file = ((uint64_t)b.nFileIndexHigh << 32) | b.nFileIndexLow;
#else
    char* c = byn_cstr(path);
    struct stat st;
    int rc = follow ? stat(c, &st) : lstat(c, &st);
    int e = rc == 0 ? 0 : errno;
    free(c);
    if (rc != 0) return byn_io_error(e);
    switch (st.st_mode & S_IFMT) {
    case S_IFREG: info.kind = BYN_FS_FILE; break;
    case S_IFDIR: info.kind = BYN_FS_DIRECTORY; break;
    case S_IFLNK: info.kind = BYN_FS_SYMLINK; break;
    case S_IFIFO: info.kind = BYN_FS_FIFO; break;
    case S_IFSOCK: info.kind = BYN_FS_SOCKET; break;
    case S_IFCHR: info.kind = BYN_FS_CHARACTER_DEVICE; break;
    case S_IFBLK: info.kind = BYN_FS_BLOCK_DEVICE; break;
    default: info.kind = BYN_FS_OTHER; break;
    }
    if (info.kind == BYN_FS_FILE && st.st_size > 0) info.size = byn_fs_size_i64((uint64_t)st.st_size);
#ifdef __APPLE__
    info.modified = byn_ns_from_parts(st.st_mtime, st.st_mtimensec);
    info.accessed = byn_ns_from_parts(st.st_atime, st.st_atimensec);
    info.changed = byn_ns_from_parts(st.st_ctime, st.st_ctimensec);
    /* 0 is a creation time the file system does not keep. */
    info.has_created = st.st_birthtime != 0 || st.st_birthtimensec != 0;
    if (info.has_created) info.created = byn_ns_from_parts(st.st_birthtime, st.st_birthtimensec);
#else
    info.modified = byn_ns_from_parts(st.st_mtim.tv_sec, st.st_mtim.tv_nsec);
    info.accessed = byn_ns_from_parts(st.st_atim.tv_sec, st.st_atim.tv_nsec);
    info.changed = byn_ns_from_parts(st.st_ctim.tv_sec, st.st_ctim.tv_nsec);
#endif
    info.has_changed = true;
    info.has_mode = true;
    info.mode = (uint32_t)st.st_mode & 07777u;
    info.device = (uint64_t)st.st_dev;
    info.file = (uint64_t)st.st_ino;
#endif
    if (out) *out = info;
    return 0;
}

/* ── Extended attributes ─────────────────────────────────────────────────── */

#if defined(__APPLE__) || defined(__linux__)
/* The errno for "no such attribute", and the calls without the arguments only macOS has; each follows a link at `path`. */
#ifdef __APPLE__
#define BYN_NO_XATTR ENOATTR
#define BYN_XATTR_GET(path, name, value, size) getxattr(path, name, value, size, 0, 0)
#define BYN_XATTR_SET(path, name, value, size) setxattr(path, name, value, size, 0, 0)
#define BYN_XATTR_LIST(path, names, size) listxattr(path, names, size, 0)
#define BYN_XATTR_REMOVE(path, name) removexattr(path, name, 0)
#else
#define BYN_NO_XATTR ENODATA
#define BYN_XATTR_GET(path, name, value, size) getxattr(path, name, value, size)
#define BYN_XATTR_SET(path, name, value, size) setxattr(path, name, value, size, 0)
#define BYN_XATTR_LIST(path, names, size) listxattr(path, names, size)
#define BYN_XATTR_REMOVE(path, name) removexattr(path, name)
#endif

static uint32_t byn_xattr_error(int e) {
    return e == ENOTSUP || e == EOPNOTSUPP ? BYN_IO_UNSUPPORTED : byn_io_error(e);
}

/* The value of `name`, or with `name` NULL the list of names, each ending in NUL, into `*out` from malloc: its length, or -1 with
   errno set. Asked for the size and then read, again if it grew in between. */
static ssize_t byn_xattr_read(const char* path, const char* name, char** out) {
    for (;;) {
        ssize_t size = name ? BYN_XATTR_GET(path, name, NULL, 0) : BYN_XATTR_LIST(path, NULL, 0);
        if (size < 0) return -1;
        char* p = (char*)malloc((size_t)size + 1);
        if (!p) byn_panic("out of memory", NULL, 0);
        /* A size of 0 would only ask again, so there is always room for one byte: a value that grew since is seen. */
        ssize_t got = name ? BYN_XATTR_GET(path, name, p, (size_t)size + 1) : BYN_XATTR_LIST(path, p, (size_t)size + 1);
        if (got >= 0) {
            *out = p;
            return got;
        }
        int e = errno;
        free(p);
        errno = e;
        if (e != ERANGE) return -1;
    }
}
#endif

uint32_t byn_fs_xattr_get(byn_str path, byn_str name, bool* has, uint8_t** ptr, int64_t* len, byn_alloc* alloc) {
    *has = false;
    *ptr = NULL;
    *len = 0;
    if (byn_has_nul(path) || byn_has_nul(name)) return BYN_IO_INVALID_INPUT;
#if defined(__APPLE__) || defined(__linux__)
    char* cpath = byn_cstr(path);
    char* cname = byn_cstr(name);
    char* value = NULL;
    ssize_t n = byn_xattr_read(cpath, cname, &value);
    int e = n < 0 ? errno : 0;
    free(cpath);
    free(cname);
    if (n < 0) return e == BYN_NO_XATTR ? 0 : byn_xattr_error(e);
    *has = true;
    *len = (int64_t)n;
    if (n > 0) {
        *ptr = (uint8_t*)alloc->resize(alloc, NULL, 0, (int64_t)n);
        memcpy(*ptr, value, (size_t)n);
    }
    free(value);
    return 0;
#else
    (void)alloc;
    return BYN_IO_UNSUPPORTED;
#endif
}

uint32_t byn_fs_xattr_set(byn_str path, byn_str name, const uint8_t* ptr, int64_t len) {
    if (byn_has_nul(path) || byn_has_nul(name)) return BYN_IO_INVALID_INPUT;
#if defined(__APPLE__) || defined(__linux__)
    char* cpath = byn_cstr(path);
    char* cname = byn_cstr(name);
    int rc = BYN_XATTR_SET(cpath, cname, len > 0 ? (const void*)ptr : "", (size_t)len);
    int e = rc == 0 ? 0 : errno;
    free(cpath);
    free(cname);
    return rc == 0 ? 0 : byn_xattr_error(e);
#else
    (void)ptr;
    (void)len;
    return BYN_IO_UNSUPPORTED;
#endif
}

uint32_t byn_fs_xattr_list(byn_str path, byn_str** ptr, int64_t* len, byn_alloc* alloc) {
    *ptr = NULL;
    *len = 0;
    if (byn_has_nul(path)) return BYN_IO_INVALID_INPUT;
#if defined(__APPLE__) || defined(__linux__)
    char* cpath = byn_cstr(path);
    char* all = NULL;
    ssize_t size = byn_xattr_read(cpath, NULL, &all);
    int e = size < 0 ? errno : 0;
    free(cpath);
    if (size < 0) return byn_xattr_error(e);
    byn_str* names = NULL;
    int64_t n = 0, cap = 0;
    for (ssize_t at = 0; at < size;) {
        int64_t length = (int64_t)strnlen(all + at, (size_t)(size - at));
        if (!byn_list_dir_add(&names, &n, &cap, all + at, length, alloc)) {
            free(all);
            byn_list_dir_free(names, n, alloc);
            return BYN_IO_INVALID_UTF8;
        }
        at += (ssize_t)length + 1;
    }
    free(all);
    if (n > 1) qsort(names, (size_t)n, sizeof(byn_str), byn_str_order);
    *ptr = names;
    *len = n;
    return 0;
#else
    (void)alloc;
    return BYN_IO_UNSUPPORTED;
#endif
}

uint32_t byn_fs_xattr_remove(byn_str path, byn_str name) {
    if (byn_has_nul(path) || byn_has_nul(name)) return BYN_IO_INVALID_INPUT;
#if defined(__APPLE__) || defined(__linux__)
    char* cpath = byn_cstr(path);
    char* cname = byn_cstr(name);
    int rc = BYN_XATTR_REMOVE(cpath, cname);
    int e = rc == 0 ? 0 : errno;
    free(cpath);
    free(cname);
    if (rc == 0) return 0;
    return e == BYN_NO_XATTR ? BYN_IO_NOT_FOUND : byn_xattr_error(e);
#else
    return BYN_IO_UNSUPPORTED;
#endif
}

/* ── File (Io.open, Io.create) ───────────────────────────────────────────── */

struct byn_file {
#ifdef _WIN32
    HANDLE h;
#else
    int fd;
#endif
    bool writable;
    bool append;
    int64_t at; /* where the next write goes (when !append) */
};

/* What byn_file_open_as does with a file that is there and one that is not. */
enum { BYN_FILE_READ, BYN_FILE_CREATE, BYN_FILE_CREATE_NEW, BYN_FILE_APPEND };

static uint32_t byn_file_open_as(byn_str path, int how, byn_file** out) {
    bool create = how != BYN_FILE_READ;
    if (byn_has_nul(path)) return BYN_IO_INVALID_INPUT;
#ifdef _WIN32
    wchar_t* w = byn_wide(path.ptr, path.len);
    DWORD access = create ? GENERIC_READ | GENERIC_WRITE : GENERIC_READ;
    DWORD disp = how == BYN_FILE_CREATE_NEW ? CREATE_NEW
               : how == BYN_FILE_APPEND     ? OPEN_ALWAYS
               : create                     ? CREATE_ALWAYS
                                            : OPEN_EXISTING;
    HANDLE h = CreateFileW(w, access, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, disp, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD e = h == INVALID_HANDLE_VALUE ? GetLastError() : 0;
    /* A directory is refused with access denied; say what it is, as POSIX does. */
    DWORD attrs = h == INVALID_HANDLE_VALUE && e == ERROR_ACCESS_DENIED ? GetFileAttributesW(w) : INVALID_FILE_ATTRIBUTES;
    free(w);
    if (h == INVALID_HANDLE_VALUE) {
        if (how == BYN_FILE_CREATE_NEW && (e == ERROR_FILE_EXISTS || e == ERROR_ALREADY_EXISTS)) return BYN_IO_ALREADY_EXISTS;
        if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY))
            return how == BYN_FILE_CREATE_NEW ? BYN_IO_ALREADY_EXISTS : BYN_IO_IS_DIRECTORY;
        return byn_win_error(e);
    }
#else
    char* c = byn_cstr(path);
    int fd;
    int flags = how == BYN_FILE_READ       ? (O_RDONLY | O_CLOEXEC)
              : how == BYN_FILE_CREATE_NEW ? (O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC)
              : how == BYN_FILE_APPEND     ? (O_RDWR | O_CREAT | O_APPEND | O_CLOEXEC)
                                           : (O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC);
    do fd = create ? open(c, flags, 0666) : open(c, flags);
    while (fd < 0 && errno == EINTR);
    int e = fd < 0 ? errno : 0;
    free(c);
    if (fd < 0 && e == EEXIST) return BYN_IO_ALREADY_EXISTS; /* only with O_EXCL */
    if (fd < 0) return e == EISDIR ? BYN_IO_IS_DIRECTORY : byn_io_error(e);
    struct stat st;
    int rc;
    do rc = fstat(fd, &st);
    while (rc != 0 && errno == EINTR);
    if (rc != 0 || (st.st_mode & S_IFMT) == S_IFDIR) {
        uint32_t r = rc != 0 ? byn_io_error(errno) : BYN_IO_IS_DIRECTORY;
        close(fd);
        return r;
    }
#endif
    byn_file* f = (byn_file*)malloc(sizeof(byn_file));
    if (!f) byn_panic("out of memory", NULL, 0);
#ifdef _WIN32
    f->h = h;
#else
    f->fd = fd;
#endif
    f->writable = create;
    f->append = how == BYN_FILE_APPEND;
    f->at = 0;
    if (out) *out = f;
    else byn_file_drop(f);
    return 0;
}

uint32_t byn_file_open(byn_str path, bool create, byn_file** out) {
    return byn_file_open_as(path, create ? BYN_FILE_CREATE : BYN_FILE_READ, out);
}

uint32_t byn_file_create(byn_str path, bool replacing, byn_file** out) {
    return byn_file_open_as(path, replacing ? BYN_FILE_CREATE : BYN_FILE_CREATE_NEW, out);
}

uint32_t byn_file_append(byn_str path, byn_file** out) {
    return byn_file_open_as(path, BYN_FILE_APPEND, out);
}

uint32_t byn_file_size(byn_file* f, int64_t* out) {
#ifdef _WIN32
    LARGE_INTEGER n;
    if (!GetFileSizeEx(f->h, &n)) return byn_win_error(GetLastError());
    if (out) *out = (int64_t)n.QuadPart;
#else
    struct stat st;
    int rc;
    do rc = fstat(f->fd, &st);
    while (rc != 0 && errno == EINTR);
    if (rc != 0) return byn_io_error(errno);
    if (out) *out = (int64_t)st.st_size;
#endif
    return 0;
}

uint32_t byn_file_read_at(byn_file* f, int64_t offset, uint8_t* ptr, int64_t len, int64_t* got) {
    int64_t n = 0;
    if (got) *got = 0;
    /* The caller traps a negative offset; one that gets here reads nothing (and INT64_MAX - offset cannot overflow). */
    if (offset < 0 || len <= 0) return offset < 0 ? BYN_IO_INVALID_INPUT : 0;
    /* No offset past INT64_MAX: the read stops there. */
    if (len > INT64_MAX - offset) len = INT64_MAX - offset;
    while (n < len) {
        int64_t want = len - n > ((int64_t)1 << 30) ? ((int64_t)1 << 30) : len - n;
        int64_t at = offset + n;
#ifdef _WIN32
        /* A synchronous handle reads at the OVERLAPPED offset (and moves its own pointer, which nothing here uses). */
        OVERLAPPED o;
        memset(&o, 0, sizeof o);
        o.Offset = (DWORD)((uint64_t)at & 0xFFFFFFFFu);
        o.OffsetHigh = (DWORD)((uint64_t)at >> 32);
        DWORD one = 0;
        if (!ReadFile(f->h, ptr + n, (DWORD)want, &one, &o)) {
            DWORD e = GetLastError();
            if (e == ERROR_HANDLE_EOF) break;
            return byn_win_error(e);
        }
#else
        /* A 32-bit off_t (no _FILE_OFFSET_BITS=64) cannot reach the offset: refused rather than truncated. */
        if (sizeof(off_t) < 8 && at > (int64_t)INT32_MAX) return BYN_IO_INVALID_INPUT;
        ssize_t one;
        do one = pread(f->fd, ptr + n, (size_t)want, (off_t)at);
        while (one < 0 && errno == EINTR);
        if (one < 0) return byn_io_error(errno);
#endif
        if (one == 0) break;
        n += (int64_t)one;
    }
    if (got) *got = n;
    return 0;
}

uint32_t byn_file_write(byn_file* f, const uint8_t* ptr, int64_t len) {
    if (!f->writable) return BYN_IO_INVALID_INPUT;
    /* A write whose end would pass INT64_MAX writes nothing (f->at only grows, so f->at + len cannot overflow below). */
    if (len < 0 || (!f->append && len > INT64_MAX - f->at)) return BYN_IO_INVALID_INPUT;
    int64_t n = 0;
    while (n < len) {
        int64_t want = len - n > ((int64_t)1 << 30) ? ((int64_t)1 << 30) : len - n;
        int64_t at = f->at;
#ifdef _WIN32
        OVERLAPPED o;
        memset(&o, 0, sizeof o);
        if (f->append) {
            o.Offset = 0xFFFFFFFFu;
            o.OffsetHigh = 0xFFFFFFFFu;
        } else {
            o.Offset = (DWORD)((uint64_t)at & 0xFFFFFFFFu);
            o.OffsetHigh = (DWORD)((uint64_t)at >> 32);
        }
        DWORD one = 0;
        if (!WriteFile(f->h, ptr + n, (DWORD)want, &one, &o)) return byn_win_error(GetLastError());
#else
        ssize_t one;
        if (f->append) {
            do one = write(f->fd, ptr + n, (size_t)want);
            while (one < 0 && errno == EINTR);
        } else {
            if (sizeof(off_t) < 8 && at > (int64_t)INT32_MAX) return BYN_IO_INVALID_INPUT;
            do one = pwrite(f->fd, ptr + n, (size_t)want, (off_t)at);
            while (one < 0 && errno == EINTR);
        }
        if (one < 0) return byn_io_error(errno);
#endif
        if (one == 0) return BYN_IO_OTHER;
        n += (int64_t)one;
        if (!f->append) f->at += (int64_t)one;
    }
    return 0;
}

uint32_t byn_file_sync(byn_file* f) {
    if (!f->writable) return BYN_IO_INVALID_INPUT;
#ifdef _WIN32
    if (!FlushFileBuffers(f->h)) return byn_win_error(GetLastError());
#else
    int rc;
    do rc = fsync(f->fd);
    while (rc != 0 && errno == EINTR);
    if (rc != 0) return byn_io_error(errno);
#endif
    return 0;
}

uint32_t byn_file_identity_of(byn_file* f, byn_file_identity* out) {
#ifdef _WIN32
    BY_HANDLE_FILE_INFORMATION info;
    if (!GetFileInformationByHandle(f->h, &info)) return byn_win_error(GetLastError());
    uint64_t ticks = ((uint64_t)info.ftLastWriteTime.dwHighDateTime << 32) | info.ftLastWriteTime.dwLowDateTime;
    if (out) {
        uint64_t size = ((uint64_t)info.nFileSizeHigh << 32) | info.nFileSizeLow;
        out->size = size > (uint64_t)INT64_MAX ? INT64_MAX : (int64_t)size;
        out->modified = byn_ns_from_filetime(ticks);
        out->device = (uint64_t)info.dwVolumeSerialNumber;
        out->file = ((uint64_t)info.nFileIndexHigh << 32) | info.nFileIndexLow;
    }
#else
    struct stat st;
    int rc;
    do rc = fstat(f->fd, &st);
    while (rc != 0 && errno == EINTR);
    if (rc != 0) return byn_io_error(errno);
#ifdef __APPLE__
    /* Under _POSIX_C_SOURCE Darwin names the parts `st_mtime` and `st_mtimensec`, as in byn_fs_modified. */
    int64_t sec = st.st_mtime, nsec = st.st_mtimensec;
#else
    int64_t sec = st.st_mtim.tv_sec, nsec = st.st_mtim.tv_nsec;
#endif
    if (out) {
        out->size = (int64_t)st.st_size;
        out->modified = byn_ns_from_parts(sec, nsec);
        out->device = (uint64_t)st.st_dev;
        out->file = (uint64_t)st.st_ino;
    }
#endif
    return 0;
}

void byn_file_drop(byn_file* f) {
    if (!f) return;
#ifdef _WIN32
    CloseHandle(f->h);
#else
    close(f->fd);
#endif
    free(f);
}

/* ── MappedFile (Io.map) ─────────────────────────────────────────────────── */

struct byn_mapped_file {
    void* ptr;
    int64_t len;
#ifdef _WIN32
    HANDLE file;
    HANDLE mapping;
#endif
};

uint32_t byn_io_map(byn_str path, byn_mapped_file** out) {
    if (byn_has_nul(path)) return BYN_IO_INVALID_INPUT;
#ifdef _WIN32
    wchar_t* w = byn_wide(path.ptr, path.len);
    HANDLE fh = CreateFileW(
        w,
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        NULL,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        NULL
    );
    DWORD e = fh == INVALID_HANDLE_VALUE ? GetLastError() : 0;
    DWORD attrs = fh == INVALID_HANDLE_VALUE && e == ERROR_ACCESS_DENIED ? GetFileAttributesW(w) : INVALID_FILE_ATTRIBUTES;
    free(w);
    if (fh == INVALID_HANDLE_VALUE) {
        if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY)) return BYN_IO_IS_DIRECTORY;
        return byn_win_error(e);
    }
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(fh, &sz)) {
        e = GetLastError();
        CloseHandle(fh);
        return byn_win_error(e);
    }
    void* p = NULL;
    HANDLE mh = NULL;
    if (sz.QuadPart == 0) {
        CloseHandle(fh);
        fh = INVALID_HANDLE_VALUE;
    } else {
        mh = CreateFileMappingW(fh, NULL, PAGE_READONLY, 0, 0, NULL);
        if (!mh) {
            e = GetLastError();
            CloseHandle(fh);
            return byn_win_error(e);
        }
        p = MapViewOfFile(mh, FILE_MAP_READ, 0, 0, 0);
        if (!p) {
            e = GetLastError();
            CloseHandle(mh);
            CloseHandle(fh);
            return byn_win_error(e);
        }
    }
    byn_mapped_file* m = (byn_mapped_file*)malloc(sizeof(byn_mapped_file));
    if (!m) byn_panic("out of memory", NULL, 0);
    m->ptr = p;
    m->len = (int64_t)sz.QuadPart;
    m->file = fh;
    m->mapping = mh;
#else
    char* c = byn_cstr(path);
    int fd;
    do fd = open(c, O_RDONLY | O_CLOEXEC);
    while (fd < 0 && errno == EINTR);
    int e = fd < 0 ? errno : 0;
    free(c);
    if (fd < 0) return e == EISDIR ? BYN_IO_IS_DIRECTORY : byn_io_error(e);
    struct stat st;
    int rc;
    do rc = fstat(fd, &st);
    while (rc != 0 && errno == EINTR);
    if (rc != 0 || S_ISDIR(st.st_mode)) {
        uint32_t r = rc != 0 ? byn_io_error(errno) : BYN_IO_IS_DIRECTORY;
        close(fd);
        return r;
    }
    if (st.st_size < 0 || (uint64_t)st.st_size > (uint64_t)SIZE_MAX) {
        close(fd);
        return BYN_IO_INVALID_INPUT;
    }
    void* p = NULL;
    if (st.st_size > 0) {
        p = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
        if (p == MAP_FAILED) {
            e = errno;
            close(fd);
            return byn_io_error(e);
        }
    }
    close(fd);
    byn_mapped_file* m = (byn_mapped_file*)malloc(sizeof(byn_mapped_file));
    if (!m) byn_panic("out of memory", NULL, 0);
    m->ptr = p;
    m->len = (int64_t)st.st_size;
#endif
    if (out) *out = m;
    else byn_mapped_file_drop(m);
    return 0;
}

byn_str byn_mapped_file_bytes(byn_mapped_file* m) {
    if (!m || !m->ptr || m->len <= 0) return (byn_str){NULL, 0};
    return (byn_str){(const uint8_t*)m->ptr, m->len};
}

int64_t byn_mapped_file_size(byn_mapped_file* m) {
    return m ? m->len : 0;
}

void byn_mapped_file_drop(byn_mapped_file* m) {
    if (!m) return;
#ifdef _WIN32
    if (m->ptr) UnmapViewOfFile(m->ptr);
    if (m->mapping) CloseHandle(m->mapping);
    if (m->file != INVALID_HANDLE_VALUE) CloseHandle(m->file);
#else
    if (m->ptr && m->len > 0) munmap(m->ptr, (size_t)m->len);
#endif
    free(m);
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

/* -1: not read yet. Atomic: several threads that start children may fill it at once, and the signal handler reads it. */
static int64_t byn_interrupt_depth_read = -1;

int byn_rt_interrupt_depth(void) {
    int64_t depth = byn_atomic_load(&byn_interrupt_depth_read);
    if (depth < 0) {
        depth = byn_rt_interrupt_depth_of(getenv("BAYAN_INTERRUPT_DEPTH"));
        byn_atomic_store(&byn_interrupt_depth_read, depth);
    }
    return (int)depth;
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

static char* byn_test_skip_text = NULL;
static size_t byn_test_skip_len = 0;

void byn_test_skip(byn_str reason) {
    if (byn_test_skip_text) return; /* the first skip stands */
    byn_test_skip_text = (char*)malloc((size_t)reason.len + 1);
    if (!byn_test_skip_text) byn_panic("out of memory", NULL, 0);
    if (reason.len > 0) memcpy(byn_test_skip_text, reason.ptr, (size_t)reason.len);
    byn_test_skip_len = (size_t)reason.len;
    byn_test_skip_text[byn_test_skip_len] = 0;
}

bool byn_test_skip_report(void) {
    if (!byn_test_skip_text) return false;
    byn_stdout_flush();
    fputs("skipped: ", stderr);
    fwrite(byn_test_skip_text, 1, byn_test_skip_len, stderr);
    fputc('\n', stderr);
    fflush(stderr);
    return true;
}

void byn_test_temp_dir(byn_str* out, byn_alloc* alloc) {
    const char* id = getenv("BAYAN_TEST_RUN_ID");
    size_t n = id ? strlen(id) : 0;
    bool digits = n > 0 && n <= 32;
    for (size_t i = 0; digits && i < n; i++) digits = id[i] >= '0' && id[i] <= '9';
    if (!digits || byn_test_index < 0) byn_panic("Test.tempDir() runs only in a test block of a `bayan test` run", NULL, 0);
    /* Under $BAYAN_SCRATCH_DIR/bayan-scratch when it is set, absolute and not empty (as `scratchOf`), else tmp/. */
    const char* scratch = getenv("BAYAN_SCRATCH_DIR");
    size_t sn = scratch ? strlen(scratch) : 0;
    bool use = sn > 0 && byn_path_is_rooted((byn_str){(const uint8_t*)scratch, (int64_t)sn});
    size_t cap = (use ? sn : 0) + 80;
    char* path = (char*)malloc(cap);
    if (!path) byn_panic("out of memory", NULL, 0);
    int len = use ? snprintf(path, cap, "%s%sbayan-scratch/test-%s-%lld/", scratch, byn_path_sep((uint8_t)scratch[sn - 1]) ? "" : "/", id, (long long)byn_test_index)
                  : snprintf(path, cap, "tmp/test-%s-%lld/", id, (long long)byn_test_index);
    if (byn_io_create_directory((byn_str){(const uint8_t*)path, len}) != 0) byn_panic("Test.tempDir(): cannot create the directory", NULL, 0);
    *out = byn_str_copy((byn_str){(const uint8_t*)path, len}, alloc);
    free(path);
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

/* BoundedCapture.cs `Append`. Untimed `Io.run` (`keep < 0`) accounts captured bytes through `byn_mem_note` so
 * `BAYAN_MAX_MEMORY` still caps child output growth between power-of-2 reallocs as pages are touched. */
static void byn_capture_add(byn_capture* c, const uint8_t* p, int64_t n) {
    c->total += n;
    int64_t take = c->keep < 0 || n <= c->keep - c->head.len ? n : c->keep - c->head.len;
    if (take > 0) {
        byn_mem_note(take);
        byn_bytes_add(&c->head, p, take);
    }
    p += take;
    n -= take;
    if (n == 0) return;
    if (!c->tail) {
        byn_mem_note(c->keep);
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

/* ── Close-on-exec pipes ──
 * A pipe end that a program started by another thread inherits keeps the pipe open until that program ends, so a reader
 * waits for it. Where there is no pipe2 (macOS), opening a pipe and marking it exclude every start: byn_pipe takes the
 * lock for writing, a start (byn_spawn_begin … byn_spawn_end) for reading, so starts still run side by side.
 * The ends are never 0, 1 or 2: a process started without a standard stream would get one there, and a child's own streams
 * are moved onto those numbers. */
static int byn_pipe_above(int ends[2]) {
    for (int i = 0; i < 2; i++) {
        if (ends[i] > 2) continue;
        int up = fcntl(ends[i], F_DUPFD_CLOEXEC, 3);
        int e = errno;
        close(ends[i]);
        ends[i] = up;
        if (up >= 0) continue;
        close(ends[1 - i]);
        errno = e;
        return -1;
    }
    return 0;
}
#if defined(__linux__) || defined(__FreeBSD__)
static int byn_pipe(int ends[2]) { return pipe2(ends, O_CLOEXEC) == 0 ? byn_pipe_above(ends) : -1; }
static void byn_spawn_begin(void) {}
static void byn_spawn_end(void) {}
#else
static pthread_rwlock_t byn_spawn_lock = PTHREAD_RWLOCK_INITIALIZER;
static int byn_pipe(int ends[2]) {
    pthread_rwlock_wrlock(&byn_spawn_lock);
    int rc = pipe(ends);
    int e = errno;
    for (int i = 0; rc == 0 && i < 2; i++) fcntl(ends[i], F_SETFD, FD_CLOEXEC);
    pthread_rwlock_unlock(&byn_spawn_lock);
    errno = e;
    return rc == 0 ? byn_pipe_above(ends) : rc;
}
static void byn_spawn_begin(void) { pthread_rwlock_rdlock(&byn_spawn_lock); }
static void byn_spawn_end(void) {
    int e = errno;
    pthread_rwlock_unlock(&byn_spawn_lock);
    errno = e;
}
#endif

/* ── Writes without SIGPIPE ──
 * Writes to `fd` between begin and end fail with EPIPE and raise no signal, for this thread only: the disposition belongs
 * to the process, and another thread would restore it under our writes. macOS has a switch on the descriptor (hidden by
 * _POSIX_C_SOURCE); elsewhere the signal goes to the writing thread, which blocks it and takes one that came. */
typedef struct byn_nosigpipe {
    sigset_t mask;
    bool pending; /* one was pending before, and is not ours to take */
} byn_nosigpipe;

static void byn_nosigpipe_begin(byn_nosigpipe* q, int fd) {
#ifdef __APPLE__
    (void)q;
    fcntl(fd, 73 /* F_SETNOSIGPIPE */, 1);
#else
    (void)fd;
    sigset_t set;
    sigpending(&set);
    q->pending = sigismember(&set, SIGPIPE) == 1;
    sigemptyset(&set);
    sigaddset(&set, SIGPIPE);
    pthread_sigmask(SIG_BLOCK, &set, &q->mask);
#endif
}

static void byn_nosigpipe_end(byn_nosigpipe* q) {
#ifdef __APPLE__
    (void)q;
#else
    sigset_t set;
    sigpending(&set);
    if (!q->pending && sigismember(&set, SIGPIPE) == 1) {
        /* No wait: a SIGPIPE sent to the process may have gone to another thread since. */
        struct timespec none = {0, 0};
        sigemptyset(&set);
        sigaddset(&set, SIGPIPE);
        while (sigtimedwait(&set, NULL, &none) < 0 && errno == EINTR) {}
    }
    pthread_sigmask(SIG_SETMASK, &q->mask, NULL);
#endif
}

/* ── Interrupt forwarding (spec 029 R6, decisions 2026-12-03-016 and -017) ──
 * The process groups this process created and has not reaped (timed children, `Rt.Internal.runGroup` children), each
 * entry written with the forwarded signals blocked from before the start, and removed, again blocked, with the reap.
 * The handler forwards a signal to every listed group, waits for them (SIGKILL after the grace of this depth, or at once on
 * a second signal), then exits by that signal. Threads start children side by side, so a slot is reserved under a lock before
 * the start; the handler takes no lock.
 * Once the handler runs, the process ends, so it first sets byn_dying: a start that has no slot yet then never happens (its
 * thread waits for the end), and the handler waits for the starts that have one, so that their children are listed. Every
 * child is then in the list the handler goes through, and no slot is used again. The flag, the entries' `group` and the
 * reservations are sequentially consistent atomics: a start sees the flag, or the handler sees its reservation. */
#define BYN_GROUPS_MAX 256
typedef struct byn_group_entry {
    pid_t group; /* 0: free */
    bool run_group;
    bool reaped;
} byn_group_entry;
static volatile byn_group_entry byn_groups[BYN_GROUPS_MAX];
static int byn_group_reserved[BYN_GROUPS_MAX]; /* a start holds the slot, `group` not set yet; set under byn_group_lock */
static int byn_dying; /* the handler runs, on byn_dying_thread: the process is ending */
static pthread_t byn_dying_thread;
static pthread_mutex_t byn_group_lock = PTHREAD_MUTEX_INITIALIZER;
static const int byn_forwarded[4] = {SIGINT, SIGTERM, SIGHUP, SIGQUIT};
static int64_t byn_forward_installed;
static int64_t byn_child_fatal_wanted;

static void byn_forward_set(sigset_t* set) {
    sigemptyset(set);
    for (int i = 0; i < 4; i++) sigaddset(set, byn_forwarded[i]);
}

static int64_t byn_handler_ms(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0;
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/* Step 2 of the handler, one pass: reaps what it can (ECHILD counts as reaped) and probes reaped groups; true when every
 * entry's leader is reaped and its group empty. `done` marks the entries finished. */
static bool byn_handler_poll(bool* done) {
    bool all = true;
    for (int i = 0; i < BYN_GROUPS_MAX; i++) {
        pid_t g = __atomic_load_n(&byn_groups[i].group, __ATOMIC_SEQ_CST);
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

/* Waits until every start that had its slot before byn_dying was set has listed its child or failed, or `until_ms` passes. */
static void byn_handler_wait_starts(int64_t until_ms) {
    for (int i = 0; i < BYN_GROUPS_MAX; i++)
        while (__atomic_load_n(&byn_group_reserved[i], __ATOMIC_SEQ_CST) && byn_handler_ms() < until_ms) {
            struct timespec tick = {0, 1000000};
            nanosleep(&tick, NULL);
        }
}

static bool byn_signal_claimed(int sig);
static int byn_signal_case(int sig);
static void byn_child_forward_signal(int sig, const siginfo_t* info);
static void byn_child_notice(int sig);

static void byn_forward_handler(int sig, siginfo_t* info, void* context) {
    (void)context;
    int saved = errno;
    /* §13.11 rule 7, Q1405: a signal an open `SignalReceiver` claims goes to its pipe only. */
    int sig_case = byn_signal_case(sig);
    if (byn_signal_claimed(sig) || (sig_case >= 0 && sig_case < 3)) { /* resize, stop, resume are never fatal */
        errno = saved;
        return;
    }
    byn_dying_thread = pthread_self();
    __atomic_store_n(&byn_dying, 1, __ATOMIC_SEQ_CST);
    byn_handler_wait_starts(byn_handler_ms() + 1000);
    bool done[BYN_GROUPS_MAX] = {false};
    bool any = false;
    for (int i = 0; i < BYN_GROUPS_MAX; i++) {
        pid_t g = __atomic_load_n(&byn_groups[i].group, __ATOMIC_SEQ_CST);
        if (g == 0) continue;
        any = true;
        kill(-g, byn_groups[i].run_group ? SIGTERM : sig);
    }
    byn_child_forward_signal(sig, info);
    if (any) {
        int depth = byn_rt_interrupt_depth();
        int64_t grace = depth >= 6 ? 0 : 1500 - 250 * (int64_t)depth;
        if (depth < 6 && grace < 150) grace = 150;
        if (!byn_handler_wait(done, byn_handler_ms() + grace, true)) {
            for (int i = 0; i < BYN_GROUPS_MAX; i++) {
                pid_t g = __atomic_load_n(&byn_groups[i].group, __ATOMIC_SEQ_CST);
                if (g != 0 && !done[i]) kill(-g, SIGKILL);
            }
            byn_handler_wait(done, byn_handler_ms() + 100, false);
        }
    }
    byn_child_notice(sig);
    byn_process_cleanup_run();
    struct sigaction dfl;
    memset(&dfl, 0, sizeof dfl);
    dfl.sa_handler = SIG_DFL;
    sigemptyset(&dfl.sa_mask);
    for (int i = 0; i < 4; i++) sigaction(byn_forwarded[i], &dfl, NULL);
    sigset_t one;
    sigemptyset(&one);
    sigaddset(&one, sig);
    pthread_sigmask(SIG_UNBLOCK, &one, NULL);
    errno = saved;
    raise(sig);
    _exit(128 + sig);
}

/* Installs the handler for each forwarded signal whose disposition is not SIG_IGN (an inherited ignore stays), once. */
static void byn_forward_install(void) {
    if (byn_atomic_exchange(&byn_forward_installed, 1)) return;
    (void)byn_rt_interrupt_depth(); /* read before the handler can need it */
    for (int i = 0; i < 4; i++) {
        struct sigaction old;
        if (sigaction(byn_forwarded[i], NULL, &old) != 0) continue;
        if (!(old.sa_flags & SA_SIGINFO) && old.sa_handler == SIG_IGN) continue;
        if ((old.sa_flags & SA_SIGINFO) && old.sa_sigaction == byn_forward_handler) continue; /* a `SignalReceiver` or child hook installed the dispatcher already */
        struct sigaction sa;
        memset(&sa, 0, sizeof sa);
        sa.sa_sigaction = byn_forward_handler;
        sa.sa_flags = SA_SIGINFO;
        byn_forward_set(&sa.sa_mask);
        sigaction(byn_forwarded[i], &sa, NULL);
    }
}

/* ── Signals (§13.11) ──────────────────────────────────────────────────────
 * A `SignalReceiver` claims some of the seven cases (`Signal` order: resize, stop, resume, interrupt, terminate, hangup,
 * quit). Each claimed signal's disposition is byn_forward_handler, the one dispatcher: it sets the case's bit in the
 * owner's pending mask and writes one byte to the owner's non-blocking O_CLOEXEC self-pipe (EAGAIN: a wake is already
 * pending). Repeats coalesce into the bit. Closing restores each signal's previous disposition, except that INT, TERM,
 * HUP and QUIT stay on the dispatcher while `Process.cleanup` or child forwarding needs it. */
struct byn_sigrecv {
    int pipe[2];
    int64_t pending; /* bit k: case k arrived and was not received */
    uint32_t claimed; /* bit k: this receiver owns case k */
    struct sigaction old[7];
};
#ifndef SIGWINCH
#define SIGWINCH 28 /* Linux, macOS and the BSDs; hidden by _POSIX_C_SOURCE on macOS */
#endif
static const int byn_signal_numbers[7] = {SIGWINCH, SIGTSTP, SIGCONT, SIGINT, SIGTERM, SIGHUP, SIGQUIT};
static byn_sigrecv* volatile byn_signal_owner[7];
static int byn_signal_readers; /* handlers, on any thread, that may hold an owner */

static int byn_signal_case(int sig) {
    for (int k = 0; k < 7; k++)
        if (byn_signal_numbers[k] == sig) return k;
    return -1;
}

static bool byn_signal_claimed(int sig) {
    int k = byn_signal_case(sig);
    __atomic_add_fetch(&byn_signal_readers, 1, __ATOMIC_SEQ_CST);
    byn_sigrecv* r = k < 0 ? NULL : __atomic_load_n(&byn_signal_owner[k], __ATOMIC_SEQ_CST);
    if (!r) {
        __atomic_sub_fetch(&byn_signal_readers, 1, __ATOMIC_SEQ_CST);
        return false;
    }
    __atomic_fetch_or(&r->pending, (int64_t)1 << k, __ATOMIC_SEQ_CST);
    ssize_t w = write(r->pipe[1], "s", 1);
    (void)w; /* EAGAIN: a wake is already pending */
    __atomic_sub_fetch(&byn_signal_readers, 1, __ATOMIC_SEQ_CST);
    return true;
}

/* Blocks the seven signals (the dispatcher's mask too) while dispositions and owners change. */
static void byn_signal_set(sigset_t* set) {
    sigemptyset(set);
    for (int k = 0; k < 7; k++) sigaddset(set, byn_signal_numbers[k]);
}

uint32_t byn_signals_open(uint32_t cases, int64_t capacity, byn_sigrecv** out, const char* file, int line) {
    if (capacity < 1) byn_panic("a signal receiver's capacity must be at least 1", file, line);
    *out = NULL;
    uint32_t want = cases & 0x7Fu;
    sigset_t all, prev;
    byn_signal_set(&all);
    pthread_sigmask(SIG_BLOCK, &all, &prev);
    for (int k = 0; k < 7; k++)
        if ((want & (1u << k)) && byn_signal_owner[k]) {
            pthread_sigmask(SIG_SETMASK, &prev, NULL);
            return BYN_IO_ALREADY_EXISTS;
        }
    byn_sigrecv* r = (byn_sigrecv*)calloc(1, sizeof *r);
    if (!r) byn_panic("out of memory", NULL, 0);
    if (byn_pipe(r->pipe) != 0) {
        pthread_sigmask(SIG_SETMASK, &prev, NULL);
        free(r);
        byn_panic("cannot open a signal receiver's pipe", NULL, 0);
    }
    for (int i = 0; i < 2; i++) {
        fcntl(r->pipe[i], F_SETFL, fcntl(r->pipe[i], F_GETFL) | O_NONBLOCK);
    }
    r->claimed = want;
    for (int k = 0; k < 7; k++) {
        if (!(want & (1u << k))) continue;
        sigaction(byn_signal_numbers[k], NULL, &r->old[k]);
        byn_signal_owner[k] = r;
        struct sigaction sa;
        memset(&sa, 0, sizeof sa);
        sa.sa_sigaction = byn_forward_handler;
        byn_signal_set(&sa.sa_mask);
        sa.sa_flags = SA_RESTART | SA_SIGINFO;
        sigaction(byn_signal_numbers[k], &sa, NULL);
    }
    pthread_sigmask(SIG_SETMASK, &prev, NULL);
    *out = r;
    return 0;
}

/* The lowest pending case, cleared, or -1 when none is pending. Drains the pipe first, so a wake after this read is
 * for a newer signal. */
int64_t byn_sigrecv_take(byn_sigrecv* r) {
    char buf[64];
    while (read(r->pipe[0], buf, sizeof buf) > 0) {
    }
    int64_t bits = __atomic_load_n(&r->pending, __ATOMIC_SEQ_CST);
    for (int k = 0; k < 7; k++)
        if (bits & ((int64_t)1 << k)) {
            __atomic_fetch_and(&r->pending, ~((int64_t)1 << k), __ATOMIC_SEQ_CST);
            return k;
        }
    return -1;
}

static int byn_sigrecv_fd(const byn_sigrecv* r) {
    return r->pipe[0];
}

void byn_sigrecv_close(byn_sigrecv* r) {
    if (!r) return;
    sigset_t all, prev;
    byn_signal_set(&all);
    pthread_sigmask(SIG_BLOCK, &all, &prev);
    for (int k = 0; k < 7; k++) {
        if (!(r->claimed & (1u << k))) continue;
        __atomic_store_n(&byn_signal_owner[k], NULL, __ATOMIC_SEQ_CST);
        bool fatal = k >= 3;
        bool old_ign = !(r->old[k].sa_flags & SA_SIGINFO) && r->old[k].sa_handler == SIG_IGN;
        bool old_dfl = !(r->old[k].sa_flags & SA_SIGINFO) && r->old[k].sa_handler == SIG_DFL;
        if (fatal && ((__atomic_load_n(&byn_forward_installed, __ATOMIC_SEQ_CST) && !old_ign)
                      || (__atomic_load_n(&byn_child_fatal_wanted, __ATOMIC_SEQ_CST) && old_dfl))) continue; /* the dispatcher stays */
        sigaction(byn_signal_numbers[k], &r->old[k], NULL);
    }
    /* A handler on another thread may still be writing to it; none on this one, whose signals are blocked. */
    while (__atomic_load_n(&byn_signal_readers, __ATOMIC_SEQ_CST) != 0) {
        struct timespec tick = {0, 100000};
        nanosleep(&tick, NULL);
    }
    pthread_sigmask(SIG_SETMASK, &prev, NULL);
    close(r->pipe[0]);
    close(r->pipe[1]);
    free(r);
}

void byn_signals_stop_now(void) {
    raise(SIGSTOP);
}

/* Called with the forwarded signals blocked. Reserves a free slot and returns its index, or -1 when the list is full (the
 * spawn is refused). byn_group_add ends the reservation. Does not return once the process is ending, except in the thread
 * that ends it (a `Process.cleanup` function may start a program). */
static int byn_group_reserve(void) {
    int slot = -1;
    pthread_mutex_lock(&byn_group_lock);
    byn_forward_install(); /* before the start, so that no child runs unlisted under the default disposition */
    for (int i = 0; i < BYN_GROUPS_MAX && slot < 0; i++)
        if (__atomic_load_n(&byn_groups[i].group, __ATOMIC_SEQ_CST) == 0 && !__atomic_load_n(&byn_group_reserved[i], __ATOMIC_SEQ_CST)) slot = i;
    if (slot >= 0) __atomic_store_n(&byn_group_reserved[slot], 1, __ATOMIC_SEQ_CST);
    pthread_mutex_unlock(&byn_group_lock);
    if (__atomic_load_n(&byn_dying, __ATOMIC_SEQ_CST) && !pthread_equal(byn_dying_thread, pthread_self())) {
        if (slot >= 0) __atomic_store_n(&byn_group_reserved[slot], 0, __ATOMIC_SEQ_CST);
        for (;;) (void)poll(NULL, 0, 1000);
    }
    return slot;
}

/* Called with the forwarded signals blocked, after the start: lists the child's group in its reserved slot, or with
 * `group` 0 (nothing started) only frees the slot. */
static void byn_group_add(int slot, pid_t group, bool run_group) {
    if (group != 0) {
        byn_groups[slot].run_group = run_group;
        byn_groups[slot].reaped = false;
        __atomic_store_n(&byn_groups[slot].group, group, __ATOMIC_SEQ_CST);
    }
    __atomic_store_n(&byn_group_reserved[slot], 0, __ATOMIC_SEQ_CST);
}

/* Called with the forwarded signals blocked. Frees `*slot` once (another thread may hold it right after) and sets it to -1. */
static void byn_group_remove(int* slot) {
    if (*slot >= 0) __atomic_store_n(&byn_groups[*slot].group, 0, __ATOMIC_SEQ_CST);
    *slot = -1;
}

int byn_rt_interrupt_groups(void) {
    int n = 0;
    for (int i = 0; i < BYN_GROUPS_MAX; i++)
        if (__atomic_load_n(&byn_groups[i].group, __ATOMIC_SEQ_CST) != 0) n++;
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
    if (byn_pipe(report) != 0) {
        int e = errno;
        free(file);
        return e;
    }
    /* Blocked across the fork, so no handler of ours runs in the child before its dispositions are reset. */
    sigset_t all, none, old;
    sigfillset(&all);
    sigemptyset(&none);
    if (defaults) pthread_sigmask(SIG_SETMASK, &all, &old);
    pid_t parent = getpid();
    byn_spawn_begin();
    pid_t p = fork();
    if (p != 0) byn_spawn_end();
    if (p < 0) {
        int e = errno;
        if (defaults) pthread_sigmask(SIG_SETMASK, &old, NULL);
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
        bool reset_forward = __atomic_load_n(&byn_forward_installed, __ATOMIC_SEQ_CST)
            || __atomic_load_n(&byn_child_fatal_wanted, __ATOMIC_SEQ_CST);
        for (int i = 0; i < 4 && reset_forward && !defaults; i++) {
            struct sigaction old;
            if (sigaction(byn_forwarded[i], NULL, &old) == 0 && (old.sa_flags & SA_SIGINFO) && old.sa_sigaction == byn_forward_handler) {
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
            && (!dir || chdir(dir) == 0) && (!mask || pthread_sigmask(SIG_SETMASK, mask, NULL) == 0)) {
            environ = envp;
            if (defaults) pthread_sigmask(SIG_SETMASK, &none, NULL);
            /* `file` has a `/`, so execvp searches nothing; it still runs a script without `#!` through sh. */
            execvp(file, argv);
        }
        int e = errno;
        ssize_t put = write(report[1], &e, sizeof e);
        (void)put;
        _exit(127);
    }
    if (defaults) pthread_sigmask(SIG_SETMASK, &old, NULL);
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
    byn_spawn_begin();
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
    byn_spawn_end();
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

/* ── Property tests (spec §20) ─────────────────────────────────────────── */

#define BYN_PROPERTY_MAX_ARGS 64
static int64_t byn_property_values[BYN_PROPERTY_MAX_ARGS];
static int64_t byn_property_count = -1;
static bool byn_property_child = false;
static bool byn_property_rerun = false;
/* `fuzz` (spec §20): the input being run, from `--fuzz` or the smallest failing one. */
static uint8_t* byn_fuzz_bytes = NULL;
static int64_t byn_fuzz_len = 0;

/* A decimal i64 (an optional `-`, then digits) into *out; false on anything else or overflow. */
static bool byn_property_parse(const char* s, int64_t* out) {
    bool neg = *s == '-';
    if (neg) s++;
    if (*s == 0) return false;
    uint64_t v = 0;
    for (; *s; s++) {
        if (*s < '0' || *s > '9') return false;
        uint64_t d = (uint64_t)(*s - '0');
        if (v > (UINT64_MAX - d) / 10) return false;
        v = v * 10 + d;
    }
    if (neg ? v > (uint64_t)INT64_MAX + 1 : v > (uint64_t)INT64_MAX) return false;
    *out = neg ? (int64_t)(0 - v) : (int64_t)v;
    return true;
}

void byn_property_case(int n, const char* const* values) {
    if (n < 0 || n > BYN_PROPERTY_MAX_ARGS) byn_panic("--property: too many values", NULL, 0);
    for (int i = 0; i < n; i++)
        if (!byn_property_parse(values[i], &byn_property_values[i])) byn_panic("--property: a value is not a decimal i64", NULL, 0);
    byn_property_count = n;
    byn_property_child = true;
}

bool byn_property_replaying(void) { return byn_property_child; }

int64_t byn_property_arg(int64_t index) {
    if (index < 0 || index >= byn_property_count) byn_panic("a property's parameter has no generated value", NULL, 0);
    return byn_property_values[index];
}

/* splitmix64: the next value of `*state`. */
static uint64_t byn_property_next(uint64_t* state) {
    uint64_t z = (*state += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

/* 0 when lo <= 0 <= hi, else the bound nearest 0. */
static int64_t byn_property_origin(int64_t lo, int64_t hi) { return lo > 0 ? lo : hi < 0 ? hi : 0; }

/* `origin` moved `by` (a distance, as unsigned) toward `up` or down, or null (false) when that leaves [lo, hi]. */
static bool byn_property_move(int64_t origin, uint64_t by, bool up, int64_t lo, int64_t hi, int64_t* out) {
    uint64_t room = up ? (uint64_t)hi - (uint64_t)origin : (uint64_t)origin - (uint64_t)lo;
    if (by > room) return false;
    *out = (int64_t)(up ? (uint64_t)origin + by : (uint64_t)origin - by);
    return true;
}

/* Whether case `values` of the property at test index `index` fails: its child exits other than 0 or is ended by a signal. */
static bool byn_property_fails(byn_str self, int64_t index, int64_t n, const int64_t* values) {
    char text[BYN_PROPERTY_MAX_ARGS + 2][24];
    byn_str args[BYN_PROPERTY_MAX_ARGS + 2];
    args[0] = (byn_str){(const uint8_t*)"--property", 10};
    snprintf(text[1], sizeof text[1], "%lld", (long long)index);
    args[1] = (byn_str){(const uint8_t*)text[1], (int64_t)strlen(text[1])};
    for (int64_t k = 0; k < n; k++) {
        snprintf(text[k + 2], sizeof text[k + 2], "%lld", (long long)values[k]);
        args[k + 2] = (byn_str){(const uint8_t*)text[k + 2], (int64_t)strlen(text[k + 2])};
    }
    byn_process out = {0, {NULL, 0}, {NULL, 0}};
    uint32_t r = byn_io_run_impl(self, args, n + 2, NULL, NULL, -1, NULL, NULL, NULL, 0, -1, true, &out, NULL, &byn_general);
    byn_release(&byn_general, (void*)out.out.ptr);
    byn_release(&byn_general, (void*)out.err.ptr);
    if (r == BYN_IO_SIGNALED) return true;
    if (r != 0) byn_panic("cannot run a case of the property: the test program did not start", NULL, 0);
    return out.exit_code != 0;
}

static void byn_property_print(int64_t n, const int64_t* values, const char* const* names) {
    printf("(");
    for (int64_t k = 0; k < n; k++) printf("%s%s: %lld", k > 0 ? ", " : "", names[k], (long long)values[k]);
    printf(")");
}

bool byn_property_check(int64_t index, int64_t n, const int64_t* lo, const int64_t* hi, const char* const* names, const char* title) {
    if (n < 1 || n > BYN_PROPERTY_MAX_ARGS) byn_panic("a property takes 1 to 64 parameters", NULL, 0);
    byn_str self;
    if (!byn_rt_executable_path(&self, &byn_general)) byn_panic("cannot run a case of the property: no path to the test program", NULL, 0);
    uint64_t seed = 0xCBF29CE484222325ull;
    for (const unsigned char* p = (const unsigned char*)title; *p; p++) seed = (seed ^ *p) * 0x100000001B3ull;
    uint64_t state = seed;
    int64_t values[BYN_PROPERTY_MAX_ARGS];
    int64_t failed = -1;
    for (int64_t c = 0; c < BYN_PROPERTY_CASES && failed < 0; c++) {
        for (int64_t k = 0; k < n; k++) {
            int64_t origin = byn_property_origin(lo[k], hi[k]);
            if (c == 0) values[k] = origin;
            else if (c == 1) values[k] = lo[k];
            else if (c == 2) values[k] = hi[k];
            else {
                uint64_t r = byn_property_next(&state);
                bool up = (byn_property_next(&state) & 1) != 0;
                uint64_t by = c - 3 >= 63 ? r : r % ((1ull << (c - 3)) + 1);
                if (!byn_property_move(origin, by, up, lo[k], hi[k], &values[k])
                    && !byn_property_move(origin, by, !up, lo[k], hi[k], &values[k])) {
                    /* `by` overshoots both ways: a value anywhere within the bounds */
                    uint64_t span = (uint64_t)hi[k] - (uint64_t)lo[k];
                    values[k] = (int64_t)((uint64_t)lo[k] + (span == UINT64_MAX ? r : r % (span + 1)));
                }
            }
        }
        if (byn_property_fails(self, index, n, values)) failed = c;
    }
    if (failed < 0) {
        byn_release(&byn_general, (void*)self.ptr);
        return true;
    }
    int64_t first[BYN_PROPERTY_MAX_ARGS];
    for (int64_t k = 0; k < n; k++) first[k] = values[k];
    int64_t runs = 0;
    int64_t shrinks = 0;
    bool moved = true;
    while (moved && runs < BYN_PROPERTY_SHRINKS) {
        moved = false;
        for (int64_t k = 0; k < n && runs < BYN_PROPERTY_SHRINKS; k++) {
            int64_t origin = byn_property_origin(lo[k], hi[k]);
            /* the distance to the origin, then each candidate nearer it, the nearest first: origin, half way, three quarters, … */
            bool again = true;
            while (again && runs < BYN_PROPERTY_SHRINKS) {
                again = false;
                int64_t v = values[k];
                bool up = v >= origin;
                uint64_t dist = up ? (uint64_t)v - (uint64_t)origin : (uint64_t)origin - (uint64_t)v;
                for (uint64_t step = dist; step > 0 && runs < BYN_PROPERTY_SHRINKS; step /= 2) {
                    int64_t candidate;
                    (void)byn_property_move(origin, dist - step, up, lo[k], hi[k], &candidate);
                    values[k] = candidate;
                    runs++;
                    if (byn_property_fails(self, index, n, values)) {
                        shrinks++;
                        moved = true;
                        again = candidate != origin;
                        break;
                    }
                    values[k] = v;
                }
            }
        }
    }
    byn_release(&byn_general, (void*)self.ptr);
    byn_stdout_flush();
    printf("property failed on generated case %lld of %d ", (long long)failed + 1, BYN_PROPERTY_CASES);
    byn_property_print(n, first, names);
    printf("\nsmallest failing case, after %lld shrink%s: ", (long long)shrinks, shrinks == 1 ? "" : "s");
    byn_property_print(n, values, names);
    printf("\n");
    fflush(stdout);
    for (int64_t k = 0; k < n; k++) byn_property_values[k] = values[k];
    byn_property_count = n;
    byn_property_rerun = true;
    return false;
}

bool byn_property_rerun_passed(void) {
    if (!byn_property_rerun) return false;
    byn_stdout_flush();
    printf("the smallest failing case passed when run again: the %s depends on more than its %s\n",
           byn_fuzz_bytes ? "fuzz test" : "property", byn_fuzz_bytes ? "input" : "parameters");
    fflush(stdout);
    return true;
}


void byn_fuzz_case(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) byn_panic("--fuzz: cannot read the input file", NULL, 0);
    int64_t cap = 256;
    int64_t len = 0;
    uint8_t* bytes = (uint8_t*)malloc((size_t)cap);
    if (!bytes) byn_panic("out of memory", NULL, 0);
    for (;;) {
        if (len == cap) {
            cap *= 2;
            uint8_t* grown = (uint8_t*)realloc(bytes, (size_t)cap);
            if (!grown) byn_panic("out of memory", NULL, 0);
            bytes = grown;
        }
        size_t got = fread(bytes + len, 1, (size_t)(cap - len), f);
        if (got == 0) break;
        len += (int64_t)got;
    }
    bool failed = ferror(f) != 0;
    fclose(f);
    if (failed) byn_panic("--fuzz: cannot read the input file", NULL, 0);
    if (!byn_utf8_valid(bytes, len)) byn_panic("--fuzz: the input is not UTF-8", NULL, 0);
    byn_fuzz_bytes = bytes;
    byn_fuzz_len = len;
    byn_property_child = true;
}

byn_str byn_fuzz_input(void) {
    if (!byn_fuzz_bytes) byn_panic("a fuzz test's parameter has no input", NULL, 0);
    return (byn_str){byn_fuzz_bytes, byn_fuzz_len};
}

/* The pieces inputs are drawn from: ASCII letters and digits are drawn apart; these are the rest. */
static const char* const byn_fuzz_pieces[] = {
    " ", "\n", "\r", "\t", "\"", "'", "\\", "{", "}", "[", "]", "(", ")", ",", ":", ";", "=", "-", "+", ".", "/", "#", "%", "$",
    "<", ">", "&", "0", "-1", "\x00", "\x01", "\x1b", "\x7f", "\xc3\xa9", "\xd9\x85", "\xe2\x82\xac", "\xef\xbb\xbf",
    "\xe2\x80\x8f", "\xf0\x9f\x98\x80",
};

/* Writes `n` bytes to `path`, replacing it; panics when it cannot. */
static void byn_fuzz_write(const char* path, const uint8_t* p, int64_t n) {
    FILE* f = fopen(path, "wb");
    bool ok = f != NULL && (n == 0 || fwrite(p, 1, (size_t)n, f) == (size_t)n);
    if (f && fclose(f) != 0) ok = false;
    if (!ok) byn_panic("cannot write a fuzz input", NULL, 0);
}

/* Whether input `p` (`n` bytes) of the `fuzz` test at test index `index` fails; written to `path` first. */
static bool byn_fuzz_fails(byn_str self, int64_t index, const char* path, const uint8_t* p, int64_t n) {
    byn_fuzz_write(path, p, n);
    char text[24];
    snprintf(text, sizeof text, "%lld", (long long)index);
    byn_str args[3] = {
        {(const uint8_t*)"--fuzz", 6}, {(const uint8_t*)text, (int64_t)strlen(text)}, {(const uint8_t*)path, (int64_t)strlen(path)}};
    byn_process out = {0, {NULL, 0}, {NULL, 0}};
    uint32_t r = byn_io_run_impl(self, args, 3, NULL, NULL, -1, NULL, NULL, NULL, 0, -1, true, &out, NULL, &byn_general);
    byn_release(&byn_general, (void*)out.out.ptr);
    byn_release(&byn_general, (void*)out.err.ptr);
    if (r == BYN_IO_SIGNALED) return true;
    if (r != 0) byn_panic("cannot run an input of the fuzz test: the test program did not start", NULL, 0);
    return out.exit_code != 0;
}

/* `p` (`n` bytes) as a quoted string: `"` and `\` escaped, `\n`, `\r`, `\t`, other controls as `\u{h}`; other code points kept. */
static void byn_fuzz_print(const uint8_t* p, int64_t n) {
    putchar('"');
    for (int64_t i = 0; i < n; i++) {
        uint8_t b = p[i];
        if (b == '"' || b == '\\') printf("\\%c", b);
        else if (b == '\n') printf("\\n");
        else if (b == '\r') printf("\\r");
        else if (b == '\t') printf("\\t");
        else if (b < 0x20 || b == 0x7f) printf("\\u{%x}", b);
        else putchar(b);
    }
    putchar('"');
}

/* The length of the code point starting with byte `b` of valid UTF-8. */
static int64_t byn_fuzz_rune_len(uint8_t b) { return b < 0x80 ? 1 : b < 0xE0 ? 2 : b < 0xF0 ? 3 : 4; }

bool byn_fuzz_check(int64_t index, const char* title) {
    byn_str self;
    if (!byn_rt_executable_path(&self, &byn_general)) byn_panic("cannot run an input of the fuzz test: no path to the test program", NULL, 0);
    char dir[96];
    const char* id = getenv("BAYAN_TEST_RUN_ID");
    size_t idn = id ? strlen(id) : 0;
    bool digits = idn > 0 && idn <= 32;
    for (size_t i = 0; digits && i < idn; i++) digits = id[i] >= '0' && id[i] <= '9';
    int dn = digits ? snprintf(dir, sizeof dir, "tmp/test-%s-%lld/", id, (long long)index)
                    : snprintf(dir, sizeof dir, "tmp/fuzz-%lld/", (long long)byn_rt_process_id());
    if (byn_io_create_directory((byn_str){(const uint8_t*)dir, dn}) != 0) byn_panic("cannot create the directory for fuzz inputs", NULL, 0);
    char path[128];
    snprintf(path, sizeof path, "%sfuzz-input", dir);
    uint64_t state = 0xCBF29CE484222325ull;
    for (const unsigned char* p = (const unsigned char*)title; *p; p++) state = (state ^ *p) * 0x100000001B3ull;
    enum { BYN_FUZZ_MAX = 256 * 4 };
    uint8_t input[BYN_FUZZ_MAX];
    int64_t len = 0;
    int64_t failed = -1;
    const int64_t npieces = (int64_t)(sizeof byn_fuzz_pieces / sizeof byn_fuzz_pieces[0]);
    for (int64_t k = 0; k < BYN_FUZZ_INPUTS && failed < 0; k++) {
        len = 0;
        if (k > 0) {
            int64_t most = 1 + k / 2 < 256 ? 1 + k / 2 : 256;
            int64_t runes = (int64_t)(byn_property_next(&state) % (uint64_t)(most + 1));
            for (int64_t r = 0; r < runes; r++) {
                uint64_t x = byn_property_next(&state);
                uint64_t kind = x % 4;
                if (kind == 0) input[len++] = (uint8_t)('a' + (x >> 8) % 26);
                else if (kind == 1) input[len++] = (uint8_t)('0' + (x >> 8) % 10);
                else {
                    const char* piece = byn_fuzz_pieces[(x >> 8) % (uint64_t)npieces];
                    /* "\x00" is one NUL byte, which strlen would read as empty */
                    size_t pn = piece[0] == 0 ? 1 : strlen(piece);
                    memcpy(input + len, piece, pn);
                    len += (int64_t)pn;
                }
            }
        }
        if (byn_fuzz_fails(self, index, path, input, len)) failed = k;
    }
    if (failed < 0) {
        byn_release(&byn_general, (void*)self.ptr);
        return true;
    }
    char kept[128];
    snprintf(kept, sizeof kept, "%sfuzz-first", dir);
    byn_fuzz_write(kept, input, len);
    int64_t firstLen = len;
    uint8_t first[BYN_FUZZ_MAX];
    memcpy(first, input, (size_t)len);
    /* minimize: remove a run of `chunk` code points at each place, halving `chunk` down to 1 */
    int64_t runs = 0;
    int64_t removed = 0;
    int64_t runes = 0;
    for (int64_t i = 0; i < len; i += byn_fuzz_rune_len(input[i])) runes++;
    for (int64_t chunk = runes / 2 > 0 ? runes / 2 : 1; chunk >= 1 && runs < BYN_FUZZ_RUNS; chunk /= 2) {
        int64_t at = 0; /* the byte offset of the run's first code point */
        while (at < len && runs < BYN_FUZZ_RUNS) {
            int64_t end = at;
            for (int64_t c = 0; c < chunk && end < len; c++) end += byn_fuzz_rune_len(input[end]);
            uint8_t candidate[BYN_FUZZ_MAX];
            memcpy(candidate, input, (size_t)at);
            memcpy(candidate + at, input + end, (size_t)(len - end));
            runs++;
            if (byn_fuzz_fails(self, index, path, candidate, len - (end - at))) {
                memcpy(input, candidate, (size_t)(len - (end - at)));
                len -= end - at;
                removed++;
            } else {
                at = end;
            }
        }
        if (chunk == 1) break;
    }
    byn_release(&byn_general, (void*)self.ptr);
    char smallest[128];
    snprintf(smallest, sizeof smallest, "%sfuzz-smallest", dir);
    byn_fuzz_write(smallest, input, len);
    byn_stdout_flush();
    printf("fuzz failed on input %lld of %d, %lld bytes, kept in %s: ", (long long)failed + 1, BYN_FUZZ_INPUTS, (long long)firstLen, kept);
    byn_fuzz_print(first, firstLen);
    printf("\nsmallest failing input, after %lld removal%s, %lld bytes, kept in %s: ", (long long)removed, removed == 1 ? "" : "s",
           (long long)len, smallest);
    byn_fuzz_print(input, len);
    printf("\n");
    fflush(stdout);
    byn_fuzz_bytes = (uint8_t*)malloc(len > 0 ? (size_t)len : 1);
    if (!byn_fuzz_bytes) byn_panic("out of memory", NULL, 0);
    memcpy(byn_fuzz_bytes, input, (size_t)len);
    byn_fuzz_len = len;
    byn_property_rerun = true;
    return false;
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
        if (byn_pipe(pipes[made]) != 0) {
            err = byn_io_error(errno);
            break;
        }
    if (err != 0)
        for (int i = 0; i < made; i++) {
            close(pipes[i][0]);
            close(pipes[i][1]);
        }
    pid_t pid = 0;
    int slot = 0; /* the child's entry in byn_groups, when it leads a group */
    if (err == 0) {
        int in = npipes == 3 ? pipes[2][0] : -1;
        /* With a timeout the child leads its own process group, so the kill reaches its children too; without one it
         * stays in ours, where it keeps terminal job control (a new group reading a shared terminal would get SIGTTIN).
         * A `runGroup` child leads its own group too, with no timeout. Either group is listed for forwarding: the
         * forwarded signals are blocked from before the start until the entry is written. A full list refuses the start.
         * The child always starts with an empty mask (§13.11): a worker thread blocks every signal, and a child that
         * inherited that could not be ended by SIGTERM. */
        bool group = timeout_ms >= 0 || run_group;
        sigset_t forward;
        sigset_t mask;
        sigset_t none;
        sigemptyset(&none);
        byn_forward_set(&forward);
        if (group) {
            pthread_sigmask(SIG_BLOCK, &forward, &mask);
            slot = byn_group_reserve();
        }
        int rc;
#ifdef __linux__
        /* Linux: a timed child always forks, for PR_SET_PDEATHSIG (decision 2026-12-03-016 item 4). */
        bool fork_path = group;
#else
        bool fork_path = run_group;
#endif
        if (slot < 0) rc = EAGAIN;
        else rc = byn_spawn_posix(&a, fork_path, group, false, timeout_ms >= 0, &none, in, pipes[0][1], pipes[1][1], &pid);
        if (group) {
            if (slot >= 0) byn_group_add(slot, rc == 0 ? pid : 0, run_group);
            pthread_sigmask(SIG_SETMASK, &mask, NULL);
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
    byn_nosigpipe quiet;
    int64_t sent = 0;
    if (npipes == 3) {
        if (ninput == 0) close(pipes[2][1]);
        else {
            fds[2].fd = pipes[2][1];
            fcntl(fds[2].fd, F_SETFL, fcntl(fds[2].fd, F_GETFL) | O_NONBLOCK);
            byn_nosigpipe_begin(&quiet, fds[2].fd);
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
    if (npipes == 3 && ninput > 0) byn_nosigpipe_end(&quiet);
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
        pthread_sigmask(SIG_BLOCK, &forward, &mask);
        pid_t done = waitpid(pid, &status, WNOHANG);
        int e = errno;
        if (done == pid) byn_group_remove(&slot);
        pthread_sigmask(SIG_SETMASK, &mask, NULL);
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
        pthread_sigmask(SIG_BLOCK, &forward, &mask);
        byn_group_remove(&slot);
        pthread_sigmask(SIG_SETMASK, &mask, NULL);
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
        pthread_sigmask(SIG_BLOCK, &forward, &mask);
        byn_group_remove(&slot);
        while (!failed && waitpid(pid, &status, 0) < 0)
            if (errno != EINTR) failed = true;
        pthread_sigmask(SIG_SETMASK, &mask, NULL);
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
    /* QueryPerformanceCounter and QueryPerformanceFrequency cannot fail on Windows XP and later. */
    LARGE_INTEGER count;
    LARGE_INTEGER freq;
    if (!QueryPerformanceCounter(&count) || !QueryPerformanceFrequency(&freq) || freq.QuadPart <= 0)
        byn_panic("cannot read the monotonic clock", NULL, 0);
    int64_t c = count.QuadPart;
    int64_t f = freq.QuadPart;
    return c / f * 1000000000 + c % f * 1000000000 / f;
#else
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) byn_panic("cannot read the monotonic clock", NULL, 0);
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
   deep recursion (the checker on a type that expands without end, BYN2037) reaches its own limit before the guard page. */
#define BYN_FIBER_MAIN_STACK ((size_t)64 << 20)

#if defined(_WIN32)
#define BYN_FIBER_WINDOWS
#elif defined(BYN_FIBER_THREAD)
/* Fil-C rejects inline assembly and has no ucontext, so under it (and under BYN_FIBER_FORCE_THREAD) each fiber is an OS
 * thread that runs only while it holds its carrier's baton; bayan-rt.h decides it, and bayan-rt.c keeps per-worker
 * state in byn_fiber_carrier so multiple workers still run concurrently. */
#include <sys/resource.h>
#elif defined(__x86_64__) || defined(__aarch64__)
#define BYN_FIBER_ASM
#include <sys/mman.h>
#include <sys/resource.h>
#ifndef MAP_ANON
#define MAP_ANON 0x1000 /* <sys/mman.h> hides it under _POSIX_C_SOURCE on macOS; the value is the macOS header's */
#endif
/* GCC has no __has_feature and fails on `defined(__has_feature) && __has_feature(...)` in one #if: test it nested. */
#if defined(__SANITIZE_ADDRESS__)
#define BYN_ASAN_ON 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define BYN_ASAN_ON 1
#endif
#endif
#if defined(BYN_ASAN_ON)
#define BYN_FIBER_ASAN /* the hand-written stack switch is annotated for ASan */
#include <sanitizer/asan_interface.h>
#include <sanitizer/common_interface_defs.h>
#endif
#if defined(__SANITIZE_THREAD__)
#define BYN_TSAN_ON 1
#elif defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define BYN_TSAN_ON 1
#endif
#endif
#if defined(BYN_TSAN_ON)
#define BYN_FIBER_TSAN /* TSan keeps a shadow call stack per fiber, so it is told each switch */
/* declared here: zig's clang ships no <sanitizer/tsan_interface.h> */
void* __tsan_get_current_fiber(void);
void* __tsan_create_fiber(unsigned flags);
void __tsan_destroy_fiber(void* fiber);
void __tsan_switch_to_fiber(void* fiber, unsigned flags);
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
    byn_panic_catch_frame* panic_catch;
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
#if defined(BYN_FIBER_ASAN)
    const void* asan_bottom; /* its stack bounds for ASan; the thread's are recorded when a fiber first arrives from it */
    size_t asan_size;
#endif
#if defined(BYN_FIBER_TSAN)
    void* tsan; /* TSan's state for it; a thread's own is recorded when it first switches away */
#endif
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

#elif defined(BYN_FIBER_THREAD)

/* A fiber is an OS thread with `size` bytes of stack. It runs while its `run` is set and waits on `turn` otherwise;
 * `run` and `dead` are read and written only under carrier->baton, which only a handoff holds. */
struct byn_fiber {
    byn_fiber* creator;
    byn_fiber_fn* fn;
    void* arg;
    bool done;
    byn_fiber_carrier* carrier;
    pthread_t thread;
    pthread_cond_t turn;
    bool run;
    bool dead; /* destroyed before it was done: it leaves when woken */
    BYN_FIBER_SCHED_FIELDS
};

static size_t byn_fiber_page(void) {
    static size_t page;
    size_t got = __atomic_load_n(&page, __ATOMIC_RELAXED);
    if (!got) {
        long n = sysconf(_SC_PAGESIZE);
        got = n > 0 ? (size_t)n : 4096;
        __atomic_store_n(&page, got, __ATOMIC_RELAXED);
    }
    return got;
}

static byn_fiber* byn_fiber_thread_ptr(void) {
    byn_fiber_carrier* c = byn_carrier_now();
    if (!c->fiber_thread) {
        byn_fiber* ft = calloc(1, sizeof *ft);
        if (!ft) byn_panic("out of memory", NULL, 0);
        if (pthread_cond_init(&ft->turn, NULL) != 0) {
            free(ft);
            byn_panic("out of memory", NULL, 0);
        }
        ft->carrier = c;
        c->fiber_thread = ft;
    }
    return c->fiber_thread;
}

static void byn_fiber_thread_free(byn_fiber* f) {
    pthread_cond_destroy(&f->turn);
    free(f);
}

#else

struct byn_fiber {
    byn_fiber* creator;
    bool done;
    BYN_FIBER_SCHED_FIELDS
};

#endif

/* The thread itself, as the creator of the fibers it creates; byn_fiber_now is NULL while it runs. */
#ifndef BYN_FIBER_THREAD
static _Thread_local byn_fiber byn_fiber_thread;
static _Thread_local byn_fiber* byn_fiber_now;
#endif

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
    s->panic_catch = byn_panic_catch_top;
    s->context = byn_context;
    s = &to->saved;
    byn_panicking = s->panicking;
    if (s->panicking && s->panic_now.message.ptr == (const uint8_t*)byn_panic_text)
        memcpy(byn_panic_text, s->panic_text, (size_t)s->panic_now.message.len);
    byn_panic_now = s->panic_now;
    byn_panic_file = s->panic_file;
    byn_panic_line = s->panic_line;
    byn_panic_handlers = s->panic_handlers;
    byn_panic_catch_top = s->panic_catch;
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

#if defined(BYN_FIBER_ASAN)
/* The fiber that made the switch now arriving; if it is the thread, the bounds ASan reports are the thread stack's. */
static _Thread_local byn_fiber* byn_fiber_asan_from;

static void byn_fiber_asan_finish(void* fake) {
    const void* bottom;
    size_t size;
    __sanitizer_finish_switch_fiber(fake, &bottom, &size);
    if (byn_fiber_asan_from == &byn_fiber_thread && !byn_fiber_thread.asan_bottom) {
        byn_fiber_thread.asan_bottom = bottom;
        byn_fiber_thread.asan_size = size;
    }
}
#endif

static void byn_fiber_start(byn_fiber* f) {
#if defined(BYN_FIBER_ASAN)
    byn_fiber_asan_finish(NULL);
#endif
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
#if defined(BYN_FIBER_ASAN)
    __asan_unpoison_memory_region(base + page, size); /* a cached stack still carries its last fiber's poisoned frames */
#endif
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
#if defined(BYN_FIBER_ASAN)
    f->asan_bottom = base + page;
    f->asan_size = size;
#endif
#if defined(BYN_FIBER_TSAN)
    f->tsan = __tsan_create_fiber(0);
#endif
    return f;
}

void byn_fiber_switch(byn_fiber* to) {
    byn_fiber* from = byn_fiber_self();
    if (to == from) return;
    if (to->done) byn_panic("switch to a finished fiber", NULL, 0);
    byn_fiber_swap_state(from, to);
    byn_fiber_now = to == &byn_fiber_thread ? NULL : to;
#if defined(BYN_FIBER_ASAN)
    void* fake = NULL;
    byn_fiber_asan_from = from;
    __sanitizer_start_switch_fiber(from->done ? NULL : &fake, to->asan_bottom, to->asan_size);
#endif
#if defined(BYN_FIBER_TSAN)
    if (!from->tsan) from->tsan = __tsan_get_current_fiber();
    __tsan_switch_to_fiber(to->tsan, 0); /* 0: the switch orders the two fibers */
#endif
    byn_fiber_swap(&from->sp, to->sp);
#if defined(BYN_FIBER_ASAN)
    byn_fiber_asan_finish(fake);
#endif
}

void byn_fiber_destroy(byn_fiber* f) {
    if (f == byn_fiber_self()) byn_panic("destroy of the running fiber", NULL, 0);
#if defined(BYN_FIBER_TSAN)
    __tsan_destroy_fiber(f->tsan);
#endif
    if (f->size == BYN_FIBER_STACK && byn_fiber_cached < BYN_FIBER_CACHE_MAX) byn_fiber_cache[byn_fiber_cached++] = f->base;
    else munmap(f->base, byn_fiber_page() + f->size);
}

void* byn_fiber_guard(const byn_fiber* f) {
    return f->base;
}

#elif defined(BYN_FIBER_THREAD)

/* With carrier->baton held: waits until it is f's turn; a fiber destroyed before it was done leaves its thread here,
 * touching nothing shared, its stack dropped unwound as the ASM backend drops one. */
static void byn_fiber_wait(byn_fiber* f) {
    byn_fiber_carrier* c = f->carrier;
    while (!f->run) pthread_cond_wait(&f->turn, &c->baton);
    if (f->dead) {
        pthread_mutex_unlock(&c->baton);
        pthread_exit(NULL);
    }
}

static void* byn_fiber_start(void* p) {
    byn_fiber* f = p;
    byn_carrier_self = f->carrier;
    pthread_mutex_lock(&f->carrier->baton);
    byn_fiber_wait(f);
    pthread_mutex_unlock(&f->carrier->baton);
    f->fn(f->arg);
    f->done = true;
    byn_fiber_return(); /* hands off without waiting, as f is done */
    return NULL;
}

size_t byn_fiber_main_stack(void) {
    struct rlimit rl;
    if (getrlimit(RLIMIT_STACK, &rl) == 0 && rl.rlim_cur != RLIM_INFINITY && rl.rlim_cur > BYN_FIBER_MAIN_STACK)
        return ((size_t)rl.rlim_cur + byn_fiber_page() - 1) & ~(byn_fiber_page() - 1);
    return BYN_FIBER_MAIN_STACK;
}

byn_fiber* byn_fiber_create_sized(byn_fiber_fn* fn, void* arg, size_t size) {
    byn_fiber_carrier* c = byn_carrier_now();
    (void)byn_fiber_thread_ptr(); /* ensure the carrier's root fiber and its turn condvar exist */
    byn_fiber* f = calloc(1, sizeof *f);
    if (!f) byn_panic("out of memory", NULL, 0);
    f->creator = byn_fiber_self();
    f->fn = fn;
    f->arg = arg;
    f->carrier = c;
    f->saved = (byn_fiber_saved){.context = byn_context};
    if (pthread_cond_init(&f->turn, NULL) != 0) {
        free(f);
        byn_panic("out of memory", NULL, 0);
    }
    pthread_attr_t attr;
    int rc = pthread_attr_init(&attr);
    if (rc == 0) {
        size_t page = byn_fiber_page();
        size_t stack = (size + page - 1) & ~(page - 1);
#ifdef PTHREAD_STACK_MIN
        if (stack < (size_t)PTHREAD_STACK_MIN) stack = (size_t)PTHREAD_STACK_MIN;
#endif
        rc = pthread_attr_setstacksize(&attr, stack);
        if (rc == 0) rc = pthread_create(&f->thread, &attr, byn_fiber_start, f);
        pthread_attr_destroy(&attr);
    }
    if (rc != 0) {
        pthread_cond_destroy(&f->turn);
        free(f);
        byn_panic("cannot start a thread for a fiber", NULL, 0);
    }
    return f;
}

void byn_fiber_switch(byn_fiber* to) {
    byn_fiber* from = byn_fiber_self();
    if (to == from) return;
    if (to->done) byn_panic("switch to a finished fiber", NULL, 0);
    byn_fiber_carrier* c = from->carrier;
    byn_fiber_swap_state(from, to);
    byn_fiber_now = to == &byn_fiber_thread ? NULL : to;
    pthread_mutex_lock(&c->baton);
    to->run = true;
    pthread_cond_signal(&to->turn);
    from->run = false;
    if (!from->done) byn_fiber_wait(from);
    pthread_mutex_unlock(&c->baton);
}

void byn_fiber_destroy(byn_fiber* f) {
    if (f == byn_fiber_self()) byn_panic("destroy of the running fiber", NULL, 0);
    byn_fiber_carrier* c = f->carrier;
    if (!f->done) {
        pthread_mutex_lock(&c->baton);
        f->dead = true;
        f->run = true;
        pthread_cond_signal(&f->turn);
        pthread_mutex_unlock(&c->baton);
    }
    pthread_join(f->thread, NULL);
    pthread_cond_destroy(&f->turn);
    free(f);
}

void* byn_fiber_guard(const byn_fiber* f) {
    (void)f;
    return NULL;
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
    /* Io.Hosted (spec §18.1 rule 23): the host and the helper thread; while `turning`, the loop runs at most
     * `turn_left` more fibers and then switches back to `turn_caller`, the fiber that called byn_io_turn. */
    struct byn_hosted* hosted;
    bool turning;
    int turn_left;
    byn_fiber* turn_caller;
} byn_sched_state;

#if defined(BYN_FIBER_THREAD)
static byn_sched_state* byn_sched_outermost_ptr(void) {
    byn_fiber_carrier* c = byn_carrier_now();
    if (!c->sched_outermost) {
        c->sched_outermost = calloc(1, sizeof *c->sched_outermost);
        if (!c->sched_outermost) byn_panic("out of memory", NULL, 0);
    }
    return c->sched_outermost;
}
#else
static _Thread_local byn_sched_state byn_sched_outermost;
static _Thread_local byn_sched_state* byn_sched_current;
#endif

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
#define BYN_PARK_LOCK 11 /* byn_async_mutex_lock: its turn at an AsyncMutex (spec 027 P14); chan_wait is its node */
#define BYN_PARK_SIGNAL 12 /* SignalReceiver.receive on Windows (Q1406) */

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
static void byn_async_mutex_unpark(byn_fiber* f);
#ifdef _WIN32
static void byn_sigrecv_unpark(byn_fiber* f);
#endif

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
#define BYN_MSG_CHILD_END 7 /* p: a `.compute` child's record; its child ended, run the scope's bookkeeping (P6) */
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
    int64_t posters; /* atomic: threads about to post a message after releasing another lock */
    int64_t delivered; /* atomic, for tests */
    int64_t dropped;
#ifdef _WIN32
    HANDLE thread;
    HANDLE iocp; /* its completion port; worker 0's is its thread's byn_loop_iocp */
#else
    pthread_t thread;
    int wake[2]; /* its wake pipe; worker 0's is its thread's byn_loop_wake */
#endif
    /* Owner thread only: its resident fibers by id, open addressing with linear probing (NULL empty). */
    byn_fiber** table;
    int64_t tcap;
    int64_t tcount;
    bool canceling;
};

/* This thread's worker (NULL outside any set) and its innermost set. */
#ifndef BYN_FIBER_THREAD
static _Thread_local byn_worker* byn_worker_now;
static _Thread_local struct byn_worker_set* byn_worker_set_now;
#endif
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

static void byn_worker_remote_add(byn_worker* w, int64_t delta);

/* A fiber made by byn_sched_spawn on this thread: its id unless the placing worker gave one, its home and its entry in
 * the home's resident table. A remote placement counted it already (byn_worker_spawn). */
static void byn_worker_adopt(byn_fiber* f, uint64_t id, bool counted) {
    f->id = id ? id : (uint64_t)byn_atomic_add((int64_t*)&byn_fiber_next_id, 1);
    f->home = byn_worker_now;
    f->park_seq = 0;
    f->wake_seq = 0;
    f->wake_posted = 0;
    if (!f->home) return;
    if (!counted) {
        byn_atomic_add(&f->home->resident, 1);
        byn_worker_remote_add(f->home, 1);
    }
    byn_worker_table_put(f->home, f);
}

/* A fiber of this thread ended: it leaves its home's table and count, so a later message for its id is dropped. */
static void byn_worker_forget(byn_fiber* f) {
    byn_worker* home = f->home;
    if (!home) return;
    byn_worker_table_drop(home, f);
    byn_atomic_add(&home->resident, -1);
    f->home = NULL;
    byn_worker_remote_add(home, -1);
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
#ifndef BYN_FIBER_THREAD
static _Thread_local bool byn_sched_seeded;
static _Thread_local uint64_t byn_sched_rng;
#endif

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
        && (where == BYN_PARK_SCOPE || where == BYN_PARK_CHANNEL || where == BYN_PARK_STDIN || where == BYN_PARK_LOCK))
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
#ifndef BYN_FIBER_THREAD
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
#endif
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
    if (byn_pipe(p) != 0) {
        pthread_mutex_unlock(&byn_wake_lock);
        byn_panic("cannot create the wake pipe", NULL, 0);
    }
    for (int i = 0; i < 2; i++) {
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

/* `SignalReceiver.receive()` (§13.11): the next case, parking on the receiver's pipe while none is pending; -2 when the
 * wait was canceled. Under Io.Blocking nothing else can raise one, so a wait panics at once (§13.1). */
int64_t byn_sigrecv_receive(byn_sigrecv* r) {
    for (;;) {
        int64_t k = byn_sigrecv_take(r);
        if (k >= 0) return k;
        if (byn_sched_state_now()->kind == BYN_IO_BLOCKING) {
            byn_fiber* f = byn_fiber_self();
            f->waits_on = "SignalReceiver.receive";
            byn_sched_deadlock(f);
        }
        int ready = 0;
        if (byn_sched_wait_fd(byn_sigrecv_fd(r), BYN_WAIT_READ, &ready) != 0) return -2;
    }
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
/* A Windows console signal arrived for an open SignalReceiver (Q1406; no OVERLAPPED). */
#define BYN_LOOP_KEY_SIGNAL 5
/* Io.Hosted helper thread control wake (Q1403; no OVERLAPPED). */
#define BYN_LOOP_KEY_HOSTED_CTL 6
/* A failed overlapped I/O packet re-posted by the Io.Hosted helper (err stored in byn_loop_io.err). */
#define BYN_LOOP_KEY_IO_ERR 7

static void byn_stdin_win_dispatch(void);
static bool byn_stdin_win_busy(void);
static void byn_sigrecv_win_dispatch(void);
static _Thread_local int64_t byn_loop_signal_waiters;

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
    HANDLE iocp;
    volatile LONG posted;
    bool exited;
    int status;
    byn_fiber* f;
} byn_loop_child;

static HANDLE byn_loop_main_iocp;
static volatile LONG byn_loop_main_claimed;
static _Thread_local HANDLE byn_loop_iocp;
static _Thread_local byn_loop_io* byn_loop_ios;
static _Thread_local int64_t byn_loop_nios;
static _Thread_local byn_loop_child** byn_loop_children;
static _Thread_local int64_t byn_loop_nchildren;
static _Thread_local int64_t byn_loop_childcap;
static _Thread_local int64_t byn_loop_child_waiters;

/* The primary loop's completion port, shared so another thread's byn_sched_wake() reaches it. */
static HANDLE byn_loop_main_port(void) {
    HANDLE p = (HANDLE)InterlockedCompareExchangePointer((PVOID volatile*)&byn_loop_main_iocp, NULL, NULL);
    if (p) return p;
    HANDLE fresh = CreateIoCompletionPort(INVALID_HANDLE_VALUE, NULL, 0, 1);
    if (!fresh) byn_panic("cannot create the completion port", NULL, 0);
    HANDLE prev = (HANDLE)InterlockedCompareExchangePointer((PVOID volatile*)&byn_loop_main_iocp, fresh, NULL);
    if (prev) {
        CloseHandle(fresh);
        return prev;
    }
    return fresh;
}

/* The thread's completion port, created on first use; worker threads close theirs on join. */
static HANDLE byn_loop_port(void) {
    if (byn_loop_iocp) return byn_loop_iocp;
    if ((!byn_worker_now || !byn_worker_now->own) && InterlockedCompareExchange(&byn_loop_main_claimed, 1, 0) == 0) {
        byn_loop_iocp = byn_loop_main_port();
        return byn_loop_iocp;
    }
    HANDLE p = CreateIoCompletionPort(INVALID_HANDLE_VALUE, NULL, 0, 1);
    if (!p) byn_panic("cannot create the completion port", NULL, 0);
    byn_loop_iocp = p;
    return p;
}

void byn_sched_wake(void) {
    if (!PostQueuedCompletionStatus(byn_loop_main_port(), 0, BYN_LOOP_KEY_WAKE, NULL)) byn_panic("cannot post a wake", NULL, 0);
}

static bool byn_loop_busy(void) {
    return byn_loop_nios > 0 || byn_loop_child_waiters > 0 || byn_stdin_win_busy() || byn_loop_signal_waiters > 0;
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
    if (key == BYN_LOOP_KEY_IO || key == BYN_LOOP_KEY_IO_ERR) {
        byn_loop_io* w = (byn_loop_io*)ov;
        if (key == BYN_LOOP_KEY_IO_ERR) {
            ok = FALSE;
            err = w->err;
        }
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
    } else if (key == BYN_LOOP_KEY_SIGNAL) {
        byn_sigrecv_win_dispatch();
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
    PostQueuedCompletionStatus(c->iocp, 0, BYN_LOOP_KEY_CHILD, (OVERLAPPED*)c);
}

uint32_t byn_sched_wait_child(int pid, int* status) {
    byn_sched_check("child wait outside a scheduled fiber");
    if (byn_fiber_self()->cancel) return BYN_STATUS_CANCELED;
    byn_loop_child* c = byn_loop_children[byn_loop_find_child(pid)];
    if (!c->exited) {
        if (c->f) byn_panic("two waits for one child", NULL, 0);
        c->iocp = byn_loop_port();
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
        c->iocp = byn_loop_port();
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

/* ── Signals on Windows (§13.11, Q1406) ─────────────────────────────────── */
/* Console events map CTRL_C_EVENT / CTRL_BREAK_EVENT -> Signal.interrupt (3) and
 * CTRL_CLOSE_EVENT / CTRL_LOGOFF_EVENT / CTRL_SHUTDOWN_EVENT -> Signal.terminate (4).
 * Other cases (including resize = 0) are accepted and exclusively claimed across open
 * receivers, even though Windows console events do not raise them. */
struct byn_sigrecv {
    uint32_t claimed; /* bit k: this receiver owns case k (0..6) */
    uint32_t pending; /* bit k: case k arrived and was not received (§13.11: repeats coalesce) */
    HANDLE iocp;      /* owning worker thread's completion port */
    byn_fiber* waiter; /* parked fiber waiting in receive(), or NULL */
    bool receiving;    /* a fiber is inside byn_sigrecv_receive() */
    bool linked;       /* linked in thread-local byn_sig_waiters while parked */
    bool closed;
    int refs;          /* 1 until close(), +1 while byn_sigrecv_receive() holds a reference */
    struct byn_sigrecv* wait_next; /* link in thread-local byn_sig_waiters while parked */
};

static byn_lock byn_signal_lock = BYN_LOCK_INIT;
static byn_sigrecv* byn_signal_owner[7];
static bool byn_console_ctrl_installed;
static _Thread_local byn_sigrecv* byn_sig_waiters;

static void byn_console_ctrl_install(void) {
    byn_lock_take(&byn_signal_lock);
    if (!byn_console_ctrl_installed) {
        SetConsoleCtrlHandler(byn_console_ctrl, TRUE);
        byn_console_ctrl_installed = true;
    }
    byn_lock_give(&byn_signal_lock);
}

static int byn_win_signal_case(DWORD type) {
    switch (type) {
    case CTRL_C_EVENT:
    case CTRL_BREAK_EVENT:
        return 3; /* Signal.interrupt */
    case CTRL_CLOSE_EVENT:
    case CTRL_LOGOFF_EVENT:
    case CTRL_SHUTDOWN_EVENT:
        return 4; /* Signal.terminate */
    default:
        return -1;
    }
}

static bool byn_win_signal_deliver(DWORD type) {
    int k = byn_win_signal_case(type);
    if (k < 0) return false;
    HANDLE wake_iocp = NULL;
    byn_lock_take(&byn_signal_lock);
    byn_sigrecv* r = byn_signal_owner[k];
    if (!r || r->closed) {
        byn_lock_give(&byn_signal_lock);
        return false;
    }
    r->pending |= (1u << k);
    wake_iocp = r->iocp;
    byn_lock_give(&byn_signal_lock);
    if (wake_iocp) PostQueuedCompletionStatus(wake_iocp, 0, BYN_LOOP_KEY_SIGNAL, NULL);
    return true;
}

uint32_t byn_signals_open(uint32_t cases, int64_t capacity, byn_sigrecv** out, const char* file, int line) {
    if (capacity < 1) byn_panic("a signal receiver's capacity must be at least 1", file, line);
    *out = NULL;
    uint32_t want = cases & 0x7Fu;
    HANDLE port = byn_loop_port();
    byn_sigrecv* r = (byn_sigrecv*)calloc(1, sizeof *r);
    if (!r) byn_panic("out of memory", NULL, 0);
    r->claimed = want;
    r->iocp = port;
    r->refs = 1;

    byn_lock_take(&byn_signal_lock);
    for (int k = 0; k < 7; k++) {
        if ((want & (1u << k)) && byn_signal_owner[k]) {
            byn_lock_give(&byn_signal_lock);
            free(r);
            return BYN_IO_ALREADY_EXISTS;
        }
    }
    for (int k = 0; k < 7; k++) {
        if (want & (1u << k)) byn_signal_owner[k] = r;
    }
    if (!byn_console_ctrl_installed) {
        SetConsoleCtrlHandler(byn_console_ctrl, TRUE);
        byn_console_ctrl_installed = true;
    }
    byn_lock_give(&byn_signal_lock);
    *out = r;
    return 0;
}

static int64_t byn_sigrecv_take_locked(byn_sigrecv* r) {
    for (int k = 0; k < 7; k++) {
        if (r->pending & (1u << k)) {
            r->pending &= ~(1u << k);
            return k;
        }
    }
    return -1;
}

int64_t byn_sigrecv_take(byn_sigrecv* r) {
    if (!r) return -1;
    byn_lock_take(&byn_signal_lock);
    int64_t k = byn_sigrecv_take_locked(r);
    byn_lock_give(&byn_signal_lock);
    return k;
}

static void byn_sigrecv_free(byn_sigrecv* r) {
    free(r);
}

static void byn_sigrecv_waiter_unlink_locked(byn_sigrecv* r) {
    if (!r->linked) return;
    for (byn_sigrecv** p = &byn_sig_waiters; *p; p = &(*p)->wait_next) {
        if (*p == r) {
            *p = r->wait_next;
            r->wait_next = NULL;
            r->linked = false;
            byn_loop_signal_waiters--;
            return;
        }
    }
}

static void byn_sigrecv_win_dispatch(void) {
    byn_fiber* to_wake[8];
    for (;;) {
        int nwake = 0;
        byn_lock_take(&byn_signal_lock);
        byn_sigrecv** p = &byn_sig_waiters;
        while (*p && nwake < 8) {
            byn_sigrecv* r = *p;
            if (r->pending != 0 || r->closed) {
                *p = r->wait_next;
                r->wait_next = NULL;
                r->linked = false;
                byn_loop_signal_waiters--;
                if (r->waiter) {
                    to_wake[nwake++] = r->waiter;
                    r->waiter = NULL;
                }
            } else {
                p = &r->wait_next;
            }
        }
        byn_lock_give(&byn_signal_lock);
        for (int i = 0; i < nwake; i++) {
            if (to_wake[i]->parked == BYN_PARK_SIGNAL) byn_sched_push(to_wake[i]);
        }
        if (nwake < 8) break;
    }
}

static void byn_sigrecv_unpark(byn_fiber* f) {
    byn_lock_take(&byn_signal_lock);
    for (byn_sigrecv** p = &byn_sig_waiters; *p; p = &(*p)->wait_next) {
        byn_sigrecv* r = *p;
        if (r->waiter == f) {
            *p = r->wait_next;
            r->wait_next = NULL;
            r->linked = false;
            r->waiter = NULL;
            byn_loop_signal_waiters--;
            break;
        }
    }
    byn_lock_give(&byn_signal_lock);
}

int64_t byn_sigrecv_receive(byn_sigrecv* r) {
    if (!r) return -1;
    byn_lock_take(&byn_signal_lock);
    if (r->closed) {
        byn_lock_give(&byn_signal_lock);
        return -1;
    }
    if (r->receiving) {
        byn_lock_give(&byn_signal_lock);
        byn_panic("two fibers receive from one signal receiver", NULL, 0);
    }
    r->receiving = true;
    r->refs++;
    byn_lock_give(&byn_signal_lock);

    int64_t res = -1;
    for (;;) {
        int64_t k = byn_sigrecv_take(r);
        if (k >= 0) {
            res = k;
            break;
        }
        if (byn_sched_state_now()->kind == BYN_IO_BLOCKING) {
            byn_lock_take(&byn_signal_lock);
            r->receiving = false;
            bool drop = (--r->refs == 0);
            byn_lock_give(&byn_signal_lock);
            if (drop) byn_sigrecv_free(r);
            byn_fiber* f = byn_fiber_self();
            f->waits_on = "SignalReceiver.receive";
            byn_sched_deadlock(f);
        }
        if (!byn_sched_in_fiber()) {
            byn_lock_take(&byn_signal_lock);
            r->receiving = false;
            bool drop = (--r->refs == 0);
            byn_lock_give(&byn_signal_lock);
            if (drop) byn_sigrecv_free(r);
            byn_sched_check("signal wait outside a scheduled fiber");
        }
        byn_fiber* f = byn_fiber_self();
        if (f->cancel) {
            res = -2;
            break;
        }
        HANDLE port = byn_loop_port();
        byn_lock_take(&byn_signal_lock);
        int64_t got = byn_sigrecv_take_locked(r);
        if (got >= 0) {
            res = got;
            byn_lock_give(&byn_signal_lock);
            break;
        }
        if (r->closed) {
            byn_lock_give(&byn_signal_lock);
            res = -1;
            break;
        }
        r->iocp = port;
        r->waiter = f;
        r->wait_next = byn_sig_waiters;
        byn_sig_waiters = r;
        r->linked = true;
        byn_loop_signal_waiters++;
        byn_lock_give(&byn_signal_lock);

        uint32_t st = byn_sched_park_on(BYN_PARK_SIGNAL, "SignalReceiver.receive");
        byn_lock_take(&byn_signal_lock);
        if (r->waiter == f) {
            byn_sigrecv_waiter_unlink_locked(r);
            r->waiter = NULL;
        }
        byn_lock_give(&byn_signal_lock);
        if (st != 0) {
            res = -2;
            break;
        }
    }

    byn_lock_take(&byn_signal_lock);
    r->receiving = false;
    bool drop = (--r->refs == 0);
    byn_lock_give(&byn_signal_lock);
    if (drop) byn_sigrecv_free(r);
    return res;
}

void byn_sigrecv_close(byn_sigrecv* r) {
    if (!r) return;
    HANDLE wake_iocp = NULL;
    bool drop = false;
    byn_lock_take(&byn_signal_lock);
    if (!r->closed) {
        for (int k = 0; k < 7; k++) {
            if ((r->claimed & (1u << k)) && byn_signal_owner[k] == r) {
                byn_signal_owner[k] = NULL;
            }
        }
        r->closed = true;
        if (r->waiter) wake_iocp = r->iocp;
        drop = (--r->refs == 0);
    }
    byn_lock_give(&byn_signal_lock);
    if (wake_iocp) PostQueuedCompletionStatus(wake_iocp, 0, BYN_LOOP_KEY_SIGNAL, NULL);
    if (drop) byn_sigrecv_free(r);
}

void byn_signals_stop_now(void) {
    /* No SIGSTOP on Windows; a no-op by design (§13.11). */
}
#endif

/* ── Workers: sets, threads, inboxes, placement (spec 027 P1, P2) ────────── */

static void byn_cancel_cell_local(byn_cancel_cell* c, byn_worker* w);
static void byn_fiber_cancel(byn_fiber* f, byn_scope* target);
static void byn_compute_end(byn_scope_child* c);

typedef struct byn_worker_set {
    int64_t nio;
    int64_t ncompute;
    int64_t blocking;
    int64_t remote_resident; /* atomic: fibers placed on io[1..] or compute[0..] and not yet ended */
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
    if (w->iocp) PostQueuedCompletionStatus(w->iocp, 0, BYN_LOOP_KEY_WAKE, NULL);
#else
    char b = 0;
    ssize_t put = write(w->wake[1], &b, 1);
    (void)put;
#endif
}

static void byn_worker_remote_add(byn_worker* w, int64_t delta) {
    if (!w->compute && w->index == 0) return;
    if (byn_atomic_add(&w->set->remote_resident, delta) == 0 && delta < 0 && w->set->io[0])
        byn_worker_wake(w->set->io[0]);
}

static void byn_sched_run_worker(void);

#ifdef _WIN32
/* Frees the calling thread's fiber cache and event-loop tables, as its thread ends. */
static void byn_worker_thread_release(void) {
    while (byn_fiber_cache) {
        byn_fiber* f = byn_fiber_cache;
        byn_fiber_cache = f->next;
        byn_fiber_cached--;
        DeleteFiber(f->handle);
        free(f);
    }
    if (IsThreadAFiber()) {
        ConvertFiberToThread();
        byn_fiber_thread.handle = NULL;
    }
    free(byn_loop_children);
    byn_loop_children = NULL;
    byn_loop_nchildren = byn_loop_childcap = 0;
}

static DWORD WINAPI byn_worker_main(void* p) {
    byn_worker* w = p;
    byn_worker_now = w;
    byn_worker_set_now = w->set;
    byn_loop_iocp = w->iocp;
    byn_sched_run_worker();
    int cached = byn_fiber_cache_count();
    byn_worker_thread_release();
    if (byn_worker_exit_hook) byn_worker_exit_hook(w->index, w->compute, cached, byn_fiber_cache_count());
    return 0;
}
#else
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
        w->iocp = CreateIoCompletionPort(INVALID_HANDLE_VALUE, NULL, 0, 1);
        if (!w->iocp) {
            byn_lock_give(&w->lock);
            byn_panic("cannot create the completion port", NULL, 0);
        }
        w->own = true;
        w->thread = CreateThread(NULL, 0, byn_worker_main, w, 0, NULL);
        if (!w->thread) {
            CloseHandle(w->iocp);
            w->iocp = NULL;
            byn_lock_give(&w->lock);
            byn_panic("cannot start a worker thread", NULL, 0);
        }
        byn_atomic_add(&byn_worker_alive, 1);
        byn_atomic_store(&w->started, 1);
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
        case BYN_MSG_CHILD_END:
            byn_atomic_add(&w->delivered, 1);
            byn_compute_end(m->p);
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
        if (byn_atomic_load(&s->remote_resident) > 0) return true;
    }
    /* Re-check worker 0's inbox after checking remote_resident (seq_cst): any remote fiber posts its wake/end
     * message to worker 0 (setting w->pending = 1) before decrementing remote_resident to 0. */
    return byn_atomic_load(&w->pending) != 0;
}

static void byn_sched_run_worker(void) {
    byn_sched_run();
}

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
#ifdef _WIN32
        byn_worker_now->iocp = byn_loop_port();
#else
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
#ifdef BYN_DEBUG
    /* Spec 027 T272: a debug program asked to (BAYAN_RT_TRACE_WORKERS=1) names each set's sizes on stderr. */
    const char* trace = getenv("BAYAN_RT_TRACE_WORKERS");
    if (trace && strcmp(trace, "1") == 0)
        fprintf(stderr, "workers: io %lld, compute %lld, blocking %lld\n", (long long)io, (long long)compute, (long long)blocking);
#endif
}

/* Stops and joins w if it started, then frees it. */
static void byn_worker_join(byn_worker* w) {
    while (byn_atomic_load(&w->posters) > 0) {
#ifdef _WIN32
        SwitchToThread();
#else
        sched_yield();
#endif
    }
    if (byn_atomic_load(&w->started)) {
#ifdef _WIN32
        byn_atomic_store(&w->stop, 1);
        byn_worker_post_msg(w, byn_msg_new(BYN_MSG_STOP, 0));
        if (WaitForSingleObject(w->thread, INFINITE) != WAIT_OBJECT_0) byn_panic("cannot join a worker thread", NULL, 0);
        CloseHandle(w->thread);
        w->thread = NULL;
        if (w->iocp) {
            CloseHandle(w->iocp);
            w->iocp = NULL;
        }
        byn_atomic_add(&byn_worker_alive, -1);
#else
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
    byn_worker_remote_add(w, 1);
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
        if (f->parked == BYN_PARK_CHANNEL || f->parked == BYN_PARK_STDIN || f->parked == BYN_PARK_LOCK) return f;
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

static void byn_io_hosted_turn_end(byn_sched_state* st);

/* The scheduler loop: runs the ready fibers, fires the timers due and waits for the earliest, until no fiber is
 * runnable, sleeping or parked on the event loop. Inside an Io.Hosted turn it runs at most the turn's budget of ready
 * fibers and never waits: with none left it switches back to the turn's caller (spec §18.1 rules 23, 24). */
static void byn_sched_loop(void) {
    for (;;) {
        byn_worker_drain();
        byn_sched_state* st = byn_sched_state_now();
        if (st->kind == BYN_IO_HOSTED && st->turning) {
            byn_fiber* f = st->turn_left > 0 ? byn_sched_pop() : NULL;
            if (!f) {
                byn_io_hosted_turn_end(st);
                continue;
            }
            st->turn_left--;
            f->creator = st->home;
            byn_fiber_switch(f);
            if (byn_fiber_done(f)) {
                byn_sched_live_unlink(f);
                byn_worker_forget(f);
                byn_fiber_destroy(f);
            }
            continue;
        }
        if (st->head && st->kind != BYN_IO_SIMULATED && byn_loop_busy()) byn_loop_poll(0); /* parked fibers wake while others keep running */
        for (byn_sched_state* a = st; a; a = a->outer)
            if (a == st || byn_sched_shares_clock(a, st)) byn_sched_fire(a);
        byn_fiber* f = byn_sched_pop();
        if (!f) {
            int64_t next = byn_sched_next_wake(st);
            bool os = st->kind != BYN_IO_SIMULATED && byn_loop_busy();
            if (next == INT64_MAX && !os && byn_worker_waits(st)) {
                if (byn_worker_now && byn_atomic_load(&byn_worker_now->pending)) continue;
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

static void byn_io_hosted_start(byn_sched_state* st);
static void byn_io_hosted_stop(byn_sched_state* st);

void byn_io_provide_enter(byn_io_frame* fr, int kind) {
    if (kind < BYN_IO_EVENTED || kind > BYN_IO_HOSTED) byn_panic("unknown Io kind", NULL, 0);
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
    if (kind == BYN_IO_HOSTED) byn_io_hosted_start(inner);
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
    if (inner->hosted) byn_io_hosted_stop(inner);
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

/* ── Io.Hosted (spec §18.1 rules 23, 24) ─────────────────────────────────── */

/* The host of the next Io.Hosted enter (byn_io_hosted_prepare). */
#ifndef BYN_FIBER_THREAD
static _Thread_local void* byn_hosted_next;
static _Thread_local void (*byn_hosted_next_wake)(void*);
static _Thread_local void (*byn_hosted_next_drop)(void*);
#endif

void byn_io_hosted_prepare(void* host, void (*wake)(void*), void (*drop)(void*)) {
    if (byn_hosted_next && byn_hosted_next_drop) byn_hosted_next_drop(byn_hosted_next); /* an Io.Hosted never entered */
    byn_hosted_next = host;
    byn_hosted_next_wake = wake;
    byn_hosted_next_drop = drop;
}

#ifndef _WIN32
/* The helper thread's wait: a copy of the owning thread's parked descriptors and wake pipe, and the earliest timer
 * (monotonic nanoseconds, INT64_MAX for none). Armed at the start and at the end of each turn; after it reports
 * (calls wake) it waits disarmed until the next arm, so a ready descriptor wakes the host once per turn. */
typedef struct byn_hosted {
    void* host;
    void (*wake)(void*);
    void (*drop)(void*);
    pthread_t thread;
    pthread_mutex_t lock;
    pthread_cond_t cond;
    bool armed, stop;
    struct pollfd* fds; /* fds[0] is the control pipe's read end */
    int64_t nfds, cap;
    int64_t deadline;
    int ctl[2];
} byn_hosted;

static void* byn_hosted_main(void* p) {
    byn_hosted* h = p;
    struct pollfd* fds = NULL; /* the helper's own copy: the kernel writes revents into it after the lock is dropped */
    int64_t cap = 0;
    pthread_mutex_lock(&h->lock);
    for (;;) {
        while (!h->armed && !h->stop) pthread_cond_wait(&h->cond, &h->lock);
        if (h->stop) break;
        int timeout = -1;
        if (h->deadline != INT64_MAX) {
            int64_t d = h->deadline - byn_io_monotonic_nanos();
            int64_t ms = d <= 0 ? 0 : d / 1000000 + (d % 1000000 != 0);
            timeout = ms > INT_MAX ? INT_MAX : (int)ms;
        }
        if (h->nfds > cap) {
            struct pollfd* q = realloc(fds, (size_t)h->nfds * sizeof *q);
            if (!q) byn_panic("out of memory", NULL, 0);
            fds = q;
            cap = h->nfds;
        }
        memcpy(fds, h->fds, (size_t)h->nfds * sizeof *fds);
        nfds_t n = (nfds_t)h->nfds;
        pthread_mutex_unlock(&h->lock); /* the owner re-arms under the lock and ends this poll with a control byte */
        int r = poll(fds, n, timeout);
        pthread_mutex_lock(&h->lock);
        if (r > 0 && (fds[0].revents & POLLIN)) {
            char buf[64];
            while (read(h->ctl[0], buf, sizeof buf) > 0) {}
            if (r == 1) continue; /* re-armed or stopping: read the new wait */
        }
        if (r < 0) continue; /* EINTR */
        if (h->stop) break;
        h->armed = false;
        pthread_mutex_unlock(&h->lock);
        h->wake(h->host); /* a descriptor is ready, or the timer is due */
        pthread_mutex_lock(&h->lock);
    }
    pthread_mutex_unlock(&h->lock);
    free(fds);
    return NULL;
}

/* Copies the owning thread's wait into the helper and arms it (the owning thread, outside a turn). */
static void byn_io_hosted_arm(byn_sched_state* st) {
    byn_hosted* h = st->hosted;
    int64_t next = byn_sched_next_wake(st);
    pthread_mutex_lock(&h->lock);
    int64_t need = byn_loop_nfds + 2;
    if (need > h->cap) {
        struct pollfd* q = realloc(h->fds, (size_t)need * sizeof *q);
        if (!q) byn_panic("out of memory", NULL, 0);
        h->fds = q;
        h->cap = need;
    }
    h->fds[0] = (struct pollfd){.fd = h->ctl[0], .events = POLLIN};
    h->fds[1] = (struct pollfd){.fd = byn_loop_wake[0], .events = POLLIN};
    for (int64_t i = 0; i < byn_loop_nfds; i++) h->fds[i + 2] = byn_loop_pfds[i + 1];
    h->nfds = need;
    h->deadline = next == INT64_MAX ? INT64_MAX : byn_io_monotonic_nanos() + (next - byn_sched_now());
    h->armed = true;
    char b = 1;
    ssize_t w = write(h->ctl[1], &b, 1); /* ends a poll on the previous wait */
    (void)w;
    pthread_cond_signal(&h->cond);
    pthread_mutex_unlock(&h->lock);
}

static void byn_io_hosted_start(byn_sched_state* st) {
    if (!byn_hosted_next) byn_panic("`provide io: Io.Hosted(…)` without its host", NULL, 0);
    byn_hosted* h = calloc(1, sizeof *h);
    if (!h) byn_panic("out of memory", NULL, 0);
    h->host = byn_hosted_next;
    h->wake = byn_hosted_next_wake;
    h->drop = byn_hosted_next_drop;
    byn_hosted_next = NULL;
    byn_loop_wake_open(); /* byn_sched_wake and SIGCHLD reach the helper through it */
    if (byn_pipe(h->ctl) != 0) byn_panic("cannot create the Io.Hosted control pipe", NULL, 0);
    for (int k = 0; k < 2; k++) {
        fcntl(h->ctl[k], F_SETFL, fcntl(h->ctl[k], F_GETFL) | O_NONBLOCK);
    }
    pthread_mutex_init(&h->lock, NULL);
    pthread_cond_init(&h->cond, NULL);
    st->hosted = h;
    sigset_t all, old;
    sigfillset(&all);
    pthread_sigmask(SIG_SETMASK, &all, &old); /* as for workers: signals go to threads that run user code */
    int started = pthread_create(&h->thread, NULL, byn_hosted_main, h);
    pthread_sigmask(SIG_SETMASK, &old, NULL);
    if (started != 0) byn_panic("cannot start the Io.Hosted helper thread", NULL, 0);
    byn_io_hosted_arm(st);
}

static void byn_io_hosted_stop(byn_sched_state* st) {
    byn_hosted* h = st->hosted;
    st->hosted = NULL;
    pthread_mutex_lock(&h->lock);
    h->stop = true;
    char b = 1;
    ssize_t w = write(h->ctl[1], &b, 1);
    (void)w;
    pthread_cond_signal(&h->cond);
    pthread_mutex_unlock(&h->lock);
    pthread_join(h->thread, NULL);
    close(h->ctl[0]);
    close(h->ctl[1]);
    pthread_mutex_destroy(&h->lock);
    pthread_cond_destroy(&h->cond);
    free(h->fds);
    if (h->drop) h->drop(h->host);
    free(h);
}

static void byn_io_hosted_turn_end(byn_sched_state* st) {
    st->turning = false;
    if (st->head) st->hosted->wake(st->hosted->host); /* fibers still ready: another turn (rule 23) */
    byn_io_hosted_arm(st);
    byn_fiber_switch(st->turn_caller);
}

void byn_io_turn(void) {
    byn_sched_state* st = byn_sched_state_now();
    if (st->kind != BYN_IO_HOSTED || !st->hosted) byn_panic("`Io.turn()` outside a `provide io: Io.Hosted(…)` block", NULL, 0);
    byn_fiber* self = byn_fiber_self();
    if (st->turning || self == st->home || self->sched != st)
        byn_panic("`Io.turn()` from a fiber that a turn runs", NULL, 0);
    byn_loop_poll(0); /* the ready descriptors' fibers, the wake pipe, the exited children */
    byn_worker_drain(); /* messages from .compute workers (Harf B6) */
    if (!byn_loop_pfds && byn_loop_wake[0] >= 0) {
        char buf[64];
        while (read(byn_loop_wake[0], buf, sizeof buf) > 0) {}
    }
    for (byn_sched_state* a = st; a; a = a->outer)
        if (a == st || byn_sched_shares_clock(a, st)) byn_sched_fire(a);
    st->turn_caller = self;
    st->turn_left = BYN_IO_TURN_BUDGET;
    st->turning = true;
    byn_fiber_switch(st->home);
}
#else
/* Windows Io.Hosted helper thread (spec §18.1 rules 23-24, Q1403): waits on the owning thread's IOCP
 * up to the earliest timer deadline. Any non-control packet dequeued by the helper is re-posted to the
 * IOCP (preserving failed overlapped I/O errors via BYN_LOOP_KEY_IO_ERR) before calling h->wake(h->host),
 * so byn_io_turn() -> byn_loop_poll(0) processes every real I/O, child, stdin, worker, and signal packet. */
typedef struct byn_hosted {
    void* host;
    void (*wake)(void*);
    void (*drop)(void*);
    HANDLE thread;
    HANDLE iocp;
    CRITICAL_SECTION lock;
    CONDITION_VARIABLE cond;
    CONDITION_VARIABLE idle_cond;
    bool armed;
    bool waiting; /* helper is inside GetQueuedCompletionStatus */
    bool stop;
    int64_t deadline;
} byn_hosted;

static DWORD WINAPI byn_hosted_main(void* p) {
    byn_hosted* h = p;
    EnterCriticalSection(&h->lock);
    for (;;) {
        while (!h->armed && !h->stop) SleepConditionVariableCS(&h->cond, &h->lock, INFINITE);
        if (h->stop) break;
        DWORD timeout = INFINITE;
        if (h->deadline != INT64_MAX) {
            int64_t d = h->deadline - byn_io_monotonic_nanos();
            int64_t ms = d <= 0 ? 0 : d / 1000000 + (d % 1000000 != 0);
            timeout = ms >= (int64_t)INFINITE ? INFINITE - 1 : (DWORD)ms;
        }
        h->waiting = true;
        LeaveCriticalSection(&h->lock);

        DWORD bytes = 0;
        ULONG_PTR key = 0;
        OVERLAPPED* ov = NULL;
        BOOL ok = GetQueuedCompletionStatus(h->iocp, &bytes, &key, &ov, timeout);
        DWORD err = ok ? 0 : GetLastError();

        bool real_packet = false;
        if (ok || ov) {
            if (key != BYN_LOOP_KEY_HOSTED_CTL) {
                real_packet = true;
                if (!ok && key == BYN_LOOP_KEY_IO && ov) {
                    ((byn_loop_io*)ov)->err = err;
                    PostQueuedCompletionStatus(h->iocp, bytes, BYN_LOOP_KEY_IO_ERR, ov);
                } else {
                    PostQueuedCompletionStatus(h->iocp, bytes, key, ov);
                }
            }
        }

        EnterCriticalSection(&h->lock);
        h->waiting = false;
        WakeAllConditionVariable(&h->idle_cond);
        if (h->stop) break;
        if (!h->armed) continue; /* disarmed while waiting (Io.turn() started) */
        if (!real_packet && (ok || ov)) continue; /* control packet while still armed: re-read deadline */
        if (!real_packet && !ok && !ov && err != WAIT_TIMEOUT) continue;
        h->armed = false;
        LeaveCriticalSection(&h->lock);
        h->wake(h->host); /* a completion packet is queued, or a timer is due */
        EnterCriticalSection(&h->lock);
    }
    h->waiting = false;
    WakeAllConditionVariable(&h->idle_cond);
    LeaveCriticalSection(&h->lock);
    return 0;
}

/* Arms the helper with the earliest deadline (owning thread, outside a turn). */
static void byn_io_hosted_arm(byn_sched_state* st) {
    byn_hosted* h = st->hosted;
    int64_t next = byn_sched_next_wake(st);
    EnterCriticalSection(&h->lock);
    h->deadline = next == INT64_MAX ? INT64_MAX : byn_io_monotonic_nanos() + (next - byn_sched_now());
    h->armed = true;
    if (h->waiting) PostQueuedCompletionStatus(h->iocp, 0, BYN_LOOP_KEY_HOSTED_CTL, NULL);
    WakeConditionVariable(&h->cond);
    LeaveCriticalSection(&h->lock);
}

/* Disarms the helper and waits until it leaves GetQueuedCompletionStatus so Io.turn() owns the IOCP. */
static void byn_io_hosted_disarm(byn_sched_state* st) {
    byn_hosted* h = st->hosted;
    EnterCriticalSection(&h->lock);
    h->armed = false;
    if (h->waiting) {
        PostQueuedCompletionStatus(h->iocp, 0, BYN_LOOP_KEY_HOSTED_CTL, NULL);
        while (h->waiting) SleepConditionVariableCS(&h->idle_cond, &h->lock, INFINITE);
    }
    LeaveCriticalSection(&h->lock);
}

static void byn_io_hosted_start(byn_sched_state* st) {
    if (!byn_hosted_next) byn_panic("`provide io: Io.Hosted(…)` without its host", NULL, 0);
    byn_hosted* h = calloc(1, sizeof *h);
    if (!h) byn_panic("out of memory", NULL, 0);
    h->host = byn_hosted_next;
    h->wake = byn_hosted_next_wake;
    h->drop = byn_hosted_next_drop;
    byn_hosted_next = NULL;
    h->iocp = byn_loop_port();
    InitializeCriticalSection(&h->lock);
    InitializeConditionVariable(&h->cond);
    InitializeConditionVariable(&h->idle_cond);
    st->hosted = h;
    h->thread = CreateThread(NULL, 0, byn_hosted_main, h, 0, NULL);
    if (!h->thread) {
        st->hosted = NULL;
        DeleteCriticalSection(&h->lock);
        free(h);
        byn_panic("cannot start the Io.Hosted helper thread", NULL, 0);
    }
    byn_io_hosted_arm(st);
}

static void byn_io_hosted_stop(byn_sched_state* st) {
    byn_hosted* h = st->hosted;
    st->hosted = NULL;
    EnterCriticalSection(&h->lock);
    h->stop = true;
    h->armed = false;
    if (h->waiting) PostQueuedCompletionStatus(h->iocp, 0, BYN_LOOP_KEY_HOSTED_CTL, NULL);
    WakeConditionVariable(&h->cond);
    LeaveCriticalSection(&h->lock);
    WaitForSingleObject(h->thread, INFINITE);
    CloseHandle(h->thread);
    DeleteCriticalSection(&h->lock);
    if (h->drop) h->drop(h->host);
    free(h);
}

static void byn_io_hosted_turn_end(byn_sched_state* st) {
    st->turning = false;
    if (st->head) st->hosted->wake(st->hosted->host); /* fibers still ready: another turn (rule 23) */
    byn_io_hosted_arm(st);
    byn_fiber_switch(st->turn_caller);
}

void byn_io_turn(void) {
    byn_sched_state* st = byn_sched_state_now();
    if (st->kind != BYN_IO_HOSTED || !st->hosted) byn_panic("`Io.turn()` outside a `provide io: Io.Hosted(…)` block", NULL, 0);
    byn_fiber* self = byn_fiber_self();
    if (st->turning || self == st->home || self->sched != st)
        byn_panic("`Io.turn()` from a fiber that a turn runs", NULL, 0);
    byn_io_hosted_disarm(st);
    byn_loop_poll(0); /* ready I/O, child exits, stdin, signals, and worker wakes */
    byn_worker_drain(); /* messages from .compute workers (Harf B6) */
    for (byn_sched_state* a = st; a; a = a->outer)
        if (a == st || byn_sched_shares_clock(a, st)) byn_sched_fire(a);
    st->turn_caller = self;
    st->turn_left = BYN_IO_TURN_BUDGET;
    st->turning = true;
    byn_fiber_switch(st->home);
}
#endif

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
#ifndef BYN_FIBER_THREAD
static _Thread_local byn_child* byn_children_live;
#endif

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
        if (byn_pipe(p[made]) != 0) {
            err = byn_io_error(errno);
            break;
        }
    pid_t pid = 0;
    if (err == 0) {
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

static void byn_child_open_check(const byn_child* c) {
    if (!c) byn_panic("child used after wait", NULL, 0);
}

byn_child_pipe* byn_child_take(byn_child* c, int which) {
    byn_child_open_check(c);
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
    byn_child_open_check(c);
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

/* Only async-signal-safe calls: kill (the walk of the live list). */
static void byn_child_forward_signal(int sig, const siginfo_t* info) {
    if (!byn_child_signal_sent(sig, info ? info->si_code : SI_USER, info ? (int)info->si_pid : 1)) return;
    byn_child_slot copy;
    BYN_CHILD_SLOTS_EACH(sl, copy)
        if (!copy.reaped) kill((pid_t)copy.pid, sig);
}

static void byn_child_fatal_on(void) {
    if (byn_atomic_exchange(&byn_child_fatal_wanted, 1)) return;
    (void)byn_rt_interrupt_depth(); /* read before the handler can need it */
    for (size_t i = 0; i < sizeof byn_child_fatal_signals / sizeof byn_child_fatal_signals[0]; i++) {
        struct sigaction old;
        if (sigaction(byn_child_fatal_signals[i], NULL, &old) != 0) continue;
        if ((old.sa_flags & SA_SIGINFO) || old.sa_handler != SIG_DFL) continue;
        struct sigaction sa;
        memset(&sa, 0, sizeof sa);
        sa.sa_sigaction = byn_forward_handler;
        byn_child_fatal_mask(&sa.sa_mask);
        sa.sa_flags = SA_SIGINFO;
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
                              void* ctx, byn_lock* lock) {
    /* A line of at most max bytes and its "\r\n" fit in max + 2: past that with no "\n" it is too long, so no more is
     * ever buffered. */
    int64_t span = max > INT64_MAX - 2 ? INT64_MAX : max + 2;
    for (;;) {
        if (lock) byn_lock_take(lock);
        int64_t look = ahead->len < span ? ahead->len : span;
        const uint8_t* nl = look > 0 ? memchr(ahead->ptr, '\n', (size_t)look) : NULL;
        int64_t content = -1, taken = 0;
        if (nl) {
            taken = (int64_t)(nl - ahead->ptr) + 1;
            content = taken - 1 - (taken >= 2 && ahead->ptr[taken - 2] == '\r');
        } else if (ahead->len >= span) {
            content = span; /* longer than max, whatever follows */
        } else if (*eof) {
            if (ahead->len == 0) {
                if (lock) byn_lock_give(lock);
                return 0; /* the end: null */
            }
            content = taken = ahead->len; /* the last line, without a terminator */
        }
        if (content > max) {
            byn_bytes_consume(ahead, max);
            if (lock) byn_lock_give(lock);
            return too_long_code;
        }
        if (content >= 0) {
            bool valid = byn_utf8_valid(ahead->ptr, content);
            uint8_t small[256];
            uint8_t* copy = NULL;
            if (valid && lock && content > 0) {
                if (content <= (int64_t)sizeof small) {
                    copy = small;
                } else {
                    copy = malloc((size_t)content);
                    if (!copy) {
                        byn_lock_give(lock);
                        byn_panic("out of memory", NULL, 0);
                    }
                }
                memcpy(copy, ahead->ptr, (size_t)content);
            } else if (valid && !lock) {
                *out = byn_str_copy((byn_str){ahead->ptr, content}, alloc);
                *got = true;
            }
            byn_bytes_consume(ahead, taken); /* an invalid line is consumed too: the next read starts at the next line */
            if (lock) byn_lock_give(lock);
            if (valid && lock) {
                *out = byn_str_copy((byn_str){copy, content}, alloc);
                *got = true;
                if (copy != small) free(copy);
            }
            return valid ? 0 : BYN_IO_INVALID_UTF8;
        }
        int64_t want = span - ahead->len;
        if (lock) byn_lock_give(lock);
        uint32_t st = (*fill)(ctx, want);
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
    byn_child_open_check(c);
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
    if (!p) byn_panic("child stdin used after close", NULL, 0);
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
    return byn_line_read(&p->ahead, &p->eof, max, out, got, too_long_code, alloc, byn_child_pipe_fill_some, p, NULL);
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
    byn_child_open_check(c);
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
    if (!p) byn_panic("child stdin used after close", NULL, 0);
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
    return byn_line_read(&p->ahead, &p->eof, max, out, got, too_long_code, alloc, byn_child_pipe_fill_some, p, NULL);
}

uint32_t byn_child_pipe_write(byn_child_pipe* p, const uint8_t* ptr, int64_t n, uint32_t closed_code) {
    byn_child_pipe_check(p, false);
    if (p->sched && byn_fiber_self()->cancel) return BYN_STATUS_CANCELED;
    byn_nosigpipe quiet;
    int64_t sent = 0;
    while (sent < n) {
        /* Only around the write itself, so no other fiber of this thread runs with SIGPIPE blocked. */
        byn_nosigpipe_begin(&quiet, p->fd);
        int64_t want = n - sent > BYN_CHILD_CHUNK ? BYN_CHILD_CHUNK : n - sent;
        ssize_t put = write(p->fd, ptr + sent, (size_t)want);
        int e = errno;
        byn_nosigpipe_end(&quiet);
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
static byn_lock byn_stdin_ahead_lock = BYN_LOCK_INIT;
static byn_bytes byn_stdin_ahead;
/* The scheduled fiber reading stdin, NULL when none; others wait their turn in a FIFO queue of nodes on their stacks, so
 * one readable fd 0 wakes one reader and no second blocking read stalls a worker. Process-wide, under byn_stdin_qlock
 * (spec 027 P7): a waiter on another worker is woken on its home (byn_sched_wake_at). The read-ahead is guarded by
 * byn_stdin_ahead_lock so unscheduled stdin reads (readAll/readAllBytes/readSome) never race with scheduled ones. */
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
    byn_lock_take(&byn_stdin_ahead_lock);
    int64_t k = byn_stdin_ahead.len < n ? byn_stdin_ahead.len : n;
    if (k > 0) {
        memcpy(dst, byn_stdin_ahead.ptr, (size_t)k);
        byn_bytes_consume(&byn_stdin_ahead, k);
        if (byn_stdin_ahead.len == 0 && byn_stdin_ahead.cap > BYN_CHILD_CHUNK) {
            free(byn_stdin_ahead.ptr);
            byn_stdin_ahead = (byn_bytes){0};
        }
    }
    byn_lock_give(&byn_stdin_ahead_lock);
    return k;
}

static void byn_stdin_ahead_append(const uint8_t* src, int64_t n) {
    if (n <= 0) return;
    byn_mem_note(n);
    byn_lock_take(&byn_stdin_ahead_lock);
    if (byn_stdin_ahead.len + n > byn_stdin_ahead.cap) {
        int64_t grown = byn_stdin_ahead.cap < 4096 ? 4096 : byn_stdin_ahead.cap * 2;
        while (grown < byn_stdin_ahead.len + n) grown *= 2;
        uint8_t* p = (uint8_t*)realloc(byn_stdin_ahead.ptr, (size_t)grown);
        if (!p) {
            byn_lock_give(&byn_stdin_ahead_lock);
            byn_panic("out of memory", NULL, 0);
        }
        byn_stdin_ahead.ptr = p;
        byn_stdin_ahead.cap = grown;
    }
    memcpy(byn_stdin_ahead.ptr + byn_stdin_ahead.len, src, (size_t)n);
    byn_stdin_ahead.len += n;
    byn_lock_give(&byn_stdin_ahead_lock);
}

#ifdef _WIN32
static int64_t byn_stdin_ahead_len(void) {
    byn_lock_take(&byn_stdin_ahead_lock);
    int64_t n = byn_stdin_ahead.len;
    byn_lock_give(&byn_stdin_ahead_lock);
    return n;
}
#endif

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
    if (byn_sched_state_now()->kind == BYN_IO_BLOCKING) {
        byn_lock_give(&byn_stdin_qlock);
        f->waits_on = "Io.stdin";
        byn_sched_deadlock(f);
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
    HANDLE thread; /* under the lock: kept for CancelSynchronousIo; never joined or waited on at exit */
    HANDLE iocp; /* under the lock: completion port of the currently parked waiter, or NULL */
    uint8_t* buf; /* BYN_CHILD_CHUNK bytes, the thread's; freed at the end */
    int state; /* under the lock */
    DWORD want, got, err; /* under the lock */
    bool cancel; /* under the lock: cancel requested for the current READING state */
    int cancelers; /* under the lock: threads currently inside CancelSynchronousIo(thread) */
    bool thread_closing; /* under the lock: thread hit EOF; close handle once cancelers == 0 */
    bool started; /* under the lock */
    bool refused; /* under the lock: the thread could not start: reads stay blocking */
    bool end;
    uint32_t error; /* a read error no read has returned yet */
    byn_fiber* waiter; /* under the lock: the fiber parked for the thread's read */
} byn_stdin_win;

static DWORD WINAPI byn_stdin_thread(void* arg) {
    (void)arg;
    for (;;) {
        AcquireSRWLockExclusive(&byn_stdin_lock);
        while (byn_stdin_win.state != BYN_STDIN_READING) SleepConditionVariableSRW(&byn_stdin_asked, &byn_stdin_lock, INFINITE, 0);
        if (byn_stdin_win.cancel) {
            byn_stdin_win.cancel = false;
            byn_stdin_win.state = BYN_STDIN_IDLE;
            HANDLE iocp = byn_stdin_win.iocp;
            WakeAllConditionVariable(&byn_stdin_read_done);
            ReleaseSRWLockExclusive(&byn_stdin_lock);
            if (iocp) PostQueuedCompletionStatus(iocp, 0, BYN_LOOP_KEY_STDIN, NULL);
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
            HANDLE iocp = byn_stdin_win.iocp;
            WakeAllConditionVariable(&byn_stdin_read_done);
            ReleaseSRWLockExclusive(&byn_stdin_lock);
            if (iocp) PostQueuedCompletionStatus(iocp, 0, BYN_LOOP_KEY_STDIN, NULL);
            continue;
        }
        byn_stdin_win.got = ok ? got : 0;
        byn_stdin_win.err = err;
        byn_stdin_win.state = BYN_STDIN_DONE;
        HANDLE iocp = byn_stdin_win.iocp;
        WakeAllConditionVariable(&byn_stdin_read_done);
        ReleaseSRWLockExclusive(&byn_stdin_lock);
        if (iocp) PostQueuedCompletionStatus(iocp, 0, BYN_LOOP_KEY_STDIN, NULL); /* fails harmlessly once exit closed it */
        if ((ok && got == 0) || err == ERROR_BROKEN_PIPE) return 0;
    }
}

static bool byn_stdin_win_started(void) {
    AcquireSRWLockExclusive(&byn_stdin_lock);
    bool started = byn_stdin_win.started;
    ReleaseSRWLockExclusive(&byn_stdin_lock);
    return started;
}

/* Cancels an in-flight ReadFile on the reader thread with CancelSynchronousIo. ERROR_OPERATION_ABORTED returns the
 * thread to IDLE with no bytes taken; bytes that arrived before the cancel took effect still land in the read-ahead. */
static void byn_stdin_win_cancel(void) {
    AcquireSRWLockExclusive(&byn_stdin_lock);
    if (!byn_stdin_win.started || !byn_stdin_win.thread || byn_stdin_win.thread_closing
        || byn_stdin_win.state != BYN_STDIN_READING) {
        ReleaseSRWLockExclusive(&byn_stdin_lock);
        return;
    }
    HANDLE t = byn_stdin_win.thread;
    byn_stdin_win.cancel = true;
    byn_stdin_win.cancelers++;
    ReleaseSRWLockExclusive(&byn_stdin_lock);
    for (int tries = 0; tries < 64; tries++) {
        if (CancelSynchronousIo(t)) break;
        if (GetLastError() != ERROR_NOT_FOUND) break;
        AcquireSRWLockExclusive(&byn_stdin_lock);
        bool still = byn_stdin_win.state == BYN_STDIN_READING && byn_stdin_win.cancel;
        ReleaseSRWLockExclusive(&byn_stdin_lock);
        if (!still) break;
        if (tries < 8) SwitchToThread();
        else Sleep(1);
    }
    HANDLE to_close = NULL;
    AcquireSRWLockExclusive(&byn_stdin_lock);
    if (--byn_stdin_win.cancelers == 0 && byn_stdin_win.thread_closing && byn_stdin_win.thread) {
        to_close = byn_stdin_win.thread;
        byn_stdin_win.thread = NULL;
    }
    ReleaseSRWLockExclusive(&byn_stdin_lock);
    if (to_close) CloseHandle(to_close);
}

/* Starts the thread on the first suspending read. False when it cannot start (no stdin handle, no thread): the reads
 * then block the worker as before T105. */
static bool byn_stdin_win_start(void) {
    AcquireSRWLockExclusive(&byn_stdin_lock);
    if (byn_stdin_win.started) {
        ReleaseSRWLockExclusive(&byn_stdin_lock);
        return true;
    }
    if (byn_stdin_win.refused) {
        ReleaseSRWLockExclusive(&byn_stdin_lock);
        return false;
    }
    byn_stdin_win.refused = true;
    ReleaseSRWLockExclusive(&byn_stdin_lock);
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
    HANDLE t = CreateThread(NULL, 64 * 1024, byn_stdin_thread, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (!t) {
        free(buf);
        byn_stdin_win.buf = NULL;
        return false;
    }
    AcquireSRWLockExclusive(&byn_stdin_lock);
    byn_stdin_win.thread = t;
    byn_stdin_win.started = true;
    byn_stdin_win.refused = false;
    ReleaseSRWLockExclusive(&byn_stdin_lock);
    return true;
}

/* Moves a finished read into the read-ahead, or records the end or the error. */
static void byn_stdin_win_collect(void) {
    AcquireSRWLockExclusive(&byn_stdin_lock);
    bool done = byn_stdin_win.state == BYN_STDIN_DONE;
    DWORD got = byn_stdin_win.got, err = byn_stdin_win.err;
    HANDLE to_close = NULL;
    if (done) {
        byn_stdin_win.state = BYN_STDIN_IDLE;
        if (got == 0 && (err == 0 || err == ERROR_BROKEN_PIPE)) {
            byn_stdin_win.thread_closing = true;
            if (byn_stdin_win.cancelers == 0 && byn_stdin_win.thread) {
                to_close = byn_stdin_win.thread;
                byn_stdin_win.thread = NULL;
            }
        }
    }
    ReleaseSRWLockExclusive(&byn_stdin_lock);
    if (to_close) CloseHandle(to_close);
    if (!done) return;
    if (got > 0) {
        byn_stdin_ahead_append(byn_stdin_win.buf, got);
    } else if (err == 0 || err == ERROR_BROKEN_PIPE) {
        byn_stdin_win.end = true;
        free(byn_stdin_win.buf); /* the thread has returned or is returning without touching it */
        byn_stdin_win.buf = NULL;
    } else {
        byn_stdin_win.error = byn_win_error(err);
    }
}

/* The packet of a finished read: wakes the parked reader on its own worker (which then collects in byn_stdin_win_wait). */
static void byn_stdin_win_dispatch(void) {
    HANDLE port = byn_loop_port();
    AcquireSRWLockExclusive(&byn_stdin_lock);
    byn_fiber* f = NULL;
    if (byn_stdin_win.waiter && byn_stdin_win.iocp == port) {
        f = byn_stdin_win.waiter;
        byn_stdin_win.waiter = NULL;
        byn_stdin_win.iocp = NULL;
    }
    ReleaseSRWLockExclusive(&byn_stdin_lock);
    if (f) byn_sched_push(f);
}

static bool byn_stdin_win_busy(void) {
    HANDLE port = byn_loop_iocp;
    if (!port) return false;
    AcquireSRWLockExclusive(&byn_stdin_lock);
    bool busy = byn_stdin_win.waiter != NULL && byn_stdin_win.iocp == port;
    ReleaseSRWLockExclusive(&byn_stdin_lock);
    return busy;
}

/* Until the read-ahead holds more than `have` bytes, stdin has ended, or a read failed: asks the thread for at most
 * `want` bytes when it is idle, then parks the running fiber (sched) or blocks the thread on the lock's condition. */
static uint32_t byn_stdin_win_wait(bool sched, int64_t have, int64_t want) {
    for (;;) {
        byn_stdin_win_collect();
        if (byn_stdin_ahead_len() > have || byn_stdin_win.end) return 0;
        if (byn_stdin_win.error) {
            uint32_t e = byn_stdin_win.error;
            byn_stdin_win.error = 0;
            return e;
        }
        if (sched && byn_sched_state_now()->kind == BYN_IO_BLOCKING) {
            byn_fiber* f = byn_fiber_self();
            f->waits_on = "Io.stdin";
            byn_sched_deadlock(f);
        }
        HANDLE port = sched ? byn_loop_port() : NULL;
        AcquireSRWLockExclusive(&byn_stdin_lock);
        if (byn_stdin_win.state == BYN_STDIN_DONE) {
            ReleaseSRWLockExclusive(&byn_stdin_lock);
            continue;
        }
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
        byn_fiber* f = byn_fiber_self();
        byn_stdin_win.iocp = port;
        byn_stdin_win.waiter = f;
        ReleaseSRWLockExclusive(&byn_stdin_lock);
        /* A packet posted meanwhile is dequeued only once this fiber has parked, on this thread. */
        if (byn_sched_park(BYN_PARK_STDIN)) {
            AcquireSRWLockExclusive(&byn_stdin_lock);
            if (byn_stdin_win.waiter == f) {
                byn_stdin_win.waiter = NULL;
                byn_stdin_win.iocp = NULL;
            }
            ReleaseSRWLockExclusive(&byn_stdin_lock);
            return BYN_STATUS_CANCELED;
        }
    }
}
#endif

/* Takes a canceled waiter out of the queue (on Windows also out of the wait for the reader thread, canceling the
 * in-flight ReadFile when no other waiter is queued to take it over). */
static void byn_stdin_unpark(byn_fiber* f) {
#ifdef _WIN32
    AcquireSRWLockExclusive(&byn_stdin_lock);
    bool was_waiter = (byn_stdin_win.waiter == f);
    if (was_waiter) {
        byn_stdin_win.waiter = NULL;
        byn_stdin_win.iocp = NULL;
    }
    ReleaseSRWLockExclusive(&byn_stdin_lock);
    if (was_waiter) {
        byn_lock_take(&byn_stdin_qlock);
        bool empty = !byn_stdin_head;
        byn_lock_give(&byn_stdin_qlock);
        if (empty) byn_stdin_win_cancel();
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
    if ((sched && byn_stdin_win_start()) || byn_stdin_win_started()) {
        uint32_t st = byn_stdin_win_wait(sched, byn_stdin_ahead_len(), want);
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

typedef struct byn_stdin_fill_ctx {
    bool sched;
    bool eof;
} byn_stdin_fill_ctx;

static uint32_t byn_stdin_fill(void* ctx, int64_t want) {
    byn_stdin_fill_ctx* fc = (byn_stdin_fill_ctx*)ctx;
    if (want > BYN_CHILD_CHUNK) want = BYN_CHILD_CHUNK;
#ifdef _WIN32
    if ((fc->sched && byn_stdin_win_start()) || byn_stdin_win_started()) { /* the thread's bytes land in the read-ahead */
        int64_t have = byn_stdin_ahead_len();
        uint32_t st = byn_stdin_win_wait(fc->sched, have, want);
        if (!st && byn_stdin_ahead_len() == have) fc->eof = true;
        return st;
    }
#endif
    uint8_t* tmp = (uint8_t*)malloc((size_t)(want < 1 ? 1 : want));
    if (!tmp) byn_panic("out of memory", NULL, 0);
    int64_t n = 0;
    uint32_t st = byn_stdin_read_fd(fc->sched, tmp, want, &n);
    if (st) {
        free(tmp);
        return st;
    }
    if (n == 0) fc->eof = true;
    else byn_stdin_ahead_append(tmp, n);
    free(tmp);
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
    byn_stdin_fill_ctx fc = {.sched = sched, .eof = false};
    uint32_t st = byn_line_read(&byn_stdin_ahead, &fc.eof, max, out, got, too_long_code, alloc, byn_stdin_fill, &fc,
                                &byn_stdin_ahead_lock);
    if (sched) byn_stdin_release();
    return st;
}

/* ── Scopes (spec 027 T29) ───────────────────────────────────────────────── */

/* A live child of a scope, linked into its list until the child's body returns. A `.compute` child (P6) also holds
 * its arena and its task; one placed on a compute worker holds that worker and its fiber's id instead of the fiber,
 * which lives on another thread, and its end status and payload until the end message reaches the parent's worker. */
struct byn_scope_child {
    byn_scope* scope;
    byn_scope_fn* fn;
    void* arg;
    byn_fiber* fiber; /* NULL for a child on another worker */
    byn_scope_child* prev;
    byn_scope_child* next;
    byn_arena* arena; /* a `.compute` child's, else NULL */
    byn_task* task; /* a `.compute` child's task, else NULL (a plain task's runs byn_task_main) */
    byn_worker* worker; /* the compute worker it was placed on, else NULL */
    uint64_t id; /* and its fiber's id there */
    byn_worker* home; /* the parent's worker, where its end is posted */
    uint32_t status; /* the end, written by the child's thread before the end message */
    void* payload;
    const char* site_name;
    const char* site_file;
    int site_line;
};

/* A cancel with `target` for child c: directly on this worker, through its worker's inbox by id otherwise (P4). */
static void byn_fiber_cancel(byn_fiber* f, byn_scope* target);
static void byn_scope_child_cancel(byn_scope_child* c, byn_scope* target) {
    if (c->worker) byn_scope_cancel_child(target, c->worker, c->id);
    else byn_fiber_cancel(c->fiber, target);
}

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
    case BYN_PARK_LOCK:
        byn_async_mutex_unpark(f);
        break;
#ifdef _WIN32
    case BYN_PARK_SIGNAL:
        byn_sigrecv_unpark(f);
        break;
#endif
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
    byn_worker* w = byn_worker_now;
    bool top = w && !w->canceling;
    if (top) {
        w->canceling = true;
        byn_worker_drain();
    }
    for (byn_scope* s = f->scope; s && s->owner == f && s->depth >= target->depth; s = s->outer)
        for (byn_scope_child* c = s->children; c; c = c->next) byn_scope_child_cancel(c, target);
    if (top) w->canceling = false;
}

static void byn_scope_park(byn_scope* s, const char* op) {
    if (byn_sched_state_now()->kind == BYN_IO_BLOCKING) {
        byn_fiber* f = byn_fiber_self();
        f->waits_on = op;
        byn_sched_deadlock(f);
    }
    s->waiting = true;
    byn_sched_park_on(BYN_PARK_SCOPE, op);
}

/* Child c of its scope ended with st and payload: on the scope owner's thread, it leaves the scope's list and count, a
 * first failure fails and cancels the scope, and a waiting owner wakes. For a `.compute` child (P6) its task is filled
 * here first, as byn_task_main fills a plain one, and its arena goes with what points into it: a first failure's
 * payload keeps it in s->arena, a task in t->arena; a dropped failure's payload and an arena nothing keeps are
 * freed. */
static void byn_scope_child_end(byn_scope_child* c, uint32_t st, void* payload) {
    byn_scope* s = c->scope;
    byn_task* t = c->task;
    byn_arena* arena = c->arena;
    bool compute = arena != NULL;
    if (c->prev) c->prev->next = c->next;
    else s->children = c->next;
    if (c->next) c->next->prev = c->prev;
    free(c);
    s->live--;
    if (t) {
        t->status = st;
        t->done = true;
        if (t->collect && st != BYN_STATUS_CANCELED) {
            t->payload = payload;
            payload = NULL;
            st = 0;
        }
        if (st == 0) {
            t->arena = arena; /* the result, or the collected payload, is read at the join */
            arena = NULL;
        }
    }
    if (st != 0 && st != BYN_STATUS_CANCELED && !s->canceled && s->failure == 0) {
        s->failure = st;
        s->payload = payload;
        s->arena = arena;
        payload = NULL;
        arena = NULL;
        byn_scope_cancel(s);
    }
    if (compute) {
        free(payload);
        if (arena) byn_arena_free(arena);
    }
    if (s->waiting) {
        s->waiting = false;
        byn_sched_push(s->owner);
    } else if (s->owner->parked == BYN_PARK_INLINE) {
        byn_sched_push(s->owner); /* Io.Blocking: the parent of an inline spawn continues */
    }
}

static void byn_scope_child_main(void* p) {
    byn_scope_child* c = p;
    void* payload = NULL;
    uint32_t st = c->fn(c->arg, &payload);
    byn_scope_child_end(c, st, payload);
}

/* A `.compute` child's fiber (P6): fn runs with byn_context on the child's arena. On the parent's worker its end is
 * handled at once; on a compute worker it is posted to the parent's worker, after which c belongs to that thread. */
static void byn_compute_main(void* p) {
    byn_scope_child* c = p;
    byn_fiber* f = byn_fiber_self();
    f->scope = c->scope; /* read only here: the depth a cancel's target is compared with, and nested scopes' outer */
    byn_sched_site(f, c->site_name, c->site_file, c->site_line);
    byn_context = byn_arena_alloc(c->arena);
    void* payload = NULL;
    uint32_t st = c->fn(c->arg, &payload);
    byn_context = &byn_general;
    if (!c->worker) {
        byn_scope_child_end(c, st, payload);
        return;
    }
    c->status = st;
    c->payload = payload;
    byn_msg* m = byn_msg_new(BYN_MSG_CHILD_END, 0);
    m->p = c;
    byn_worker_post_msg(c->home, m);
}

/* The end message of a `.compute` child on another worker, drained on the parent's worker. */
static void byn_compute_end(byn_scope_child* c) {
    byn_scope_child_end(c, c->status, c->payload);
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

/* The compute pool of the innermost worker set, when this thread runs Io.Evented or Io.Hosted in one; else NULL. */
static byn_worker* byn_compute_place(void) {
    int kind = byn_sched_state_now()->kind;
    if ((kind != BYN_IO_EVENTED && kind != BYN_IO_HOSTED) || !byn_worker_now) return NULL;
    byn_worker_set* set = byn_worker_set_now;
    if (!set || set->ncompute == 0) return NULL;
    return byn_worker_place(true);
}

static uint32_t byn_scope_spawn_compute_child(byn_scope* s, byn_task* t, byn_scope_fn* fn, void* arg,
                                              byn_arena* arena) {
    byn_fiber* f = byn_fiber_self();
    if (f != s->owner || f->scope != s) byn_panic("spawn into a scope that is not the running fiber's innermost", NULL, 0);
    if (!arena) byn_panic("a .compute child with no arena", NULL, 0);
    while (s->limit > 0 && s->live >= s->limit && !f->cancel) byn_scope_park(s, "limit:");
    if (f->cancel) return BYN_STATUS_CANCELED;
    byn_scope_child* c = malloc(sizeof *c);
    if (!c) byn_panic("out of memory", NULL, 0);
    *c = (byn_scope_child){.scope = s, .fn = fn, .arg = arg, .next = s->children, .arena = arena, .task = t};
    c->site_name = s->site_name;
    c->site_file = s->site_file;
    c->site_line = s->site_line;
    s->site_name = s->site_file = NULL;
    s->site_line = 0;
    if (c->next) c->next->prev = c;
    s->children = c;
    s->live++;
    byn_worker* w = byn_compute_place();
    if (w) {
        c->home = byn_worker_now;
        c->worker = w;
        c->id = byn_worker_spawn(w, byn_compute_main, c); /* the child reads none of the three fields set here */
        return 0;
    }
    c->fiber = byn_sched_spawn(byn_compute_main, c);
    c->fiber->scope = s;
    int kind = byn_sched_state_now()->kind;
    if (kind == BYN_IO_BLOCKING || kind == BYN_IO_SIMULATED) {
        /* R17: under Io.Blocking and Io.Simulated a `.compute` child runs inline, in spawn order, as an Io.Blocking
         * spawn does (byn_scope_spawn). */
        byn_sched_park_on(BYN_PARK_INLINE, "spawn");
    }
    return 0;
}

uint32_t byn_scope_spawn_compute(byn_scope* s, byn_scope_fn* fn, void* arg, byn_arena* arena) {
    return byn_scope_spawn_compute_child(s, NULL, fn, arg, arena);
}

uint32_t byn_scope_spawn_compute_task(byn_scope* s, byn_task* t, byn_scope_fn* fn, void* arg, bool collect,
                                      byn_task** list, byn_arena* arena) {
    *t = (byn_task){.scope = s, .fn = fn, .arg = arg, .collect = collect};
    uint32_t st = byn_scope_spawn_compute_child(s, t, fn, arg, arena);
    if (st != 0) return st;
    t->list = list;
    t->next = *list;
    if (t->next) t->next->prev = t;
    *list = t;
    return 0;
}

void byn_scope_release_arena(byn_scope* s) {
    if (s->arena) byn_arena_free(s->arena);
    s->arena = NULL;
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
        if (!w) return;
        bool top = !w->canceling;
        if (top) {
            w->canceling = true;
            byn_worker_drain();
        }
        byn_fiber* f = byn_worker_find(w, id);
        if (f) byn_fiber_cancel(f, s);
        if (top) w->canceling = false;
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
        for (byn_scope_child* c = s->children; c; c = c->next) byn_scope_child_cancel(c, s);
    }
    while (s->live > 0) byn_scope_park(s, "scope");
    byn_scope_disarm(s);
    byn_scope_detach(s);
    f->scope = s->outer;
    if (f->cancel && !byn_scope_cancel_is_mine(s)) {
        byn_scope_release_arena(s);
        return BYN_STATUS_CANCELED;
    }
    f->cancel = NULL;
    if (s->failure == 0) byn_scope_release_arena(s);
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
    if (t->joined) byn_panic("join of a task that was already joined", NULL, 0);
    /* A child of t's scope ending wakes the owner while the scope waits; another child's end only loops. */
    while (!t->done && !f->cancel) byn_scope_park(t->scope, "join");
    if (f->cancel) return BYN_STATUS_CANCELED;
    t->read = true;
    return t->status;
}

/* Releases t's result if its child ended well and no join read it, while the arena its parts may lie in is there. */
static void byn_task_unread(byn_task* t) {
    if (!t->drop || !t->done || t->status != 0 || t->read) return;
    t->read = true;
    t->drop(t);
}

void byn_task_release(byn_task* t) {
    if (!t->done) return;
    if (t->prev) t->prev->next = t->next;
    else *t->list = t->next;
    if (t->next) t->next->prev = t->prev;
    byn_task_unread(t);
    free(t->payload);
    if (t->arena) byn_arena_free(t->arena);
    free(t);
}

void byn_task_keep(byn_task* t) {
    if (!t->done) return;
    t->joined = true;
    byn_task_unread(t);
    free(t->payload);
    t->payload = NULL;
    if (t->arena) byn_arena_free(t->arena);
    t->arena = NULL;
}

void byn_task_free_all(byn_task** list) {
    byn_task* t = *list;
    while (t) {
        byn_task* next = t->next;
        byn_task_unread(t);
        free(t->payload);
        if (t->arena) byn_arena_free(t->arena);
        free(t);
        t = next;
    }
    *list = NULL;
}

/* ── Fiber (spec 027 T70) ────────────────────────────────────────────────── */

uint32_t byn_fiber_check_canceled(void) {
    if (!byn_sched_home || byn_fiber_self() == byn_sched_home) return 0;
    /* P4, R17: a cancel posted from another worker (a `.compute` child's) waits in this worker's inbox; a fiber that
     * runs without suspending would never let the loop drain it, so its check drains it. */
    byn_worker_drain();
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
            for (byn_scope_child* c = s->children; c; c = c->next) byn_scope_child_cancel(c, target);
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

static byn_shield* byn_shield_top(void) {
    return byn_sched_in_fiber() ? byn_fiber_self()->shield : NULL;
}

static void byn_shield_drop_until(byn_shield* stop) {
    if (!byn_sched_in_fiber()) return;
    byn_fiber* f = byn_fiber_self();
    byn_scope* held = NULL;
    for (byn_shield* sh = f->shield; sh && sh != stop; sh = sh->outer) {
        byn_sched_timer_take(&sh->region.deadline);
        if (sh->held && (!held || sh->held->depth < held->depth)) held = sh->held;
        if (f->cancel == &sh->region) f->cancel = NULL; /* the region's frame is being unwound */
    }
    f->shield = stop;
    if (held) {
        if (stop) {
            if (!byn_shield_hold(f, held) && (!f->cancel || held->depth < f->cancel->depth)) f->cancel = held;
        } else if (!f->cancel || held->depth < f->cancel->depth) {
            f->cancel = held;
        }
    }
}

/* A panic unwinds past the fiber's shields without their grace (R7): their limits are disarmed, the outermost held
 * cancel is pending again, and the `defer panicking` handlers run unshielded. */
static void byn_shield_drop_all(void) {
    byn_shield_drop_until(NULL);
}

/* ── Cancel cells (spec 027 T80) ─────────────────────────────────────────── */

void byn_cancel_cell_init(byn_cancel_cell* c) {
    *c = (byn_cancel_cell){0};
}

/* The cell's spin lock: held only to walk or change the list, never across a switch or byn_worker_drain. */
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

/* Appends s to a stack-backed array, growing on the heap if it exceeds the inline buffer. */
static bool byn_scope_list_push(byn_scope*** list, size_t* n, size_t* cap, byn_scope** inline_buf, byn_scope* s) {
    if (*n == *cap) {
        if (*cap > SIZE_MAX / (2 * sizeof **list)) return false;
        size_t next = *cap * 2;
        byn_scope** grown = *list == inline_buf ? malloc(next * sizeof *grown) : realloc(*list, next * sizeof *grown);
        if (!grown) return false;
        if (*list == inline_buf) memcpy(grown, inline_buf, *n * sizeof *grown);
        *list = grown;
        *cap = next;
    }
    (*list)[(*n)++] = s;
    return true;
}

/* Cancels the scopes on c's list that this worker owns; w is this thread's worker. Snapshots them under the cell's
 * spin lock and cancels after unlocking, because byn_scope_cancel may call byn_worker_drain (which can re-enter a
 * cancel cell's lock). Every collected scope belongs to a fiber on w, and neither unlocking nor byn_scope_cancel
 * switches fibers, so the collected scopes stay alive across the loop. */
static void byn_cancel_cell_local(byn_cancel_cell* c, byn_worker* w) {
    byn_scope* local_buf[16];
    byn_scope** local = local_buf;
    size_t nlocal = 0, cap = sizeof local_buf / sizeof local_buf[0];
    bool oom = false;
    byn_cell_lock(c);
    for (byn_scope* s = c->scopes; s; s = s->cell_next) {
        if (s->owner->home != w) continue;
        if (!byn_scope_list_push(&local, &nlocal, &cap, local_buf, s)) {
            oom = true;
            break;
        }
    }
    byn_cell_unlock(c);
    if (oom) {
        if (local != local_buf) free(local);
        byn_panic("out of memory", NULL, 0);
    }
    for (size_t i = 0; i < nlocal; i++) byn_scope_cancel(local[i]);
    if (local != local_buf) free(local);
}

void byn_cancel_cell_cancel(byn_cancel_cell* c) {
    if (byn_atomic_exchange(&c->canceled, 1)) return;
    byn_worker* me = byn_worker_now;
    byn_scope* local_buf[16];
    byn_scope** local = local_buf;
    size_t nlocal = 0, lcap = sizeof local_buf / sizeof local_buf[0];
    /* The other workers owning a scope here, each posted once; a list holds one or two scopes, so a short array. */
    byn_worker* posted_buf[8];
    byn_worker** posted = posted_buf;
    size_t nposted = 0, pcap = sizeof posted_buf / sizeof posted_buf[0];
    const char* err = NULL;
    byn_cell_lock(c);
    for (byn_scope* s = c->scopes; s; s = s->cell_next) {
        byn_worker* home = s->owner->home;
        if (!home || home == me) { /* no home: one thread, as in phase 1 */
            if (!byn_scope_list_push(&local, &nlocal, &lcap, local_buf, s)) {
                err = "out of memory";
                break;
            }
            continue;
        }
        bool seen = false;
        for (size_t i = 0; i < nposted && !seen; i++) seen = posted[i] == home;
        if (seen) continue;
        if (byn_atomic_load(&c->handles) <= 0) {
            err = "a cancel cell without a handle count crossed workers";
            break;
        }
        if (nposted == pcap) {
            if (pcap > SIZE_MAX / (2 * sizeof *posted)) {
                err = "out of memory";
                break;
            }
            size_t next = pcap * 2;
            byn_worker** grown = posted == posted_buf ? malloc(next * sizeof *grown) : realloc(posted, next * sizeof *grown);
            if (!grown) {
                err = "out of memory";
                break;
            }
            if (posted == posted_buf) memcpy(grown, posted_buf, nposted * sizeof *grown);
            posted = grown;
            pcap = next;
        }
        byn_atomic_add(&home->posters, 1);
        posted[nposted++] = home;
    }
    byn_cell_unlock(c);
    if (err) {
        for (size_t i = 0; i < nposted; i++) byn_atomic_add(&posted[i]->posters, -1);
        if (posted != posted_buf) free(posted);
        if (local != local_buf) free(local);
        byn_panic(err, NULL, 0);
    }
    for (size_t i = 0; i < nposted; i++) {
        byn_msg* m = calloc(1, sizeof *m);
        if (!m) {
            for (size_t j = i; j < nposted; j++) byn_atomic_add(&posted[j]->posters, -1);
            if (posted != posted_buf) free(posted);
            if (local != local_buf) free(local);
            byn_panic("out of memory", NULL, 0);
        }
        m->kind = BYN_MSG_CANCEL_CELL;
        m->p = byn_cancel_source_share(c);
        byn_worker_post_msg(posted[i], m);
        byn_atomic_add(&posted[i]->posters, -1);
    }
    if (posted != posted_buf) free(posted);
    for (size_t i = 0; i < nlocal; i++) byn_scope_cancel(local[i]);
    if (local != local_buf) free(local);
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
    if (!ch || !slots) {
        free(ch);
        free(slots);
        byn_panic("out of memory", file, line);
    }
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

/* Generated code checks a handle where its place may have been closed and names the line; this catches the rest. */
static void byn_channel_open_check(const byn_channel* ch) {
    if (!ch) byn_panic("sender used after close", NULL, 0);
}

void byn_channel_share(byn_channel* ch) {
    byn_channel_open_check(ch);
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
    byn_channel_open_check(ch);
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
    if (byn_sched_state_now()->kind == BYN_IO_BLOCKING) {
        byn_lock_give(&ch->lock);
        self->waits_on = "send";
        byn_sched_deadlock(self);
    }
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

uint32_t byn_channel_try_room(byn_channel* ch, uint32_t closed_code, bool* room) {
    byn_lock_take(&ch->lock);
    bool gone = ch->receiver_gone;
    *room = !gone && ch->count < ch->capacity && !ch->first;
    byn_lock_give(&ch->lock);
    return gone ? closed_code : 0;
}

uint32_t byn_channel_try_send(byn_channel* ch, const void* item, uint32_t closed_code, bool* queued) {
    byn_channel_open_check(ch);
    *queued = false;
    byn_lock_take(&ch->lock);
    if (ch->receiver_gone) {
        byn_lock_give(&ch->lock);
        return closed_code;
    }
    if (ch->count >= ch->capacity || ch->first) { /* full, or parked senders are ahead of this item */
        byn_lock_give(&ch->lock);
        return 0;
    }
    int64_t i = (ch->head + ch->count) % ch->capacity;
    if (ch->size > 0) memcpy(ch->slots + i * ch->size, item, (size_t)ch->size);
    ch->count++;
    *queued = true;
    byn_channel_wake_receiver(ch);
    byn_lock_give(&ch->lock);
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
        if (byn_sched_state_now()->kind == BYN_IO_BLOCKING) {
            byn_lock_give(&ch->lock);
            self->waits_on = "receive";
            byn_sched_deadlock(self);
        }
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

static byn_diff_text byn_diff_format_panic(byn_str message, byn_str left_view, byn_str right_view, byn_str left,
                                           byn_str right, byn_str left_label, byn_str right_label, bool backslash) {
    byn_diff_text t = {NULL, 0, 0};
    if (!byn_diff_wanted(left_view, backslash) && !byn_diff_wanted(right_view, backslash)) return t;
    byn_str d = byn_diff_run(left, right, left_label, right_label, backslash);
    if (d.len == 0) {
        byn_assert_diff_free(d);
        return t;
    }
    byn_diff_put(&t, message.ptr, message.len);
    byn_diff_puts(&t, "\n");
    byn_diff_put(&t, d.ptr, d.len);
    byn_assert_diff_free(d);
    return t;
}

void byn_panic_with_diff(byn_str message, byn_str left_view, byn_str right_view, byn_str left, byn_str right,
                         byn_str left_label, byn_str right_label, const char* file, int line) {
    /* A string side is its own view (cprint diffPanic passes it twice); a struct's view and lines are debug text. */
    bool backslash = left.ptr == left_view.ptr && left.len == left_view.len;
    byn_diff_text t = byn_diff_format_panic(message, left_view, right_view, left, right, left_label, right_label, backslash);
    if (!t.buf) byn_panic_str(message, file, line);
    byn_panic_raise_as(t.buf, (size_t)t.len, file, line, t.buf);
}

void byn_panic_with_diff_bufs(byn_str message, byn_writer* left_view, byn_writer* right_view, byn_writer* left,
                              byn_writer* right, byn_str left_label, byn_str right_label, const char* file, int line) {
    byn_diff_text t = byn_diff_format_panic(message, byn_strbuf_text(*left_view), byn_strbuf_text(*right_view),
                                            byn_strbuf_text(*left), byn_strbuf_text(*right), left_label, right_label, false);
    byn_strbuf_release(left_view);
    byn_strbuf_release(right_view);
    byn_strbuf_release(left);
    byn_strbuf_release(right);
    if (!t.buf) byn_panic_str(message, file, line);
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

void byn_decimal_w_digits(byn_writer* w, byn_decimal d, int64_t digits) {
    if (digits < 0) digits = 0;
    int scale = byn_dec_scale(d);
    if (scale > digits) {
        d = byn_decimal_rounded(d, digits, NULL, 0);
        scale = byn_dec_scale(d);
    }
    if (d.lo == 0 && d.hi == 0) d.flags &= ~BYN_DEC_SIGN;
    byn_w_decimal(w, d);
    if (digits > scale) {
        if (scale == 0) byn_w_bytes(w, (const uint8_t*)".", 1);
        byn_fp_w_zeros(w, digits - scale);
    }
}

byn_str byn_decimal_string(byn_decimal d, byn_alloc* to) {
    uint8_t buf[48];
    byn_writer w = {buf, (int64_t)sizeof buf, 0, BYN_WRITE_STRICT, NULL, 0, NULL};
    byn_w_decimal(&w, d);
    return byn_str_copy((byn_str){buf, w.len}, to);
}

/* ── Locks (spec 027 phase 2, plan P12–P14; T245) ────────────────────────── */

/* Each lock is one block on the general heap (P13): its header, then the payload at a 16-byte boundary. */
#define BYN_LOCK_PAYLOAD(T) (((int64_t)sizeof(T) + 15) & ~(int64_t)15)

/* A token per thread, its address: what byn_mutex records as the holder, so a second lock on the same thread is seen. */
#ifndef BYN_FIBER_THREAD
static _Thread_local char byn_mutex_token;
#endif

struct byn_mutex {
    byn_lock lock;
    int64_t holder; /* atomic: the holding thread's token, 0 while free */
    const char* decl_file; /* the `Mutex(…)` that made it */
    int decl_line;
    const char* lock_file; /* the holder's `lock()`, written and read by the holder only */
    int lock_line;
};

static void* byn_lock_block(int64_t header, int64_t size, const char* file, int line) {
    if (size < 0 || size > INT64_MAX - header) byn_panic("out of memory", file, line);
    void* p = byn_general.resize(&byn_general, NULL, 0, header + size);
    if (!p) byn_panic("out of memory", file, line);
    memset(p, 0, (size_t)(header + size));
    return p;
}

byn_mutex* byn_mutex_new(int64_t size, const char* file, int line) {
    byn_mutex* m = byn_lock_block(BYN_LOCK_PAYLOAD(byn_mutex), size, file, line);
    byn_lock_init(&m->lock);
    m->decl_file = file;
    m->decl_line = line;
    return m;
}

void* byn_mutex_value(byn_mutex* m) {
    if (!m) byn_panic("lock guard used after unlock", NULL, 0);
    return (unsigned char*)m + BYN_LOCK_PAYLOAD(byn_mutex);
}

/* P12: the relock panic, at the second `lock()`. */
BYN_NORETURN static void byn_lock_relock(const char* kind, const char* decl_file, int decl_line, const char* lock_file,
                                         int lock_line, const char* file, int line) {
    char text[512];
    snprintf(text, sizeof text, "`%s` declared at %s:%d is locked again by its holder, which locked it at %s:%d; "
             "a second `lock()` would wait forever", kind, decl_file ? decl_file : "?", decl_line,
             lock_file ? lock_file : "?", lock_line);
    byn_panic(text, file, line);
}

void byn_mutex_lock(byn_mutex* m, const char* file, int line) {
    int64_t me = (int64_t)(intptr_t)&byn_mutex_token;
    if (byn_atomic_load(&m->holder) == me)
        byn_lock_relock("Mutex", m->decl_file, m->decl_line, m->lock_file, m->lock_line, file, line);
    byn_lock_take(&m->lock);
    byn_atomic_store(&m->holder, me);
    m->lock_file = file;
    m->lock_line = line;
}

void byn_mutex_unlock(byn_mutex* m) {
    byn_atomic_store(&m->holder, 0);
    byn_lock_give(&m->lock);
}

void byn_mutex_free(byn_mutex* m) {
    if (!m) return;
    byn_lock_fini(&m->lock);
    byn_release(&byn_general, m);
}

/* A fiber waiting for an AsyncMutex, on its own stack: the park it waits in, and whether it is still queued. */
typedef struct byn_amutex_wait {
    byn_async_mutex* m;
    byn_fiber* f;
    uint64_t seq;
    bool linked;
    struct byn_amutex_wait* next;
} byn_amutex_wait;

/* Everything below `lock` is under it, a runtime lock never held across a switch. The holder's fiber pointer is
 * compared, never followed, by another worker; a waiter's is followed only under the lock while it is linked. */
struct byn_async_mutex {
    byn_lock lock;
    byn_fiber* holder; /* NULL while free */
    byn_amutex_wait* head; /* waiters, oldest first */
    byn_amutex_wait* tail;
    const char* decl_file;
    int decl_line;
    const char* lock_file; /* the holder's `lock()` */
    int lock_line;
};

byn_async_mutex* byn_async_mutex_new(int64_t size, const char* file, int line) {
    byn_async_mutex* m = byn_lock_block(BYN_LOCK_PAYLOAD(byn_async_mutex), size, file, line);
    byn_lock_init(&m->lock);
    m->decl_file = file;
    m->decl_line = line;
    return m;
}

void* byn_async_mutex_value(byn_async_mutex* m) {
    if (!m) byn_panic("lock guard used after unlock", NULL, 0);
    return (unsigned char*)m + BYN_LOCK_PAYLOAD(byn_async_mutex);
}

/* Under m's lock: takes w off m's queue when it is still on it. */
static void byn_async_mutex_unlink(byn_async_mutex* m, byn_amutex_wait* w) {
    if (!w->linked) return;
    byn_amutex_wait* prev = NULL;
    for (byn_amutex_wait* q = m->head; q; prev = q, q = q->next) {
        if (q != w) continue;
        if (prev) prev->next = q->next;
        else m->head = q->next;
        if (m->tail == q) m->tail = prev;
        break;
    }
    w->linked = false;
    w->next = NULL;
}

/* A cancel takes a parked waiter off the queue, unless the hand-off settled it first (then it holds the mutex and its
 * wake is on its way; byn_async_mutex_lock hands it on). Runs on f's home. */
static void byn_async_mutex_unpark(byn_fiber* f) {
    byn_amutex_wait* w = f->chan_wait;
    if (!w) return;
    byn_lock_take(&w->m->lock);
    byn_async_mutex_unlink(w->m, w);
    byn_lock_give(&w->m->lock);
}

uint32_t byn_async_mutex_lock(byn_async_mutex* m, const char* file, int line) {
    byn_fiber* f = byn_fiber_self();
    if (f->cancel) return BYN_STATUS_CANCELED;
    byn_lock_take(&m->lock);
    if (m->holder == f) {
        const char* lf = m->lock_file;
        int ll = m->lock_line;
        byn_lock_give(&m->lock);
        byn_lock_relock("AsyncMutex", m->decl_file, m->decl_line, lf, ll, file, line);
    }
    if (!m->holder) {
        m->holder = f;
        m->lock_file = file;
        m->lock_line = line;
        byn_lock_give(&m->lock);
        return 0;
    }
    if (byn_sched_state_now()->kind == BYN_IO_BLOCKING) {
        byn_lock_give(&m->lock);
        f->waits_on = "AsyncMutex.lock";
        byn_sched_deadlock(f);
    }
    byn_amutex_wait w = {.m = m, .f = f, .seq = f->park_seq + 1, .linked = true};
    if (m->tail) m->tail->next = &w;
    else m->head = &w;
    m->tail = &w;
    byn_lock_give(&m->lock);
    f->chan_wait = &w;
    uint32_t st = byn_sched_park_on(BYN_PARK_LOCK, "AsyncMutex.lock");
    f->chan_wait = NULL;
    byn_lock_take(&m->lock);
    byn_async_mutex_unlink(m, &w); /* a wake that was not the hand-off left it queued */
    bool mine = m->holder == f;
    if (mine) {
        m->lock_file = file;
        m->lock_line = line;
    }
    byn_lock_give(&m->lock);
    if (st && mine) byn_async_mutex_unlock(m); /* canceled after the hand-off: hand it on */
    if (!st && !mine) byn_panic("internal error: an AsyncMutex waiter woke without the mutex", file, line);
    return st;
}

void byn_async_mutex_unlock(byn_async_mutex* m) {
    byn_lock_take(&m->lock);
    byn_amutex_wait* next = m->head;
    m->holder = next ? next->f : NULL;
    if (next) {
        m->head = next->next;
        if (!m->head) m->tail = NULL;
        next->linked = false;
        next->next = NULL;
        byn_sched_wake_at(next->f, next->seq);
    }
    byn_lock_give(&m->lock);
}

void byn_async_mutex_free(byn_async_mutex* m) {
    if (!m) return;
    byn_lock_fini(&m->lock);
    byn_release(&byn_general, m);
}

int64_t byn_async_mutex_waiting(byn_async_mutex* m) {
    byn_lock_take(&m->lock);
    int64_t n = 0;
    for (byn_amutex_wait* q = m->head; q; q = q->next) n++;
    byn_lock_give(&m->lock);
    return n;
}

bool byn_async_mutex_held(byn_async_mutex* m) {
    byn_lock_take(&m->lock);
    bool held = m->holder != NULL;
    byn_lock_give(&m->lock);
    return held;
}

/* ── Arc (spec 027 phase 2, plan P16; T275) ──────────────────────────────── */

struct byn_arc {
    int64_t count; /* atomic: the live handles */
};

byn_arc* byn_arc_new(int64_t size, const char* file, int line) {
    byn_arc* a = byn_lock_block(BYN_LOCK_PAYLOAD(byn_arc), size, file, line);
    a->count = 1;
    return a;
}

void* byn_arc_value(byn_arc* a) {
    return (unsigned char*)a + BYN_LOCK_PAYLOAD(byn_arc);
}

byn_arc* byn_arc_share(byn_arc* a) {
    byn_atomic_add(&a->count, 1);
    return a;
}

/* The counts are sequentially consistent, so every other handle's reads of the payload happen before the last drop
 * frees it. */
void byn_arc_drop(byn_arc* a, void (*drop)(void* value)) {
    if (!a || byn_atomic_add(&a->count, -1) != 0) return;
    if (drop) drop(byn_arc_value(a));
    byn_release(&byn_general, a);
}

int64_t byn_arc_count(byn_arc* a) {
    return byn_atomic_load(&a->count);
}

/* ── Atomic (spec 027 phase 2, plan P16; T276) ───────────────────────────── */

#if defined(_MSC_VER) && !defined(__clang__)
/* W is the Interlocked operand type of the width; a load is a compare-exchange of 0 with 0. */
#define BYN_ATOMIC_OPS(N, T, W, CAS, XCHG, XADD)                                                                     \
    T byn_atomic##N##_load(T* p) { return (T)CAS((W volatile*)p, 0, 0); }                                           \
    void byn_atomic##N##_store(T* p, T v) { (void)XCHG((W volatile*)p, (W)v); }                                     \
    T byn_atomic##N##_add(T* p, T v) { return (T)XADD((W volatile*)p, (W)v); }                                      \
    T byn_atomic##N##_exchange(T* p, T v) { return (T)XCHG((W volatile*)p, (W)v); }                                 \
    bool byn_atomic##N##_compare_exchange(T* p, T expect, T to) {                                                   \
        return (T)CAS((W volatile*)p, (W)to, (W)expect) == expect;                                                  \
    }
BYN_ATOMIC_OPS(8, uint8_t, char, _InterlockedCompareExchange8, _InterlockedExchange8, _InterlockedExchangeAdd8)
BYN_ATOMIC_OPS(16, uint16_t, short, _InterlockedCompareExchange16, _InterlockedExchange16, _InterlockedExchangeAdd16)
BYN_ATOMIC_OPS(32, uint32_t, long, _InterlockedCompareExchange, _InterlockedExchange, _InterlockedExchangeAdd)
BYN_ATOMIC_OPS(64, uint64_t, LONG64, InterlockedCompareExchange64, InterlockedExchange64, InterlockedExchangeAdd64)
#else
#define BYN_ATOMIC_OPS(N, T)                                                                                         \
    T byn_atomic##N##_load(T* p) { return __atomic_load_n(p, __ATOMIC_SEQ_CST); }                                   \
    void byn_atomic##N##_store(T* p, T v) { __atomic_store_n(p, v, __ATOMIC_SEQ_CST); }                             \
    T byn_atomic##N##_add(T* p, T v) { return __atomic_fetch_add(p, v, __ATOMIC_SEQ_CST); }                         \
    T byn_atomic##N##_exchange(T* p, T v) { return __atomic_exchange_n(p, v, __ATOMIC_SEQ_CST); }                   \
    bool byn_atomic##N##_compare_exchange(T* p, T expect, T to) {                                                   \
        return __atomic_compare_exchange_n(p, &expect, to, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);              \
    }
BYN_ATOMIC_OPS(8, uint8_t)
BYN_ATOMIC_OPS(16, uint16_t)
BYN_ATOMIC_OPS(32, uint32_t)
BYN_ATOMIC_OPS(64, uint64_t)
#endif
#undef BYN_ATOMIC_OPS
