/* Bayan runtime: the C support every compiled program links against.
 *
 * Panics, printing, formatting, checked arithmetic, bounds checks, allocators, lists.
 * Overflow, narrowing casts, bounds, division by zero and invalid chars are checked
 * in every mode; only +% -% *% wrap and +| -| *| saturate. */
#ifndef BAYAN_RT_H
#define BAYAN_RT_H

/* Bumped on every change to the runtime source. */
#define BYN_RUNTIME_VERSION 44

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#if defined(__GNUC__) || defined(__clang__)
#define BYN_NORETURN __attribute__((noreturn))
#define BYN_COLD __attribute__((cold))
#define BYN_UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#define BYN_NORETURN _Noreturn
#define BYN_COLD
#define BYN_UNLIKELY(x) (x)
#endif

/* The fiber backend that runs each fiber on its own OS thread (bayan-rt.c, Fibers): chosen under Fil-C, which rejects
 * inline assembly, and under BYN_FIBER_FORCE_THREAD, to test it on a plain compiler; Windows keeps its own fibers.
 * Each OS thread (main or worker) owns a carrier holding its per-worker state; fibers created on it share that carrier
 * through a thread-local pointer and take turns under the carrier's baton, so multiple workers still run concurrently. */
#if !defined(_WIN32) && !defined(__wasm32__) && (defined(__FILC__) || defined(BYN_FIBER_FORCE_THREAD))
#ifndef BYN_FIBER_THREAD
#define BYN_FIBER_THREAD
#endif
#endif

/* ── Strings ─────────────────────────────────────────────────────────────── */

/* Valid UTF-8, not NUL-terminated. Literals point into static storage. */
typedef struct byn_str {
    const uint8_t* ptr;
    int64_t len;
} byn_str;

/* `Text` (spec 033): text it owns alone, with the allocator that made its block. The zero value is the empty text. */
typedef struct byn_text {
    const uint8_t* ptr;
    int64_t len;
    struct byn_alloc* alloc;
} byn_text;

#define BYN_STR(lit, n) ((byn_str){(const uint8_t*)(lit), (n)})

/* `Target.os` / `Target.arch` of a build with no `--target`: the C compiler's own target, resolved by the preprocessor,
 * as the ordinal of its case of `Os` (linux, macos, windows, wasi) and `Arch` (x64, arm64, wasm32). A C compiler with
 * no Bayan target gets an undeclared name, so a program that reads them fails to compile there (spec 031 R22, Q1371). */
typedef int32_t byn_builtin_Os;
typedef int32_t byn_builtin_Arch;
#if defined(_WIN32)
#define BYN_HOST_OS 2
#elif defined(__APPLE__)
#define BYN_HOST_OS 1
#elif defined(__linux__)
#define BYN_HOST_OS 0
#elif defined(__wasm32__)
#define BYN_HOST_OS 3
#else
#define BYN_HOST_OS byn_no_bayan_os_for_this_c_compiler
#endif
#if defined(__aarch64__) || defined(_M_ARM64)
#define BYN_HOST_ARCH 1
#elif defined(__x86_64__) || defined(_M_X64)
#define BYN_HOST_ARCH 0
#elif defined(__wasm32__)
#define BYN_HOST_ARCH 2
#else
#define BYN_HOST_ARCH byn_no_bayan_arch_for_this_c_compiler
#endif

/* ── Panics ──────────────────────────────────────────────────────────────── */

BYN_NORETURN void byn_panic(const char* msg, const char* file, int line);
BYN_NORETURN void byn_panic_str(byn_str msg, const char* file, int line);
/* `todo(msg)`: prints `pending: msg` and exits with 4, which the test runner reports as pending. */
BYN_NORETURN void byn_todo_str(byn_str msg, const char* file, int line);
BYN_NORETURN void byn_unreachable(const char* file, int line);

/* One cold trap per kind (J89), called after a single compare, so the hot path is only the test. */
static inline BYN_NORETURN BYN_COLD void bayan_trap_bounds(const char* file, int line) { byn_panic("index out of range", file, line); }
static inline BYN_NORETURN BYN_COLD void bayan_trap_slice(const char* file, int line) { byn_panic("slice out of range", file, line); }
static inline BYN_NORETURN BYN_COLD void bayan_trap_overflow(const char* file, int line) { byn_panic("arithmetic overflow", file, line); }
static inline BYN_NORETURN BYN_COLD void bayan_trap_range(const char* file, int line) { byn_panic("value out of range for the target type", file, line); }
static inline BYN_NORETURN BYN_COLD void bayan_trap_divide(const char* file, int line) { byn_panic("division by zero", file, line); }
static inline BYN_NORETURN BYN_COLD void bayan_trap_scalar(const char* file, int line) { byn_panic("value is not a Unicode scalar", file, line); }

/* ── Panic handlers ──────────────────────────────────────────────────────── */

/* What a `defer panicking` handler and `Panic.handler` receive. The message stays valid until the process aborts. */
typedef struct byn_panic_info {
    byn_str message;
} byn_panic_info;

/* A `defer panicking` handler: a record on the thread's list, pushed where its scope declares it and popped as the scope
 * ends. On a panic the runtime unlinks the innermost record and longjmps into its frame, where the handler runs and calls
 * byn_panic_resume for the next one. Plain `defer` and `defer failing` never run on a panic. wasm32-wasi has no
 * setjmp, so there handlers are registered but never run. */
#ifdef __wasi__
typedef struct byn_panic_handler {
    struct byn_panic_handler* prev;
} byn_panic_handler;
#define BYN_PANIC_CATCH(h) 0
#else
#include <setjmp.h>
typedef struct byn_panic_handler {
    struct byn_panic_handler* prev;
    jmp_buf jump;
} byn_panic_handler;
#define BYN_PANIC_CATCH(h) setjmp((h)->jump)
#endif

#if defined(BYN_FIBER_THREAD)
byn_panic_handler** byn_panic_handlers_slot(void);
#define byn_panic_handlers (*byn_panic_handlers_slot())
#else
extern _Thread_local byn_panic_handler* byn_panic_handlers;
#endif
/* Set by `Panic.handler = f`, the first statement of `main`; runs after the handlers and before the trace. */
extern void (*byn_on_panic)(byn_panic_info);
/* `Process.cleanup = f` (§7.6): set from a leading statement of `main`; installs the fatal-signal handler. */
void byn_process_cleanup_set(void (*f)(void));
/* Runs the cleanup hook if one is set and it has not run yet. */
void byn_process_cleanup_run(void);
/* `Signals` (§13.11): `Signal` ordinals (resize, stop, resume, interrupt, terminate, hangup, quit). `cases` is a
 * bit mask of them. byn_signals_open traps a capacity below 1 and returns BYN_IO_ALREADY_EXISTS when an open receiver
 * claims one of the cases; byn_sigrecv_receive parks until a case is pending and returns it, or -2 when canceled, and
 * panics under Io.Blocking with none pending. Windows: CTRL_C/CTRL_BREAK map to interrupt and CLOSE/LOGOFF/SHUTDOWN
 * map to terminate; other cases are accepted and never fire, and stopNow does nothing. */
typedef int32_t byn_builtin_Signal;
typedef struct byn_sigrecv byn_sigrecv;
uint32_t byn_signals_open(uint32_t cases, int64_t capacity, byn_sigrecv** out, const char* file, int line);
int64_t byn_sigrecv_take(byn_sigrecv* r);
int64_t byn_sigrecv_receive(byn_sigrecv* r);
void byn_sigrecv_close(byn_sigrecv* r);
void byn_signals_stop_now(void);
/* Null unless an instrumented build sets it; runs once, just before a panic aborts. */
extern void (*byn_cov_flush)(void);

static inline void byn_panic_push(byn_panic_handler* h) {
    h->prev = byn_panic_handlers;
    byn_panic_handlers = h;
}

static inline void byn_panic_pop(byn_panic_handler* h) { byn_panic_handlers = h->prev; }

/* Whether a panic has started the process's abort (spec 027 P7): the first panic, on any worker, sets it; a worker
 * that panics after it runs none of its handlers and waits for that abort, so the children are killed and the abort
 * runs once. For tests. */
int64_t byn_panic_aborting(void);
/* The panic in progress, for a handler's `(p)`. */
byn_panic_info byn_panic_current(void);
/* Ends a handler: runs the next one of the running fiber's chain; at its end kills every live streamed child's tree
 * (byn_kill_all_children), then runs `Panic.handler`, prints the trace and aborts. */
BYN_NORETURN void byn_panic_resume(void);
/* `Test.assertPanics`: runs `fn(env)` catching any panic raised inside it; panics if `fn` returns without panicking, or
 * if `has_expected` is true and the panic message does not contain `expected`. */
void byn_panic_catch(void (*byn_fn)(void*), void* env, bool has_expected, byn_str expected, const char* file, int line);

/* ── Ownership checker (debug builds) ────────────────────────────────────── */

/* Debug programs define BYN_DEBUG before including this header; safe and fast ones never see these. bayan-rt.c
 * compiles the checker unless built with -DBYN_NDEBUG (the toolchain passes it for safe and fast builds). */

#ifdef BYN_DEBUG
/* Where a local was moved out; line 0 while it holds a value. */
typedef struct byn_own_slot {
    const char* file;
    int line;
} byn_own_slot;

/* Records `place` as the owner of `storage` (a List's elements, a Map's keys, a growable StrBuf's bytes, an
 * Owned box); panics when another place already owns it. NULL storage is never recorded. */
void byn_own_claim(const void* storage, const void* place, const char* type, const char* file, int line);
/* `storage` leaves its owner (a move or a return); the next claim takes it. */
void byn_own_release(const void* storage);
/* As byn_own_release, but only if `place` owns it (the place is overwritten). */
void byn_own_drop(const void* storage, const void* place);
/* Panics when the local behind `slot` was moved out. */
void byn_own_read(const byn_own_slot* slot, const char* type, const char* file, int line);
/* Storage grew from `from` into `to`. */
void byn_own_rekey(const void* from, const void* to);
/* Storage in [lo, hi) was freed. */
void byn_own_forget(const void* lo, const void* hi);
#endif

/* ── Output and formatting ───────────────────────────────────────────────── */

typedef enum byn_writer_mode {
    BYN_WRITE_STDOUT,   /* flush to standard output when full */
    BYN_WRITE_STDERR,   /* flush to standard error when full (print(…, to: .stderr)) */
    BYN_WRITE_TRUNCATE, /* drop what does not fit (panic messages) */
    BYN_WRITE_STRICT,   /* panic when full (StrBuf(buf)) */
    BYN_WRITE_GROW,     /* StrBuf() before its first block; the first growth makes it BYN_WRITE_OWN */
    BYN_WRITE_OVER,     /* borrowed bytes, then BYN_WRITE_OWN once outgrown (StrBuf.over(span)) */
    BYN_WRITE_TEMP,     /* compiler-made interpolation temporary: grows in place, nobody views it before asString */
    BYN_WRITE_OWN,      /* a StrBuf's own block of cap + 1 bytes: buf[cap] is 1 once text was viewed from it
                         * (byn_strbuf_str). Unviewed, it grows in place and byn_strbuf_release frees it; viewed, the
                         * block belongs to the text: growth takes a fresh one and a release leaves it (Q745, Q1380) */
} byn_writer_mode;

typedef struct byn_alloc byn_alloc;

/* Formats text into caller-provided bytes; only GROW, OVER, TEMP and OWN allocate. */
typedef struct byn_writer {
    uint8_t* buf;
    int64_t cap;
    int64_t len;
    byn_writer_mode mode;
    const char* file;
    int line;
    byn_alloc* alloc;
} byn_writer;

void byn_w_bytes(byn_writer* w, const uint8_t* p, int64_t n);
void byn_w_str(byn_writer* w, byn_str s);
void byn_w_i64(byn_writer* w, int64_t v);
void byn_w_u64(byn_writer* w, uint64_t v);
void byn_w_f64(byn_writer* w, double v);
void byn_w_f32(byn_writer* w, float v);
/* The float text engine (docs/float.md F2; since F3 byn_w_f64, byn_w_f32 and byn_float_parse call it). `bits` is the f64
 * bit pattern, or the f32 one when single. Shortest round-trip text in SPEC §6.6 form; `{x, digits: n}`, n fractional
 * digits rounded once from the exact value, ties to even, always fixed, nan and inf as their shortest text (revision
 * 0030); the correctly rounded parse of the tryParse form, no allocation, time linear in the input. */
void byn_fp_w_short(byn_writer* w, uint64_t bits, bool single);
void byn_fp_w_digits(byn_writer* w, uint64_t bits, bool single, int64_t digits);
bool byn_fp_parse(byn_str s, bool single, double* out);
void byn_w_bool(byn_writer* w, bool v);
void byn_w_char(byn_writer* w, uint32_t c);
/* Ends a print: appends a newline and flushes the buffer to standard output, or to standard error. */
void byn_w_println(byn_writer* w);

/* The built-in Stream: stdout, stderr, in that order. */
typedef int32_t byn_builtin_Stream;
/* `print`: the text and a newline, buffered on standard output; on standard error after flushing standard output. */
void byn_print(byn_builtin_Stream stream, byn_str s);
void byn_stdout_flush(void);
/* Reports a failed `main` or test: flushes output and writes `error: <summary>` to standard error. */
void byn_report_error(byn_str summary);
/* The built-in LogLevel: debug, info, warn, error, in that order. */
typedef int32_t byn_builtin_LogLevel;
/* `log`: flushes output and writes `<level>: <text>` to standard error, control characters escaped. */
void byn_log(byn_builtin_LogLevel level, byn_str text);

/* ── Strings ─────────────────────────────────────────────────────────────── */

bool byn_str_eq(byn_str a, byn_str b);
int byn_str_cmp(byn_str a, byn_str b);
bool byn_str_starts_with(byn_str s, byn_str prefix);
bool byn_str_ends_with(byn_str s, byn_str suffix);
bool byn_str_contains(byn_str s, byn_str text);
/* `s.runeCount`: the number of code points, O(n). */
int64_t byn_str_rune_count(byn_str s);
/* `s.isAscii`: every byte is below 0x80. */
bool byn_str_is_ascii(byn_str s);
/* The next code point at *pos (valid UTF-8 assumed), advancing *pos. */
uint32_t byn_str_next(byn_str s, int64_t* pos);
/* s[start..end] by byte offset; panics out of range or mid-code-point. */
byn_str byn_str_slice(byn_str s, int64_t start, int64_t end, const char* file, int line);
/* `s.position(x, from: i)`: the byte position of the first x at or after i, or -1; an empty x is found at i. */
int64_t byn_str_position(byn_str s, byn_str x, int64_t from, const char* file, int line);
/* `s.lastPosition(x)`: the byte position of the last x, or -1; an empty x is found at s.len. */
int64_t byn_str_last_position(byn_str s, byn_str x);
/* `s.count(x)`: non-overlapping occurrences of x; 0 for an empty x. */
int64_t byn_str_count(byn_str s, byn_str x);
/* `s.trimmed(from:)` without ASCII whitespace at the start (edge 0), the end (edge 1) or both (edge 2). A view of s. */
byn_str byn_str_trimmed(byn_str s, int32_t edge);
/* `s.trimmed(by: runes)` without the given code points at both ends. A view of s. */
byn_str byn_str_trimmed_by(byn_str s, const uint32_t* runes, int64_t n);
/* `s.lowercased()` / `s.uppercased()`: each code point's Unicode simple case mapping (revision 0015), into a new string. */
byn_str byn_str_case(byn_str s, bool upper, byn_alloc* to);
/* `s.equals(t, as: .caseless)`: equal after ASCII case folding. */
bool byn_str_eq_caseless(byn_str a, byn_str b);
/* `s.replaced(x, by: y)`: every non-overlapping x replaced; an empty x panics. */
byn_str byn_str_replaced(byn_str s, byn_str x, byn_str y, byn_alloc* to, const char* file, int line);
/* `s.repeated(n)`: n copies of s; a negative n panics. */
byn_str byn_str_repeated(byn_str s, int64_t n, byn_alloc* to, const char* file, int line);
/* `xs.joined(by: sep)` on a span of strings. */
byn_str byn_str_joined(const byn_str* xs, int64_t n, byn_str sep, byn_alloc* to);
/* `s.runes.take(n)`: the first n code points of s (all of s when it has fewer). A view of s. */
byn_str byn_str_take_runes(byn_str s, int64_t n, const char* file, int line);
/* `s.runes.skip(n)` / `s.runes.takeLast(n)`: s after its first n code points, or its last n. Views of s. */
byn_str byn_str_skip_runes(byn_str s, int64_t n, const char* file, int line);
byn_str byn_str_take_last_runes(byn_str s, int64_t n, const char* file, int line);
/* `s.padded(to: n, by: c)`: s with c appended until it has n code points; s copied when it already has. */
byn_str byn_str_padded(byn_str s, int64_t n, uint32_t c, byn_alloc* to, const char* file, int line);
/* `string(bytes)`: the bytes formatted as a list, `[104, 105]`. */
byn_str byn_bytes_string(const uint8_t* p, int64_t n, byn_alloc* to);

/* The views `s.runes`, `s.utf16`, `s.lines` and `s.parts(by:, limit:)`, walked by `for` with a byte cursor.
   `pending` holds a UTF-16 low surrogate not yet returned; `limit` counts down the parts still allowed (0: no limit).
   A `rune` separator is kept encoded in `rune`, with `sep.ptr` NULL and `sep.len` its length. */
typedef struct byn_text_view {
    byn_str s;
    byn_str sep;
    int64_t limit;
    uint16_t pending;
    uint8_t rune[4];
} byn_text_view;
/* Whether the view has another item at pos; `parts` marks its end with pos -1. */
bool byn_view_more(byn_text_view v, int64_t pos, int32_t kind);
/* `s.parts(by: sep, limit: n)`; an empty sep or a negative limit panics. */
byn_text_view byn_parts(byn_str s, byn_str sep, int64_t limit, const char* file, int line);
/* `s.parts(by: c, limit: n)` with a `rune` separator; a negative limit panics. */
byn_text_view byn_parts_rune(byn_str s, uint32_t c, int64_t limit, const char* file, int line);
uint16_t byn_utf16_next(byn_text_view* v, int64_t* pos);
byn_str byn_lines_next(byn_text_view* v, int64_t* pos);
byn_str byn_parts_next(byn_text_view* v, int64_t* pos);
/* `s.utf16.copy()`: the UTF-16 code units of s; ptr from `to`, *len set. */
uint16_t* byn_utf16_copy(byn_str s, int64_t* len, byn_alloc* to);

/* ── Bounds ──────────────────────────────────────────────────────────────── */

static inline int64_t byn_index(int64_t i, int64_t len, const char* file, int line) {
    if (BYN_UNLIKELY((uint64_t)i >= (uint64_t)len)) bayan_trap_bounds(file, line);
    return i;
}

/* Validates a slice [start, end) of a sequence of length len. */
static inline void byn_slice_check(int64_t start, int64_t end, int64_t len, const char* file, int line) {
    if (BYN_UNLIKELY(start < 0 || end < start || end > len)) bayan_trap_slice(file, line);
}

/* Resolves slice bounds: a mode of 0 is an offset from the start, 1 from the end, 2 absent. */
static inline void byn_slice_range(int64_t len, int64_t start, int start_mode, int64_t end, int end_mode, bool inclusive,
                                   const char* file, int line, int64_t* from, int64_t* to) {
    /* Out-of-range offsets are rejected before any arithmetic, so `len - start` and `e + 1` cannot overflow. */
    if (BYN_UNLIKELY((start_mode == 1 && (uint64_t)start > (uint64_t)len) || (end_mode == 1 && (uint64_t)end > (uint64_t)len)))
        bayan_trap_slice(file, line);
    int64_t s = start_mode == 2 ? 0 : start_mode == 1 ? len - start : start;
    int64_t e = end_mode == 2 ? len : end_mode == 1 ? len - end : end;
    if (inclusive && end_mode != 2) {
        if (BYN_UNLIKELY(e == INT64_MAX)) bayan_trap_slice(file, line);
        e += 1;
    }
    byn_slice_check(s, e, len, file, line);
    *from = s;
    *to = e;
}

/* `xs.sort()`: a stable sort of n elements of size bytes in place, without allocating; less(a, b) orders them. */
void byn_sort(void* p, int64_t n, int64_t size, bool (*less)(const void* a, const void* b));
/* byn_sort with a context passed to each comparison (List.sort(by:)); stable, in place, allocates nothing. */
void byn_sort_ctx(void* p, int64_t n, int64_t size, bool (*less)(void* ctx, const void* a, const void* b), void* ctx);

/* ── Allocators ──────────────────────────────────────────────────────────── */

struct byn_alloc {
    /* Grows (or allocates, when old is NULL) a block; the old block's bytes are kept. */
    void* (*resize)(byn_alloc* self, void* old, int64_t old_size, int64_t new_size);
};

/* The default allocator for `main` (malloc/realloc; never freed in v0.1). */
extern byn_alloc byn_general;
/* `context.allocator`; set by `context (allocator: …)`. One per thread (spec 027 P7): each worker has its own, and the
 * fiber switch saves and restores it per fiber. */
#if defined(BYN_FIBER_THREAD)
byn_alloc** byn_context_slot(void);
#define byn_context (*byn_context_slot())
#else
extern _Thread_local byn_alloc* byn_context;
#endif
/* Frees a scratch block taken from `from` where it can: General's; an arena's stays until reset. Only those two allocators
 * exist; a new one whose blocks must be freed one by one needs a case here, or every release-on-replace site (ListReplace)
 * leaks under it. */
void byn_release(byn_alloc* from, void* p);
/* Releasing a value of a recursive type (Q1413). The release helper of such a type counts its levels in a `byn_rel`; at
 * BYN_REL_DEPTH it sets a `List`, `Map` or box aside here, and byn_rel_drain releases those from the top, so the stack a
 * release needs does not grow with the value's depth. */
#define BYN_REL_DEPTH 96
typedef struct byn_rel {
    int64_t depth;
    unsigned char* items; /* the values set aside, each followed by its byn_rel_item */
    size_t len;
    size_t cap;
} byn_rel;
typedef void (*byn_rel_fn)(void* v, byn_rel* w);
/* Copies the `size` bytes at `v` for a later `fn(copy, w)`. False when there is no memory for it or it is too large: the
 * caller then releases it at once, one level deeper. */
bool byn_rel_defer(byn_rel* w, byn_rel_fn fn, const void* v, size_t size);
void byn_rel_drain(byn_rel* w);
/* An `Owned<T>` box (callbacks task 2): size bytes copied from v into a block of `from`, behind a header that records
 * `from`, so byn_owned_release frees with that allocator whatever `context.allocator` is then (spec §16.1 rule 9). */
void* byn_owned_new(const void* v, int64_t size, byn_alloc* from);
/* Frees an `Owned<T>` box with the allocator recorded in it (an arena's block stays until its reset); NULL does
 * nothing. */
void byn_owned_release(void* p);

/* ── Stored callbacks: the registry (§18.1 rules 6, 10, 12–14, 20) ───────── */

/* A key is a slot index in the high bits and the slot's generation in the low bits: 32 + 32 on a 64-bit target, 16 + 16
 * on a 32-bit one, or when a build defines BYN_CB_NARROW_KEYS to test the 16 + 16 layout on a 64-bit host. The generation
 * starts at 1, so no key is null. */
#if defined(BYN_CB_NARROW_KEYS) || SIZE_MAX <= 0xFFFFFFFFu
#define BYN_CB_KEY_BITS 16
#else
#define BYN_CB_KEY_BITS 32
#endif
/* A slot whose generation reaches this value is retired: the value is never issued, so the slot is never reused. */
#define BYN_CB_GEN_MAX (((uint64_t)1 << BYN_CB_KEY_BITS) - 1)
/* The hard limit on slots in the one registry: the most a key's index can name. The table grows from 4096 slots in
 * doubling chunks that never move; they come from calloc, never from context.allocator. */
#ifndef BYN_CB_CAP
#define BYN_CB_CAP (1ull << BYN_CB_KEY_BITS)
#endif

typedef enum byn_cb_state {
    BYN_CB_FREE,
    BYN_CB_LIVE,
    BYN_CB_CLOSING,   /* its Registration is being dropped; C may still call */
    BYN_CB_TOMBSTONE, /* a OnceKey whose handler is dropped, waiting for C's one call */
    BYN_CB_DRAINING,  /* released at depth above 0; the handler lives until the outermost return */
    BYN_CB_RETIRED,   /* generation reached BYN_CB_GEN_MAX; never reused */
} byn_cb_state;

/* What a reserve hands to the registry: the handler object, its vtable drop, and the allocator that made it (freed with
 * that allocator after the drop). `permanent` marks a handler that lives as long as the program (rule 20). */
typedef struct byn_cb_handler {
    void* ptr;
    void (*drop)(void* ptr);
    byn_alloc* alloc;
    bool permanent;
} byn_cb_handler;

/* Moves a handler into a free slot and returns its key. Panics `callback registry full` when no slot is free. */
void* byn_cb_reserve(byn_cb_handler h, const char* file, int line);
/* Release (rule 10): a stale key does nothing. Otherwise the generation advances; at depth 0 the handler is dropped and
 * freed, above 0 the slot becomes draining. */
void byn_cb_release(void* key);
/* Dropping a Registration (rule 9): live → closing. False when the key is stale or the slot is not live. */
bool byn_cb_begin_close(void* key);
/* Rule 9, OnceKey without a cancel: drops the handler and makes the slot a tombstone. At depth above 0 the call in
 * progress is the last one (rule 11), so this is a release that waits for the return. */
bool byn_cb_tombstone(void* key);
/* Callbacks.call (rule 13). True: run *handler, then call byn_cb_exit with the same key. False: return the else value.
 * Panics name `file`:`line`. `ref_this` is a method that takes `ref this`. */
bool byn_cb_enter(void* key, bool ref_this, void** handler, const char* file, int line);
void byn_cb_exit(void* key);
/* Rule 20: at exit and on abort. Closes the registry (every later enter returns its else value) and runs no unregister and
 * no handler. Debug builds report each live or closing slot that is not permanent as `callback leak: reserved at F:L`,
 * and each tombstone as `callback tombstone: reserved at F:L`, both on stderr. `main`'s return calls it, and so does a C
 * `exit` once anything was reserved. Only the first close does anything. The registry is thread-safe: workers reserve
 * and release concurrently. */
void byn_cb_close_at_exit(void);
/* Rule 20 after a test block: closes the registry and reports as above in every build mode; returns the leaks reported,
 * so a test that leaves one fails (§9.2). */
int byn_cb_close_test(void);

byn_cb_state byn_cb_state_of(void* key);
int64_t byn_cb_depth_of(void* key);
/* The slot a key names, and the generation that slot holds now (0 when the key names no slot). */
uint64_t byn_cb_index_of(void* key);
uint64_t byn_cb_generation_of(void* key);

typedef struct byn_arena byn_arena;
byn_arena* byn_arena_new(void);
void byn_arena_reset(byn_arena* a);
void byn_arena_free(byn_arena* a);
byn_alloc* byn_arena_alloc(byn_arena* a);

byn_str byn_str_copy(byn_str s, byn_alloc* to);
/* A `Text` holding a copy of s in a block of `to`; an empty s allocates nothing. */
byn_text byn_text_copy(byn_str s, byn_alloc* to);
/* The text borrowed as a `string`. */
static inline byn_str byn_text_str(byn_text t) { return (byn_str){t.ptr, t.len}; }
void* byn_copy_bytes(const void* p, int64_t n, byn_alloc* to);
/* The builtin `enum Radix` of `string(n, as:)`: 0 binary, 1 octal, 2 decimal, 3 hex. */
typedef int32_t byn_builtin_Radix;
/* The builtin `enum Edge` of `s.trimmed(from:)`: 0 start, 1 end. */
typedef int32_t byn_builtin_Edge;
/* The builtin `enum Align` of a `FormatSpec`: 0 start, 1 end, 2 center. */
typedef int32_t byn_builtin_Align;
/* `FormatSpec`: a hole's specs as `formatInto(ref StrBuf, as FormatSpec)` receives them; `digits` is -1 for none. */
typedef struct byn_format_spec {
    byn_builtin_Radix radix;
    bool debug;
    int64_t width;
    uint32_t fill;
    byn_builtin_Align align;
    int64_t digits;
} byn_format_spec;
/* The builtin `enum Comparison` of `s.equals(t, as:)`: 0 ordinal, 1 caseless. */
typedef int32_t byn_builtin_Comparison;
/* The builtin `enum Utf8Invalid` of `Utf8.decode(b, invalid:)`: 0 replace. */
typedef int32_t byn_builtin_Utf8Invalid;
/* v in radix, lowercase, no prefix or leading zeros. Decimal prints a signed v with its sign;
   the others print v's two's-complement bits at the type's width. */
byn_str byn_int_string(int64_t v, int32_t bits, bool is_signed, byn_builtin_Radix radix, byn_alloc* to);
/* `T.tryParse(text, as: radix)`: digits only, no prefix, sign or spaces, either letter case. Decimal takes a leading `-` on a
   signed type and checks the range; the other radixes read the type's bits, as `string(n, as:)` prints them. False when invalid. */
bool byn_int_parse(byn_str s, int32_t bits, bool is_signed, byn_builtin_Radix radix, int64_t* out);
/* `T.parse(text, as: radix)`: as `byn_int_parse`; -1 when it parses, -2 on overflow, otherwise the offset of the first bad
 * digit (the length when a digit is missing). */
int64_t byn_int_parse_at(byn_str s, int32_t bits, bool is_signed, byn_builtin_Radix radix, int64_t* out);
/* `f64.tryParse(text)` / `f32.tryParse(text)` (single): the float literal form without `_`, a leading `-`, digits, then an
   optional `.` and digits and an optional `e`/`E`, sign and digits; no spaces. Correctly rounded; ±∞ on overflow. False when invalid. */
bool byn_float_parse(byn_str s, bool single, double* out);
/* Two lowercase hex digits per byte (`Hex.encode`). */
byn_str byn_hex_encode(const uint8_t* p, int64_t n, byn_alloc* to);
/* `Hex.decode`: -1 and the bytes in `*out`, or the offset of the first non-hex digit (the length for an odd count). */
int64_t byn_hex_decode(byn_str s, uint8_t** out, byn_alloc* to);
/* `Path.isRooted`: .NET `Path.IsPathRooted` on this OS (on Windows a leading `\` or `/`, or a drive letter and `:`). */
bool byn_path_is_rooted(byn_str p);
/* `Path.fileName`: .NET `Path.GetFileName` on this OS, copied into `to`. */
byn_str byn_path_file_name(byn_str p, byn_alloc* to);
/* `Path.directoryName`: .NET `Path.GetDirectoryName` on this OS, copied into `*out` (runs of separators collapsed, and on Windows
   each one `\`). False, where .NET returns null, for an empty path (on Windows a blank one) or a root. */
bool byn_path_directory_name(byn_str p, byn_str* out, byn_alloc* to);
/* `Path.combine(a, b)`: .NET `Path.Combine(a, b)` on this OS, copied into `to`: `b` when `a` is empty or `b` rooted, else `a`
   and `b` joined by the OS separator unless `a` ends in a separator (any of them, on Windows) or `b` is empty. */
byn_str byn_path_combine(byn_str a, byn_str b, byn_alloc* to);
/* `Path.combine(paths)`: .NET `Path.Combine(params string[])` on this OS, copied into `to`: empty parts are skipped and the
   last rooted part restarts the result. */
byn_str byn_path_combine_span(const byn_str* p, int64_t n, byn_alloc* to);
/* `Path.fullPath(p)`: .NET `Path.GetFullPath(p)` on this OS, copied into `to`; a relative path is made full against the working
   directory. Panics on an empty path or one with a NUL byte, where .NET throws `ArgumentException`; for a relative path, also
   when the working directory cannot be read or (POSIX) is not valid UTF-8. */
byn_str byn_path_full_path(byn_str p, byn_alloc* to, const char* file, int line);
/* `Path.relative(from, to)`: .NET `Path.GetRelativePath(from, to)` on this OS, copied into `to`; both paths are made full against
   the working directory first. Panics on an empty path or one with a NUL byte, where .NET throws `ArgumentException`, and as
   byn_path_full_path on the working directory. */
byn_str byn_path_relative(byn_str from, byn_str path, byn_alloc* to, const char* file, int line);

/* Makes room for `need` elements: grows *ptr (capacity *cap) through alloc. */
void byn_list_reserve(void** ptr, int64_t* cap, int64_t need, int64_t elem_size, byn_alloc* alloc);

/* ── Maps ────────────────────────────────────────────────────────────────── */

/* The 128-bit key of every key hash (low and high halves); `main` sets it (0 under `--test`, else from the OS CSPRNG). */
extern uint64_t byn_hash_seed;
extern uint64_t byn_hash_seed_hi;
void byn_hash_seed_init(bool fixed);
/* SipHash-1-3 over n bytes, keyed by the seed. */
uint64_t byn_hash_bytes(const void* p, int64_t n);

/* The untyped part of `Map<K, V>`: entries are dense arrays in insertion order (keys and values live in the
 * typed struct), removed entries are tombstones until a rehash compacts them, and `index` is an open-addressed
 * table of entry numbers (-1 empty) with `icap` slots, a power of two at least twice `cap`. */
typedef struct byn_map_hdr {
    int32_t* index;
    uint64_t* hashes;
    bool* dead;
    int64_t icap;
    int64_t cap;
    int64_t len;
    int64_t live;
    byn_alloc* alloc;
} byn_map_hdr;

/* Compares a stored key with a probe key (both point at a K). */
typedef bool (*byn_key_eq)(const void* a, const void* b);

/* `Map.tryGet` / `Map[k]` / `Map.contains`: the entry holding `key`, or -1 (wrapped as `V?`, panic, or `bool`). */
int64_t byn_map_find(const byn_map_hdr* h, const void* keys, int64_t ksize, const void* key, uint64_t hash, byn_key_eq eq);
/* The entry for `key`; a new one is appended (*added set) and the caller stores the key. */
int64_t byn_map_insert(byn_map_hdr* h, void** keys, int64_t ksize, void** vals, int64_t vsize, const void* key,
                       uint64_t hash, byn_key_eq eq, bool* added);
bool byn_map_remove(byn_map_hdr* h, const void* keys, int64_t ksize, const void* key, uint64_t hash, byn_key_eq eq);
void byn_map_clear(byn_map_hdr* h);
/* Copies the live entries of `src` in insertion order into fresh storage from `to`; `dst` gets the new header. */
void byn_map_copy(const byn_map_hdr* src, const void* keys, int64_t ksize, void** dkeys, const void* vals, int64_t vsize,
                  void** dvals, byn_map_hdr* dst, byn_alloc* to);

/* Folds `part` into the hash `h` (keyed SipHash-1-3 over both, 16 bytes), for keys hashed part by part. */
uint64_t byn_hash_mix(uint64_t h, uint64_t part);

/* ── Symbols ─────────────────────────────────────────────────────────────── */

/* `Symbol`: an index into the program's one symbol table. */
typedef struct byn_sym {
    uint32_t id;
} byn_sym;

/* Starts the table with the program's literal texts (sorted, `""` first), so literal i is ID i; `main` calls it once. */
void byn_sym_init(const byn_str* lits, uint32_t n);
/* `Symbol.intern`: the ID of `s`, adding a copy of a new text; the table and its text come from the general allocator and
 * are never freed. */
byn_sym byn_sym_intern(byn_str s);
/* `sym.text`: valid until the program exits. */
byn_str byn_sym_text(byn_sym s);

/* ── Program entry and Io ────────────────────────────────────────────────── */

/* True if the bytes are well-formed UTF-8 (no overlongs, surrogates or values above U+10FFFF). */
bool byn_utf8_valid(const uint8_t* p, int64_t n);
/* Byte offset of the first invalid sequence (its first byte), or -1 when the bytes are well-formed UTF-8. */
int64_t byn_utf8_invalid_at(const uint8_t* p, int64_t n);
/* `Utf8.decode(bytes, invalid: .replace)`: a copy with each invalid sequence as U+FFFD. */
byn_str byn_utf8_decode_replace(const uint8_t* p, int64_t n, byn_alloc* to);

/* argv[1..argc-1] as strings. Writes `error: argument N is not valid UTF-8` (N from 1) and exits 1 on bad input.
 * On Windows they come from the UTF-16 command line instead of `argv`, and `*argc` is set to their count. */
byn_str* byn_args(int* argc, char** argv);

/* `IoError` codes 1 to 14: the compiler numbers its variants first, then `Utf8Error` (15); user error variants start at 20. */
#define BYN_IO_NOT_FOUND 1u
#define BYN_IO_PERMISSION_DENIED 2u
#define BYN_IO_INVALID_UTF8 3u
#define BYN_IO_NOT_A_DIRECTORY 4u
#define BYN_IO_OTHER 5u
#define BYN_IO_INVALID_INPUT 6u
#define BYN_IO_UNSUPPORTED 7u
#define BYN_IO_CROSS_DEVICE 8u
#define BYN_IO_IS_DIRECTORY 9u
/* detail-carrying: writes *detail (the signal number), field 0 of `IoError.signaled(i32 signal, string stdout, string stderr)`. */
#define BYN_IO_SIGNALED 10u
/* `IoError.timeout(Duration after, string stdout, string stderr)`: no runtime detail (the caller knows the timeout); the
 * captured streams are in `*out`, as for `BYN_IO_SIGNALED`. */
#define BYN_IO_TIMEOUT 11u
/* `Utf8Error.invalidSequence(i64 at)`: no runtime detail; `bynh_utf8_decode` writes it. */
/* `IoError.closed` and `IoError.lineTooLong(i64 limit)`: no runtime call fails them yet (spec 027 T32 added the cases). */
#define BYN_IO_CLOSED 12u
#define BYN_IO_LINE_TOO_LONG 13u
/* `Fs.rename` onto a non-empty directory (EEXIST/ENOTEMPTY; on Windows, onto any existing directory). */
#define BYN_IO_ALREADY_EXISTS 14u
#define BYN_UTF8_INVALID_SEQUENCE 15u

/* Reads a whole file into memory from `alloc`. Returns 0 or an `IoError` code. */
uint32_t byn_io_read(byn_str path, uint8_t** ptr, int64_t* len, byn_alloc* alloc);
/* As byn_io_read, and the bytes must be UTF-8. `out` may be NULL. */
uint32_t byn_io_read_text(byn_str path, byn_str* out, byn_alloc* alloc);
/* `Io.stdin.readAllBytes`: the rest of standard input, bytes as-is (not checked for UTF-8), from `alloc`. */
uint32_t byn_io_read_stdin_bytes(uint8_t** ptr, int64_t* len, byn_alloc* alloc);
/* `Io.stdin.readAll`: the same bytes as text; `BYN_IO_INVALID_UTF8` if they are not UTF-8. */
uint32_t byn_io_read_stdin(byn_str* out, byn_alloc* alloc);
/* No Bayan code calls this (`Io.stdin.read(to:)` is byn_io_stdin_read below); kept for the runtime C tests
 * (io-read-some.c, stdin-read.c, stdin-read-win.c). One read of at most `len` bytes from standard input into `ptr`,
 * bytes as-is, after flushing stdout; blocks until at least one byte is available. Writes the count to `*got` (may be NULL): 0 at end of input or
 * when `len` is 0. Returns 0 or an `IoError` code. */
uint32_t byn_io_read_stdin_some(uint8_t* ptr, int64_t len, int64_t* got);
/* Spec 027 T104, R11: the suspending stdin reads. Every stdin read, these and the three above, drains one shared
 * read-ahead first. Each flushes stdout first. In a scheduled fiber a read takes stdin in FIFO order (other readers
 * park behind it) and parks until poll(2) says fd 0 is readable; fd 0's flags are never changed (no O_NONBLOCK on
 * fds 0-2). Outside a fiber (Io.Blocking) the read blocks the thread. Windows reads blocking until T105.
 * byn_io_stdin_read: `Io.stdin.read(to:)` on an untrusted buffer (T162): the read-ahead, else one read of at most len
 * bytes into ptr; *got 0 at the end (the null). len below 1 traps. Returns 0, an IoError code or BYN_STATUS_CANCELED.
 * byn_io_stdin_read_line: `Io.stdin.readLine(max:)`, as byn_child_pipe_read_line: the line without "\n" or "\r\n",
 * a last unterminated line, then 0 with *got false; never buffers more than max + 2 bytes; too_long_code after
 * consuming max bytes; an invalid line is consumed and fails BYN_IO_INVALID_UTF8. max below 1 traps.
 * Under Io.Simulated both fail BYN_IO_UNSUPPORTED at once, reading nothing (027 plan Decision 7); the blocking reads
 * above keep working there. */
uint32_t byn_io_stdin_read(uint8_t* ptr, int64_t len, int64_t* got);
uint32_t byn_io_stdin_read_line(int64_t max, byn_str* out, bool* got, uint32_t too_long_code, byn_alloc* alloc);
uint32_t byn_io_write_file(byn_str path, const uint8_t* ptr, int64_t len);
/* `Io.listDir`: entry names without `.` and `..`, sorted by byte order, allocated from `alloc`. */
uint32_t byn_io_list_dir(byn_str path, byn_str** ptr, int64_t* len, byn_alloc* alloc);

/* `ProcessResult`: a child that exited; a signal-killed child is `BYN_IO_SIGNALED` instead. */
typedef struct byn_process {
    int32_t exit_code;
    byn_str out;
    byn_str err;
} byn_process;

/* How the wait for a child ended, for byn_wait_status. */
#define BYN_WAIT_DONE 0
#define BYN_WAIT_FAILED 1       /* waitpid failed (not EINTR), or WaitForSingleObject did */
#define BYN_WAIT_QUERY_FAILED 2 /* GetExitCodeProcess failed */
#define BYN_WAIT_TIMED_OUT 3
/* Maps a wait to 0 (with `*code`, the exit code) or an `IoError` code. A failed wait or query is `BYN_IO_OTHER`
 * and `raw` is ignored, so no exit code is made up; a timeout is `BYN_IO_TIMEOUT` (`*detail` untouched); off Windows
 * a signal-killed child (`raw` is the waitpid status) is `BYN_IO_SIGNALED` with `*detail` = the signal; on Windows
 * `raw` is the exit code. `detail` may be NULL. Compiled on every host. */
uint32_t byn_wait_status(int outcome, uint32_t raw, int32_t* code, int64_t* detail);
/* `Io.run`: spawns `program` (looked up on PATH when it has no path separator) with `args`,
 * never through a shell, and waits for it. Both streams are captured into `alloc`. `out` may be NULL.
 * A failed wait is `other`, a signal-killed child `signaled` with the signal in `*detail` (`detail` may be NULL)
 * and its captured streams still in `*out` (the payload of `.signaled`); if they are not UTF-8 it stays `signaled`
 * with `*out` untouched (empty streams).
 * On Windows a batch file (`.bat`, `.cmd`) is refused with `permissionDenied`, since cmd.exe would re-parse the arguments. */
uint32_t byn_io_run(byn_str program, const byn_str* args, int64_t nargs, byn_process* out, int64_t* detail, byn_alloc* alloc);
/* `Io.run` with its named arguments (015 S6). `directory` (NULL: ours) is where the child runs; one that does not exist
 * or is not a directory fails before anything starts. `input` (`ninput` < 0: the child shares our stdin) is written to
 * the child's stdin, which is then closed. Each of the `nenv` entries of `env_keys` replaces the inherited variable of
 * its name: with `env_vals[i]` as the value, or removed when `env_unset[i]` is set (`env_vals[i]` then unread). A NUL
 * in the directory, an empty name, `=` in a name or NUL in a name or set value is `invalidInput`. With `timeout_ms` >= 0
 * the child runs in its own process group (a Job object on Windows); once `timeout_ms` passes the group gets SIGTERM,
 * then SIGKILL after a grace period (the job is terminated), and the call is `timeout` with `*detail` untouched (the
 * caller knows the timeout) and what was captured before then in `*out` (empty streams if either is not UTF-8). With
 * `timeout_ms` >= 0 each stream also keeps only its first and its last BYN_RUN_KEEP bytes: when more was written, the
 * stream is its head and its tail, each decoded with U+FFFD for a cut or invalid sequence, around one
 * `\n… N bytes omitted …\n` line (N the bytes dropped), as the C# test runner's `BoundedCapture` keeps a test's output.
 * `timeout_ms` < 0 waits as long as the child runs and keeps every byte. */
uint32_t byn_io_run_with(byn_str program, const byn_str* args, int64_t nargs, const byn_str* directory, const uint8_t* input,
                         int64_t ninput, const byn_str* env_keys, const byn_str* env_vals, const bool* env_unset, int64_t nenv,
                         int64_t timeout_ms, byn_process* out, int64_t* detail, byn_alloc* alloc);
/* `Io.runBatch`'s command line: `cmd.exe /d /e:ON /v:OFF /s /c ""<path>" "<a1>" … "<an>""`, each argument
 * in double quotes as-is. False, with nothing built, when the path or an argument holds NUL, CR, LF, `"` or `%`,
 * or the path does not end in `.bat` or `.cmd` (any case). Otherwise `out` is from malloc. Compiled on every host. */
bool byn_batch_cmdline(byn_str path, const byn_str* args, int64_t nargs, byn_str* out);
/* `Io.runBatch`: runs the batch file through the system directory's cmd.exe with that command line and
 * captures it like byn_io_run. A refused argument is `invalidInput` (nothing starts); off Windows, `unsupported`. */
uint32_t byn_io_run_batch(byn_str path, const byn_str* args, int64_t nargs, byn_process* out, byn_alloc* alloc);
/* `Io.stdout.write` (fd 1, buffered with print) and `Io.stderr.write` (fd 2). No newline. */
void byn_io_write(int32_t fd, byn_str s);
int64_t byn_io_monotonic_nanos(void);
/* `Uptime.now()`: nanoseconds of the clock that counts through sleep (Linux CLOCK_BOOTTIME, macOS mach_continuous_time,
 * Windows QueryInterruptTimePrecise); panics if it cannot be read. Defined on Linux, macOS and Windows only. */
int64_t byn_uptime_now(void);
/* `Io.randomU64`: 8 bytes from the operating system's CSPRNG (the hash seed's source); panics if it cannot be read. */
uint64_t byn_io_random_u64(void);

/* ── StrBuf ──────────────────────────────────────────────────────────────── */

/* `StrBuf(buf)` is a strict writer over caller-provided bytes; `StrBuf()` grows from `alloc`. */
/* `finish()`, `view`: the text, borrowed from the block, which no writer then frees or moves. The mark is in the block,
 * not in the writer: a view taken through a by-value parameter, a loop item or any other alias of the StrBuf counts too. */
static inline byn_str byn_strbuf_str(byn_writer w) {
    if (w.mode == BYN_WRITE_OWN && w.buf) __atomic_store_n(&w.buf[w.cap], (uint8_t)1, __ATOMIC_RELAXED);
    return (byn_str){w.buf, w.len};
}
/* `StrBuf(capacity: n)`: a block for n bytes up front. */
byn_writer byn_strbuf_sized(int64_t n, byn_alloc* alloc);
/* A growable StrBuf holding the same text in fresh storage from `to`. */
byn_writer byn_strbuf_copy(byn_writer w, byn_alloc* to);
/* Q1380: transfers an unviewed BYN_WRITE_OWN block to an owned `Text` with zero copy and resets `w`; if viewed,
 * borrowed, or on a different arena, copies into a fresh `Text` from `to`. */
byn_text byn_strbuf_to_text(byn_writer* w, byn_alloc* to);
static inline byn_writer byn_strbuf_grow(byn_alloc* alloc) {
    return (byn_writer){NULL, 0, 0, BYN_WRITE_GROW, NULL, 0, alloc};
}
/* The writer behind an interpolation: like byn_strbuf_grow, but growth resizes in place. */
static inline byn_writer byn_strbuf_temp(byn_alloc* alloc) {
    return (byn_writer){NULL, 0, 0, BYN_WRITE_TEMP, NULL, 0, alloc};
}
/* The text of a byn_strbuf_temp writer. No mark: the writer is never BYN_WRITE_OWN, and the extra branch and store of
 * byn_strbuf_str keep clang from inlining small functions that build text. */
static inline byn_str byn_strbuf_text(byn_writer w) { return (byn_str){w.buf, w.len}; }
/* Whether text was viewed from the block of a BYN_WRITE_OWN writer. */
static inline bool byn_strbuf_viewed(const byn_writer* w) {
    return w->buf && __atomic_load_n(&w->buf[w->cap], __ATOMIC_RELAXED) != 0;
}
/* The block a StrBuf owns alone and must free, or NULL (the ownership verifier's storage). The allocator is tested before
 * the block is read: an arena's block may be gone already (reset or freed), and the arena frees it anyway. */
static inline const void* byn_strbuf_block(const byn_writer* w) {
    return w->mode == BYN_WRITE_OWN && w->alloc == &byn_general && !byn_strbuf_viewed(w) ? w->buf : NULL;
}
/* Frees the block of a writer that owns it alone (BYN_WRITE_TEMP, or BYN_WRITE_OWN nothing viewed) through the allocator
 * it grew from and clears the writer. Any other writer is left as it is: its bytes are the caller's (StrBuf(buf), an
 * unspilled StrBuf.over(span)) or belong to text viewed from it (Q745). */
static inline void byn_strbuf_release(byn_writer* w) {
    if (w->mode != BYN_WRITE_TEMP && !byn_strbuf_block(w)) return;
#ifdef BYN_DEBUG
    byn_own_release(w->buf);
#endif
    if (w->buf) byn_release(w->alloc, w->buf);
    w->buf = NULL;
    w->cap = w->len = 0;
}
/* Names the 0.5.7 emitter wrote, for a bootstrap seed made by it. */
static inline void byn_strbuf_own(byn_writer* w) { (void)w; }
static inline byn_str byn_strbuf_view(byn_writer* w) { return byn_strbuf_str(*w); }
/* Q1400: frees a fresh string block owned by the caller (e.g. returned by a fresh-text function) through the current
 * allocator (`byn_release` frees only `General` blocks; under an arena it does nothing) and clears the string. */
static inline void byn_str_release(byn_str* s) {
#ifdef BYN_DEBUG
    if (s->ptr) byn_own_release((void*)s->ptr);
#endif
    if (s->ptr) byn_release(byn_context, (void*)s->ptr);
    *s = (byn_str){NULL, 0};
}
/* Frees a `Text` through the allocator recorded in it, whatever byn_context is then (an arena's block stays until its
 * reset), and clears it, so a second release does nothing. */
static inline void byn_text_release(byn_text* t) {
#ifdef BYN_DEBUG
    byn_own_release(t->ptr);
#endif
    if (t->ptr) byn_release(t->alloc, (void*)t->ptr);
    *t = (byn_text){0};
}

/* ── Chars ───────────────────────────────────────────────────────────────── */

static inline uint32_t byn_to_char(int64_t v, const char* file, int line) {
    if (BYN_UNLIKELY(v < 0 || v > 0x10FFFF || (v >= 0xD800 && v <= 0xDFFF)))
        bayan_trap_scalar(file, line);
    return (uint32_t)v;
}

static inline uint32_t byn_to_char_u(uint64_t v, const char* file, int line) {
    return byn_to_char(v > 0x10FFFF ? -1 : (int64_t)v, file, line);
}

/* ── Checked arithmetic ──────────────────────────────────────────────────── */

#define BYN_INT_TYPES(X) \
    X(i8, int8_t, 1) X(i16, int16_t, 1) X(i32, int32_t, 1) X(i64, int64_t, 1) \
    X(u8, uint8_t, 0) X(u16, uint16_t, 0) X(u32, uint32_t, 0) X(u64, uint64_t, 0)

#define BYN_BITS(T) ((int)(sizeof(T) * 8))
#define BYN_MIN(T, S) ((S) ? (T)((uint64_t)1 << (BYN_BITS(T) - 1)) : (T)0)
#define BYN_MAX(T, S) ((S) ? (T)(((uint64_t)1 << (BYN_BITS(T) - 1)) - 1) : (T)~(T)0)

#define BYN_DEF_TRAPPING(N, T, S) \
    static inline T byn_add_##N(T a, T b, const char* f, int l) { \
        T r; if (BYN_UNLIKELY(__builtin_add_overflow(a, b, &r))) bayan_trap_overflow(f, l); return r; } \
    static inline T byn_sub_##N(T a, T b, const char* f, int l) { \
        T r; if (BYN_UNLIKELY(__builtin_sub_overflow(a, b, &r))) bayan_trap_overflow(f, l); return r; } \
    static inline T byn_mul_##N(T a, T b, const char* f, int l) { \
        T r; if (BYN_UNLIKELY(__builtin_mul_overflow(a, b, &r))) bayan_trap_overflow(f, l); return r; } \
    static inline T byn_neg_##N(T a, const char* f, int l) { \
        T r; if (BYN_UNLIKELY(__builtin_sub_overflow((T)0, a, &r))) bayan_trap_overflow(f, l); return r; } \
    static inline T byn_inc_##N(T a, const char* f, int l) { return byn_add_##N(a, (T)1, f, l); } \
    static inline T byn_dec_##N(T a, const char* f, int l) { return byn_sub_##N(a, (T)1, f, l); } \
    static inline T byn_cast_##N##_i(int64_t v, const char* f, int l) { \
        T r = (T)v; if (BYN_UNLIKELY((int64_t)r != v || (r < (T)1) != (v < 1))) bayan_trap_range(f, l); return r; } \
    static inline T byn_cast_##N##_u(uint64_t v, const char* f, int l) { \
        T r = (T)v; if (BYN_UNLIKELY((uint64_t)r != v || r < (T)0)) bayan_trap_range(f, l); return r; }

#define BYN_DEF_ARITH(N, T, S) \
    BYN_DEF_TRAPPING(N, T, S) \
    static inline T byn_div_##N(T a, T b, const char* f, int l) { \
        if (BYN_UNLIKELY(b == 0)) bayan_trap_divide(f, l); \
        if ((S) && BYN_UNLIKELY(a == BYN_MIN(T, S) && b == (T)-1)) return byn_neg_##N(a, f, l); \
        return (T)(a / b); } \
    static inline T byn_rem_##N(T a, T b, const char* f, int l) { \
        if (BYN_UNLIKELY(b == 0)) bayan_trap_divide(f, l); \
        if ((S) && b == (T)-1) return 0; \
        return (T)(a % b); } \
    static inline T byn_addw_##N(T a, T b) { return (T)((uint64_t)a + (uint64_t)b); } \
    static inline T byn_subw_##N(T a, T b) { return (T)((uint64_t)a - (uint64_t)b); } \
    static inline T byn_mulw_##N(T a, T b) { return (T)((uint64_t)a * (uint64_t)b); } \
    static inline T byn_adds_##N(T a, T b) { \
        T r; if (!__builtin_add_overflow(a, b, &r)) return r; return (S) && b < (T)1 ? BYN_MIN(T, S) : BYN_MAX(T, S); } \
    static inline T byn_subs_##N(T a, T b) { \
        T r; if (!__builtin_sub_overflow(a, b, &r)) return r; return (S) ? (b < (T)1 ? BYN_MAX(T, S) : BYN_MIN(T, S)) : (T)0; } \
    static inline T byn_muls_##N(T a, T b) { \
        T r; if (!__builtin_mul_overflow(a, b, &r)) return r; return (S) && ((a < (T)1) != (b < (T)1)) ? BYN_MIN(T, S) : BYN_MAX(T, S); } \
    static inline T byn_shl_##N(T a, int64_t b) { return (T)((uint64_t)a << (b & (BYN_BITS(T) - 1))); } \
    static inline T byn_shr_##N(T a, int64_t b) { return (T)(a >> (b & (BYN_BITS(T) - 1))); } \
    static inline T byn_f2i_##N(double v) { \
        if (v != v) return 0; \
        if (v <= (double)BYN_MIN(T, S)) return BYN_MIN(T, S); \
        if (v >= (double)BYN_MAX(T, S)) return BYN_MAX(T, S); \
        return (T)v; } \
    static inline T byn_sat_##N##_i(int64_t v) { \
        if (S) { \
            if (v < (int64_t)BYN_MIN(T, S)) return BYN_MIN(T, S); \
            if (v > (int64_t)BYN_MAX(T, S)) return BYN_MAX(T, S); \
            return (T)v; \
        } \
        if (v <= 0) return (T)0; \
        if ((uint64_t)v > (uint64_t)BYN_MAX(T, S)) return BYN_MAX(T, S); \
        return (T)v; } \
    static inline T byn_sat_##N##_u(uint64_t v) { \
        if (v > (uint64_t)BYN_MAX(T, S)) return BYN_MAX(T, S); \
        return (T)v; } \
    static inline T byn_f2ic_##N(double v, const char* f, int l) { \
        if (BYN_UNLIKELY(!(v - (double)BYN_MIN(T, S) > -1.0 && v < (double)BYN_MAX(T, S) + 1.0))) bayan_trap_range(f, l); \
        return (T)v; }

BYN_INT_TYPES(BYN_DEF_ARITH)

/* Spec §18: a conversion into a C integer type (`c_long(n)`) checks the range the C type has on this target; C types
   take no arithmetic (BYN8405), so only the casts. `char`'s signedness is the target's. */
#define BYN_DEF_CCAST(N, T, S) \
    static inline T byn_cast_##N##_i(int64_t v, const char* f, int l) { \
        T r = (T)v; if (BYN_UNLIKELY((int64_t)r != v || (r < (T)1) != (v < 1))) bayan_trap_range(f, l); return r; } \
    static inline T byn_cast_##N##_u(uint64_t v, const char* f, int l) { \
        T r = (T)v; if (BYN_UNLIKELY((uint64_t)r != v || r < (T)0)) bayan_trap_range(f, l); return r; } \
    static inline T byn_f2i_##N(double v) { \
        if (v != v) return 0; \
        if (v <= (double)BYN_MIN(T, S)) return BYN_MIN(T, S); \
        if (v >= (double)BYN_MAX(T, S)) return BYN_MAX(T, S); \
        return (T)v; } \
    static inline T byn_sat_##N##_i(int64_t v) { \
        if (S) { \
            if (v < (int64_t)BYN_MIN(T, S)) return BYN_MIN(T, S); \
            if (v > (int64_t)BYN_MAX(T, S)) return BYN_MAX(T, S); \
            return (T)v; \
        } \
        if (v <= 0) return (T)0; \
        if ((uint64_t)v > (uint64_t)BYN_MAX(T, S)) return BYN_MAX(T, S); \
        return (T)v; } \
    static inline T byn_sat_##N##_u(uint64_t v) { \
        if (v > (uint64_t)BYN_MAX(T, S)) return BYN_MAX(T, S); \
        return (T)v; } \
    static inline T byn_f2ic_##N(double v, const char* f, int l) { \
        if (BYN_UNLIKELY(!(v - (double)BYN_MIN(T, S) > -1.0 && v < (double)BYN_MAX(T, S) + 1.0))) bayan_trap_range(f, l); \
        return (T)v; }

#define BYN_C_INT_TYPES(X) \
    X(c_char, char, ((char)-1 < 0)) X(c_schar, signed char, 1) X(c_uchar, unsigned char, 0) \
    X(c_short, short, 1) X(c_ushort, unsigned short, 0) X(c_int, int, 1) X(c_uint, unsigned int, 0) \
    X(c_long, long, 1) X(c_ulong, unsigned long, 0) X(c_longlong, long long, 1) X(c_ulonglong, unsigned long long, 0) \
    X(c_size, size_t, 0)

BYN_C_INT_TYPES(BYN_DEF_CCAST)

/* `Env.get`: .NET `Environment.GetEnvironmentVariable`, the value copied into `*out` as .NET decodes it: each lone invalid byte, and each well-formed sequence cut short, as one U+FFFD.
   False, where .NET returns null, when the variable is not set. */
bool byn_env_get(byn_str name, byn_str* out, byn_alloc* to);

/* `Fs.fileExists`: .NET `File.Exists`; false for a directory, a missing entry, an empty path, a path with a NUL, and a path ending in a separator. */
bool byn_fs_file_exists(byn_str path);

/* `Io.remove`: as .NET `File.Delete`: a missing file is not an error, a directory is `permissionDenied`; a missing directory is `notFound`.
   On a read-only file system (POSIX EROFS) a path that does not exist is not an error, its parent missing or not. */
uint32_t byn_io_remove(byn_str path);

/* `Io.createDirectory`: as .NET `Directory.CreateDirectory`: missing parents are made, an existing directory is not an error, an existing file (or a file as a parent) is. */
uint32_t byn_io_create_directory(byn_str path);

/* `Io.removeDirectory`: as .NET `Directory.Delete(path)`: an empty directory only; a missing path, a file and a non-empty directory fail. */
uint32_t byn_io_remove_directory(byn_str path);

/* `Instant`: nanoseconds since the Unix epoch, UTC. */
typedef struct byn_time { int64_t nanos; } byn_time;

/* `Instant.now`: the wall clock. */
byn_time byn_time_now(void);

/* `Fs.rename`: POSIX `rename`, Windows `MoveFileExW` replacing an existing file. Across devices it fails `crossDevice`; nothing is copied.
 * Onto a non-empty directory it fails `alreadyExists`. */
uint32_t byn_fs_rename(byn_str path, byn_str dest);
/* `Fs.rename(path, to:, replacing:)`: with `replacing` false the rename itself refuses an existing `dest` of any kind, in one
 * step (macOS renameatx_np RENAME_EXCL, Linux renameat2 RENAME_NOREPLACE, Windows MoveFileExW without
 * MOVEFILE_REPLACE_EXISTING): `alreadyExists`, nothing moved. A rename onto the same file succeeds everywhere (Q1423).
 * A system or file system without that step is `unsupported`; there is no check followed by a rename. */
uint32_t byn_fs_rename_to(byn_str path, byn_str dest, bool replacing);
/* `Fs.swap(path, with: other)`: atomically exchanges the entries at `path` and `other` in one step (macOS
 * renameatx_np RENAME_SWAP, Linux renameat2 RENAME_EXCHANGE). Both must exist on the same device; a system or file
 * system without that step is `unsupported`. */
uint32_t byn_fs_swap(byn_str path, byn_str other);
/* `Fs.caseRule(of: dir)`: whether names in `dir` compare case-sensitively (`CaseRule`'s ordinal). */
typedef int32_t byn_builtin_CaseRule;
enum { BYN_CASE_SENSITIVE = 0, BYN_CASE_INSENSITIVE = 1, BYN_CASE_UNKNOWN = 2 };
uint32_t byn_fs_case_rule(byn_str dir, int32_t* out);
/* `Fs.clone`: a new file `dest` sharing the blocks of the file `path` until one of them is written, with its bytes, mode,
 * times and extended attributes (macOS fclonefileat, on APFS). A taken `dest` is `alreadyExists`, a directory `isDirectory`,
 * another volume `crossDevice`; a file system that cannot, and any other system, is `unsupported`. It never copies the bytes. */
uint32_t byn_fs_clone(byn_str path, byn_str dest);
/* `Fs.syncDirectory`: flushes a directory's names to the device (fsync, as `File.sync()` does for a file). Windows has no such
 * call: the path is checked and nothing is flushed. A path that is not a directory is `notADirectory`; a file system that cannot
 * do it, `unsupported`. */
uint32_t byn_fs_sync_directory(byn_str path);

/* `Fs.copy`: a file's bytes and permission bits, not its times; an existing `dest` is replaced, a directory source fails `isDirectory`, and `dest` that is the source (by file identity) fails `invalidInput`. */
uint32_t byn_fs_copy(byn_str path, byn_str dest);

/* `Fs.modified`: the last write time, saturated at the int64 nanosecond range. `out` may be NULL. */
uint32_t byn_fs_modified(byn_str path, byn_time* out);

/* `Fs.fileSize`: the size in bytes, without reading the file (`stat`, `GetFileAttributesExW`). `out` may be NULL. */
uint32_t byn_fs_size(byn_str path, int64_t* out);

/* `Fs.setModified`: sets the last write time (and leaves the access time). */
uint32_t byn_fs_set_modified(byn_str path, byn_time t);

/* `Fs.realPath`: the absolute path with every link resolved, copied into `*out` from `alloc`; a missing path is `notFound`. `out` may be NULL. */
uint32_t byn_fs_real_path(byn_str path, byn_str* out, byn_alloc* alloc);

/* `Fs.entries` (docs/design/2026-12-17-std-dir-entries.md): one folder entry. `kind` is the `EntryKind` ordinal (`byn_builtin_EntryKind`). The
 * entry itself is read, not a link's target (`lstat`; Windows `FindFirstFileW`, where a symbolic link or a junction is a
 * link). `size` is the byte count of a file and 0 for any other kind; `modified` is the last write in nanoseconds since
 * the Unix epoch; `hidden` is a leading `.` on POSIX (on macOS also the UF_HIDDEN flag) and FILE_ATTRIBUTE_HIDDEN on Windows. */
typedef int32_t byn_builtin_EntryKind;
enum { BYN_FS_ENTRY_FILE = 0, BYN_FS_ENTRY_DIRECTORY = 1, BYN_FS_ENTRY_SYMLINK = 2, BYN_FS_ENTRY_OTHER = 3 };
typedef struct byn_fs_entry {
    byn_str name;
    byn_builtin_EntryKind kind;
    int64_t size;
    int64_t modified;
    bool hidden;
} byn_fs_entry;

/* `Fs.entries`: the entries of a directory without `.` and `..`, sorted by name in byte order, the array and each name
 * allocated from `alloc`. Fails as `Io.listDir` does; an entry removed between the listing and its `lstat` is left out. */
uint32_t byn_fs_entries(byn_str path, byn_fs_entry** ptr, int64_t* len, byn_alloc* alloc);

/* `Fs.readLink`: the text in the link `path`, not resolved, copied into `*out` from `alloc` (a Windows junction's too, without the
 * NT prefix). A path that is not a link is `invalidInput`. `out` may be NULL. */
uint32_t byn_fs_read_link(byn_str path, byn_str* out, byn_alloc* alloc);
/* `Fs.symlink(path, to: target)`: makes the link `path` holding `target`, which need not exist. A taken `path` is
 * `alreadyExists`. On Windows `/` in the target becomes `\`, and the link is a folder link when the target is a folder now. */
uint32_t byn_fs_symlink(byn_str path, byn_str target);
/* `Fs.info`: what `path` is (`FileKind`'s ordinal), or with `follow` what the link there leads to. Times are nanoseconds since the
 * Unix epoch; `size` is 0 for anything but a file; `mode` is the permission bits (07777), absent on Windows; `created` is
 * absent on Linux, whose stat does not give it; `changed` is absent where a Windows file system keeps none. */
typedef int32_t byn_builtin_FileKind;
enum {
    BYN_FS_FILE = 0, BYN_FS_DIRECTORY = 1, BYN_FS_SYMLINK = 2, BYN_FS_FIFO = 3, BYN_FS_SOCKET = 4, BYN_FS_CHARACTER_DEVICE = 5,
    BYN_FS_BLOCK_DEVICE = 6, BYN_FS_OTHER = 7
};
typedef struct byn_fs_info {
    byn_builtin_FileKind kind;
    int64_t size, modified, accessed, changed, created;
    uint64_t device, file;
    uint32_t mode;
    bool has_changed, has_created, has_mode;
} byn_fs_info;
uint32_t byn_fs_info_of(byn_str path, bool follow, byn_fs_info* out);

/* `Fs.extendedAttribute(path, name:)`: `*has` false when the file has none of that name, else its bytes from `alloc`.
 * `Fs.setExtendedAttribute`: makes or replaces one. `Fs.extendedAttributes`: the names, sorted in byte order, as
 * byn_io_list_dir gives a directory's. `Fs.removeExtendedAttribute`: one that is not there is `notFound`. All follow a link at
 * `path`, take a name as the system spells it (Linux: with its namespace, `user.`), and are `unsupported` on Windows and
 * where the file system keeps none. */
uint32_t byn_fs_xattr_get(byn_str path, byn_str name, bool* has, uint8_t** ptr, int64_t* len, byn_alloc* alloc);
uint32_t byn_fs_xattr_set(byn_str path, byn_str name, const uint8_t* ptr, int64_t len);
uint32_t byn_fs_xattr_list(byn_str path, byn_str** ptr, int64_t* len, byn_alloc* alloc);
uint32_t byn_fs_xattr_remove(byn_str path, byn_str name);

/* `File` (docs/design/2026-12-17-std-file-handle.md): an open file on the runtime heap, freed by byn_file_drop. It holds
 * the descriptor (Windows: the handle), whether it was created for writing, and the offset the next write goes to. Reads
 * name their offset (pread; ReadFile with an OVERLAPPED offset) and writes use the kept offset, so no call depends on a
 * cursor the OS shares. */
typedef struct byn_file byn_file;
/* `File.identity()`: size in bytes, last write time in nanoseconds since the Unix epoch (saturated at the int64 range,
 * past the years 1677 and 2262), and the file's identity on its device (POSIX st_dev and st_ino; Windows the volume
 * serial number and the 64-bit file index). */
typedef struct byn_file_identity {
    int64_t size;
    int64_t modified;
    uint64_t device;
    uint64_t file;
} byn_file_identity;
/* `Io.open(path)` (create false: read only, the file must exist) and `Io.create(path)` (create true: read and write,
 * made or emptied). Other processes may still read, write, rename and delete the file (Windows: FILE_SHARE_READ,
 * WRITE and DELETE); the descriptor is close-on-exec (POSIX O_CLOEXEC; Windows handles are not inherited). A path
 * holding NUL fails BYN_IO_INVALID_INPUT, a directory BYN_IO_IS_DIRECTORY. 0 with *out set, or an IoError code. */
uint32_t byn_file_open(byn_str path, bool create, byn_file** out);
/* `Io.create(path, replacing:)`: with `replacing` true as `Io.create(path)`; with it false the file is made only if nothing has
 * the name, a dangling link included (O_CREAT | O_EXCL, CREATE_NEW), and one that is there fails `alreadyExists`, untouched. */
uint32_t byn_file_create(byn_str path, bool replacing, byn_file** out);
/* `Io.append(path)` (Q1390): read and write, opened for appending (created if missing, existing bytes kept; POSIX
 * O_RDWR | O_CREAT | O_APPEND | O_CLOEXEC, Windows OPEN_ALWAYS with atomic end-of-file writes). */
uint32_t byn_file_append(byn_str path, byn_file** out);
/* `File.size()`: the size now (fstat, GetFileSizeEx). `out` may be NULL. */
uint32_t byn_file_size(byn_file* f, int64_t* out);
/* `File.read(at:, to:)`: up to len bytes from offset into ptr, looping over short reads until len bytes or the end of
 * the file; *got the count (0 at or past the end). offset must be at least 0 (the emitter traps otherwise; a negative
 * one fails BYN_IO_INVALID_INPUT and reads nothing). A read whose end would pass INT64_MAX stops there. */
uint32_t byn_file_read_at(byn_file* f, int64_t offset, uint8_t* ptr, int64_t len, int64_t* got);
/* `File.write(bytes)`: all len bytes at the kept offset, which then moves past them; looping over short writes. A file
 * from byn_file_open with create false fails BYN_IO_INVALID_INPUT and writes nothing, as does a write whose end would
 * pass INT64_MAX. */
uint32_t byn_file_write(byn_file* f, const uint8_t* ptr, int64_t len);
/* `File.sync()`: fsync, FlushFileBuffers. A file opened read only fails BYN_IO_INVALID_INPUT. */
uint32_t byn_file_sync(byn_file* f);
/* `File.identity()`: fstat, GetFileInformationByHandle. `out` may be NULL. */
uint32_t byn_file_identity_of(byn_file* f, byn_file_identity* out);
/* A `File`'s drop: closes the file and frees f; NULL does nothing. A close error is dropped (`sync()` reports one). */
void byn_file_drop(byn_file* f);

/* `MappedFile` (`Io.map`): a read-only memory mapping of a file on the runtime heap, freed by byn_mapped_file_drop.
 * An empty file maps nothing (`ptr == NULL, len == 0`). A path holding NUL fails BYN_IO_INVALID_INPUT, a directory
 * BYN_IO_IS_DIRECTORY. */
typedef struct byn_mapped_file byn_mapped_file;
uint32_t byn_io_map(byn_str path, byn_mapped_file** out);
byn_str byn_mapped_file_bytes(byn_mapped_file* m);
int64_t byn_mapped_file_size(byn_mapped_file* m);
void byn_mapped_file_drop(byn_mapped_file* m);

/* `Rt.Internal.executablePath`: the absolute path of the running executable, copied into `*out` from `alloc`. False, where the
   builtin gives null, when the OS cannot say or the path is not valid UTF-8. */
bool byn_rt_executable_path(byn_str* out, byn_alloc* alloc);

/* `Rt.Internal.cpuCount`: the online processors (all processor groups on Windows), never below 1. */
int64_t byn_rt_cpu_count(void);

/* The process ceiling (spec §9.9, plan 036). `byn_mem_bake`: the `memoryLimit` of the program's `package.byn` in bytes,
   called first thing in `main` when the manifest sets one. `Memory.setLimit`: the ceiling from now on, 0 for none; a
   negative `bytes` panics. `Memory.limit`: the ceiling now, 0 for none. */
void byn_mem_bake(int64_t bytes);
void byn_mem_set_limit(int64_t bytes);
int64_t byn_mem_get_limit(void);

/* `Rt.Internal.createExclusive`: creates `path` only if nothing is there (O_CREAT|O_EXCL; Windows CREATE_NEW). False when it
   exists or cannot be created. */
bool byn_rt_create_exclusive(byn_str path);

/* `Rt.Internal.lockFile` (`wait`) / `tryLockFile`: an exclusive `flock` on `path`, created if missing, held for the rest of
   the process (no unlock). BYN_LOCK_HELD when taken; BYN_LOCK_REFUSED when any other holder has it (only without `wait`),
   including an earlier `lockFile`/`tryLockFile` of the same path in this process: each call opens a new file description.
   With `wait`, a second `lockFile` of a path this process holds blocks forever, so callers take each lock once.
   BYN_LOCK_NOT_HOLDING on Windows, when the file cannot be opened or locked, or on Linux when the file system's `statfs`
   type is not one `byn_rt_flock_holds_on` knows (WSL drvfs, 9p: flock does not hold across processes there). */
#define BYN_LOCK_HELD 1
#define BYN_LOCK_REFUSED 0
#define BYN_LOCK_NOT_HOLDING (-1)
int byn_rt_lock_file(byn_str path, bool wait);

/* Whether `flock` holds across processes on a Linux file system of `statfs` type `f_type`: true only for a known local type. */
bool byn_rt_flock_holds_on(int64_t f_type);

/* ── Fibers (internal, spec 027 T25) ─────────────────────────────────────── */

/* A fiber: its own 1 MiB stack (main's: the thread's stack size, byn_fiber_main_stack), run by switching to it from the thread or another fiber of the same thread. On
 * x86-64 and AArch64 outside Windows and Fil-C the stack is mmap'd with one PROT_NONE guard page below it and the
 * switch is the runtime's own assembly; on Windows it is CreateFiberEx/SwitchToFiber; under Fil-C (or
 * BYN_FIBER_FORCE_THREAD) each fiber is an OS thread that runs only while it holds its carrier's baton
 * (BYN_FIBER_THREAD). Elsewhere (wasm32) creating one panics.
 * Each switch also saves the 027 T24 per-fiber items (the panic in flight, byn_panic_handlers, byn_context) into the
 * outgoing fiber, or the thread, and restores them from the incoming one; a new fiber starts with no panic and no
 * handlers, and with its creator's byn_context. */
typedef struct byn_fiber byn_fiber;
typedef void byn_fiber_fn(void* arg);
/* At most this many freed stacks are kept for reuse; byn_fiber_destroy unmaps the rest. */
#define BYN_FIBER_CACHE_MAX 16
/* A fiber that runs fn(arg) when first switched to; the calling fiber (or the thread) is its creator. When fn
 * returns the fiber is done and control goes back to the creator. */
byn_fiber* byn_fiber_create(byn_fiber_fn* fn, void* arg);
/* byn_fiber_create with a stack of `size` bytes; only 1 MiB stacks go to the cache. */
byn_fiber* byn_fiber_create_sized(byn_fiber_fn* fn, void* arg, size_t size);
/* The thread-stack size main's fiber gets: the RLIMIT_STACK soft limit (on Windows the image's stack reserve) when
 * finite and above 1 MiB, else 8 MiB. */
size_t byn_fiber_main_stack(void);
/* Suspends the running fiber (or the thread) and resumes `to`, which must not be done. */
void byn_fiber_switch(byn_fiber* to);
/* Suspends the running fiber and resumes its creator. */
void byn_fiber_return(void);
/* Whether fn has returned. */
bool byn_fiber_done(const byn_fiber* f);
/* Frees a fiber that is not running; its stack goes to the cache while the cache holds fewer than 16. */
void byn_fiber_destroy(byn_fiber* f);
/* Stacks in the cache, for tests. */
int byn_fiber_cache_count(void);
/* The first byte of the guard page below the fiber's stack, for tests; NULL on Windows. */
void* byn_fiber_guard(const byn_fiber* f);

/* ── Scheduler (internal, spec 027 T26) ──────────────────────────────────── */

/* One scheduler per thread: a FIFO ready queue of fibers and a timer heap of sleeping ones, run by byn_sched_run
 * from the thread (or a fiber) that calls it. Time is read only through the clock hook. */
/* Queues a new fiber that runs fn(arg); it runs once byn_sched_run reaches it. When fn returns the fiber finishes
 * and the scheduler destroys it. */
byn_fiber* byn_sched_spawn(byn_fiber_fn* fn, void* arg);
/* byn_sched_spawn with a byn_fiber_main_stack() stack, for the program's `main`. */
byn_fiber* byn_sched_spawn_main(byn_fiber_fn* fn, void* arg);
/* Puts the running fiber at the back of the ready queue and runs the next one. Returns 0, or BYN_STATUS_CANCELED
 * when a cancel is pending (then without parking). Panics outside a scheduled fiber. */
uint32_t byn_sched_yield(void);
/* Parks the running fiber until the clock reads at least now + nanos; equal wake times wake in the order their
 * sleeps began. Returns 0, or BYN_STATUS_CANCELED when a cancel is pending, which also wakes a sleeping fiber at once.
 * Panics outside a scheduled fiber. */
uint32_t byn_sched_sleep(int64_t nanos);
/* Runs fibers until none is runnable or sleeping. While none is runnable it waits for the earliest wake. */
void byn_sched_run(void);
/* The `Io` implementations (spec 027 §13.1): `Io.Evented(workers: 1)`, `Io.Blocking`, `Io.Simulated`. */
#define BYN_IO_EVENTED 0
#define BYN_IO_BLOCKING 1
#define BYN_IO_SIMULATED 2
/* Io.Hosted(by: host) (spec §18.1 rules 23, 24): fibers run only inside byn_io_turn(). */
#define BYN_IO_HOSTED 3
/* byn_sched_run as `Io` kind:
 * - BYN_IO_EVENTED is byn_sched_run.
 * - BYN_IO_BLOCKING (R12): byn_scope_spawn runs the child inline to its end before the parent continues;
 *   byn_sched_yield does nothing; a wait on another fiber (a channel, `join`, the `limit:` cap, a scope's end, another
 *   stdin reader) panics at once with the deadlock text below; a sleep or an OS wait blocks the thread, bounded by the
 *   armed deadlines, which fire and cancel as under Io.Evented.
 * - BYN_IO_SIMULATED (R12b): the clock hook is a virtual clock starting at 0, which a wait moves to the earliest wake
 *   at once (byn_uptime_now reads it too), and the event loop is not polled while fibers are ready. When no fiber is
 *   runnable and no timer is pending while a fiber is still parked, it panics with the deadlock text, naming the oldest
 *   fiber parked on a channel or stdin's turn, else the oldest parked.
 * The deadlock text names the fiber, its location in parentheses and the operation, for example
 * `fiber `main` (main.byn:1) waits on `receive`, which no running fiber can complete`, with the name and location of
 * byn_sched_site; the operation is `receive`, `send`, `join`, `limit:`, `scope` or `Io.stdin`. */
void byn_sched_run_io(int kind);
/* Whether the running scheduler is Io.Simulated. */
bool byn_sched_simulated(void);
/* Names f and its source location for the deadlock panic (spec 027 D7); the strings must outlive f. */
void byn_sched_site(byn_fiber* f, const char* name, const char* file, int line);
/* `provide io: X { … }` (R12b): byn_io_provide_enter makes a new scheduler of kind X current on this thread; the running
 * fiber (or the thread) becomes its fiber and runs the block, and the scheduler's loop runs on a fiber of its own
 * whenever the block's fibers park. The outer scheduler's fibers, timers and clock wait meanwhile: a fiber of it woken
 * during the block is made ready on its own queue. byn_io_provide_exit, on every exit of the block, after every fiber
 * the block started has ended, frees that scheduler and makes the outer one current again. On Windows the thread is
 * converted to a fiber only when IsThreadAFiber() is false, and back at the exit only if it was converted. The frame
 * lives in the caller's frame from enter to exit. */
typedef struct byn_io_frame {
    struct byn_sched_state* outer;
    struct byn_sched_state* state;
    byn_fiber* entering;
    struct byn_sched_state* entering_sched;
    bool converted;
} byn_io_frame;
void byn_io_provide_enter(byn_io_frame* fr, int kind);
void byn_io_provide_exit(byn_io_frame* fr);
/* `Io.Hosted(by: host)` (spec §18.1 rules 23, 24): the next byn_io_provide_enter of BYN_IO_HOSTED takes host, a box the
 * runtime owns from here: wake(host) may run on any thread (the runtime's helper thread, which does the OS wait on the
 * block's descriptors, timers and byn_sched_wake, and calls it when one is ready); drop(host) runs at the block's exit,
 * after the helper thread stopped. POSIX only: on Windows the enter panics (Q1403). */
void byn_io_hosted_prepare(void* host, void (*wake)(void*), void (*drop)(void*));
/* `Io.turn()`: never blocks. Takes the ready descriptors and the due timers, runs the ready fibers of the current
 * Io.Hosted scheduler up to a budget of BYN_IO_TURN_BUDGET resumes, calls the host's wake when any remain ready, and
 * re-arms the helper thread's wait. Panics outside an Io.Hosted block and from a fiber the turn runs. */
#define BYN_IO_TURN_BUDGET 64
void byn_io_turn(void);
/* The clock hook: now() reads the time in nanoseconds and wait(until) returns once now() may have reached until
 * (until is INT64_MAX when no fiber sleeps, so only a parked descriptor or child can end the wait). NULL restores the
 * default, byn_io_monotonic_nanos and the OS wait: the poll loop on POSIX, the completion port on Windows. */
void byn_sched_set_clock(int64_t (*now)(void), void (*wait)(int64_t until));

/* ── Workers (internal, spec 027 phase 2, plan P1, P2) ─────────────────── */

/* A worker is one OS thread running the scheduler over its own ready queue, timers and event loop (R15). A fiber is
 * placed on one worker at spawn, its home, and never moves (L065): only its home makes it ready. Another thread wakes it
 * by a message in the home's inbox naming the fiber by id, never by pointer, so a message for a fiber that has ended
 * finds nothing and is dropped. Workers belong to the innermost worker set (`Io.Evented(workers:, compute:)`): the
 * thread that starts the set is its I/O worker 0, and every other I/O and compute worker starts lazily, the first time
 * a fiber is placed on it. POSIX only for now: on Windows a worker other than 0 panics when it would start. */
typedef struct byn_worker byn_worker;
/* Starts a worker set on this thread with `io` I/O workers (this thread is worker 0) and `compute` compute workers;
 * `blocking` is recorded for phase 3. No thread starts here. Sets nest: the innermost is the current one. */
void byn_worker_start(int64_t io, int64_t compute, int64_t blocking);
/* Stops the innermost set: each started worker other than this thread gets a stop message and is joined, and its
 * inbox and stack cache are freed; then the outer set is current again. Every fiber placed on those workers must have
 * ended (each scope waits for its children). The abort path never calls it. */
void byn_worker_stop(void);
/* This thread's worker, NULL when no set was started on it (phase 1). */
byn_worker* byn_worker_current(void);
/* The innermost set's I/O worker k (0 is the thread that started it) or compute worker k; NULL when out of range. */
byn_worker* byn_worker_io(int64_t k);
byn_worker* byn_worker_compute(int64_t k);
/* P2: the innermost set's least-loaded I/O (compute false) or compute worker: the fewest resident fibers (running,
 * ready or parked, plus those placed and not yet created), ties to the lowest index. The counts are read without a
 * lock, a hint. */
byn_worker* byn_worker_place(bool compute);
/* A worker's index in its pool, whether it is a compute worker, whether its thread runs, and its resident count. */
int64_t byn_worker_index(const byn_worker* w);
bool byn_worker_is_compute(const byn_worker* w);
bool byn_worker_started(const byn_worker* w);
int64_t byn_worker_resident(const byn_worker* w);
/* Messages w's inbox delivered to a fiber, and dropped (its fiber had ended, or was not parked for it); for tests. */
int64_t byn_worker_delivered(const byn_worker* w);
int64_t byn_worker_dropped(const byn_worker* w);
/* Worker threads alive in the process (started and not yet joined), for tests. */
int64_t byn_worker_threads(void);
/* Called on a worker thread just before it ends, with its index, its pool, and the stacks in its cache before and after
 * it freed them (0); for tests. NULL for none. */
extern void (*byn_worker_exit_hook)(int64_t index, bool compute, int cached_before, int cached_after);
/* Places a new fiber running fn(arg) on w, starting w's thread if it has not started; w creates the fiber when it
 * drains its inbox. Returns the fiber's id. Callable from any thread. */
uint64_t byn_worker_spawn(byn_worker* w, byn_fiber_fn* fn, void* arg);
/* A fiber's id, unique in the process and never 0, and the running fiber's (0 outside a scheduled fiber). */
uint64_t byn_fiber_id(const byn_fiber* f);
uint64_t byn_fiber_current_id(void);
/* Posts a wake for fiber `fiber_id` to w's inbox, from any thread: when w drains it, a fiber of that id parked in
 * byn_sched_await_post is made ready, once; for an id that ended, or a fiber not parked there, it is dropped. */
void byn_sched_post(byn_worker* w, uint64_t fiber_id);
/* Parks the running fiber until a byn_sched_post names it. Returns 0, or BYN_STATUS_CANCELED. */
uint32_t byn_sched_await_post(void);

/* ── Event loop (internal, POSIX poll T27, Windows completion port T28) ──── */

/* POSIX: the scheduler's OS wait is one poll(2) over the parked descriptors and a wake pipe, its timeout the earliest
 * sleeper's (none when no fiber sleeps, 0 while fibers are ready). A SIGCHLD handler (SA_RESTART | SA_NOCLDSTOP),
 * installed by the first byn_sched_child_register, writes one byte to the wake pipe; each poll then calls
 * waitpid(pid, WNOHANG) for the registered pids only, so a child it was not given (Io.run's) is never reaped here.
 * Descriptors are only polled: no flag of theirs, fds 0-2 included, is changed.
 * Windows: the wait is GetQueuedCompletionStatus on one completion port per process, created on first use, with the
 * same timeouts. A descriptor wait is a zero-byte overlapped ReadFile on the descriptor's handle, which must be a pipe
 * opened with FILE_FLAG_OVERLAPPED (others return BYN_WAIT_ERR at once); a child wait registers
 * RegisterWaitForSingleObject on the child, whose callback posts a packet naming it. */
#define BYN_WAIT_READ 1
#define BYN_WAIT_WRITE 2
#define BYN_WAIT_HUP 4
#define BYN_WAIT_ERR 8
/* Parks the running fiber until fd is ready for `events` (BYN_WAIT_READ, BYN_WAIT_WRITE or both), hung up or in
 * error (an invalid fd is an error), and stores the BYN_WAIT_* bits that hold in *ready. Returns 0, or
 * BYN_STATUS_CANCELED (*ready 0) when a cancel is pending. Panics outside a scheduled fiber. */
uint32_t byn_sched_wait_fd(int fd, int events, int* ready);
/* Puts a started child on the live list, which the loop reaps; the first call creates the wake pipe and installs
 * the SIGCHLD handler. */
void byn_sched_child_register(int pid);
/* Parks the running fiber until the registered child pid exits, takes it off the live list, stores its raw waitpid
 * status in *status (-1 if it stopped being this process's child) and returns 0. On Windows the status is the exit
 * code (-1 if GetExitCodeProcess fails). When a cancel is pending it returns BYN_STATUS_CANCELED and leaves the child
 * registered for a later wait. Panics outside a scheduled fiber, for a pid not registered, or when another fiber
 * waits for it. */
uint32_t byn_sched_wait_child(int pid, int* status);
#ifdef _WIN32
/* Posts a wake packet, from any thread: the loop's wait returns and the scheduler rereads the clock. A wake with no
 * wait in progress is dequeued by the next one. */
void byn_sched_wake(void);
/* Dequeues and acts on whatever packets the port holds, without waiting; returns how many. For tests. */
int byn_sched_port_drain(void);
#endif

/* ── Streamed children (spec 027 T110, T111, R10, D4) ────────────────────── */

/* `Io.start`'s child on the runtime heap, freed by byn_child_wait or byn_child_drop: its pid, its process group (POSIX)
 * or Job object (Windows), and the parent ends of the pipes not yet taken. A started child is on the process's
 * live-children list until then, which byn_kill_all_children walks. Started in a scheduled fiber (Io.Evented) its
 * waits park the fiber and the event loop reaps it; elsewhere (Io.Blocking) they block the thread. */
typedef struct byn_child byn_child;
/* A pipe split off a child by byn_child_take (`ChildStdin`, `ChildReader`), on the runtime heap, freed by
 * byn_child_pipe_drop; it holds the descriptor and a reader's read-ahead, and points nowhere into its child. */
typedef struct byn_child_pipe byn_child_pipe;
#define BYN_CHILD_STDIN 0
#define BYN_CHILD_STDOUT 1
#define BYN_CHILD_STDERR 2
/* std.process's `ChildStream` (stdout 0, stderr 1), the stream a `Child.read(to:)` chunk came from (027 T121). */
typedef int32_t byn_builtin_ChildStream;
/* `Io.start(program, args:, directory:, env:)`: byn_io_run_with's refusals and lookup (no shell, `.bat`/`.cmd`
 * refused on Windows, PATH and cwd as Io.run finds them; the emitter rejects `Untrusted<T>` arguments, BYN8103). The
 * child leads a new process group (POSIX; a Job object on Windows), starts with every signal at SIG_DFL (SIGCHLD
 * included) and an empty signal mask on both the posix_spawn and the fork (`directory:`) path, and gets three pipes
 * whose parent ends are close-on-exec and non-blocking. Returns 0 with *out set, an IoError code, or
 * BYN_STATUS_CANCELED (nothing started) when the running fiber has a pending cancel. Under Io.Simulated it fails
 * BYN_IO_UNSUPPORTED at once and starts nothing (027 plan Decision 7, T120). */
uint32_t byn_child_start(byn_str program, const byn_str* args, int64_t nargs, const byn_str* directory,
                         const byn_str* env_keys, const byn_str* env_vals, const bool* env_unset, int64_t nenv,
                         byn_child** out);
/* `takeStdin()`/`takeStdout()`/`takeStderr()` (which: BYN_CHILD_*): moves the pipe's descriptor (Windows: handle) into
 * a new byn_child_pipe; NULL when it was taken before. */
byn_child_pipe* byn_child_take(byn_child* c, int which);
/* `child.read(max:)`, spec 023 R14's combined next-chunk read: at most min(max, 64 KiB) bytes from whichever untaken
 * stream has some (alternating when both have), into alloc; *from is the ChildStream (stdout 0, stderr 1). With both
 * streams ended or taken: 0 with *got false (the null). Returns 0, BYN_IO_OTHER on a read error, or BYN_STATUS_CANCELED.
 * max below 1 panics. Windows: BYN_IO_UNSUPPORTED until T123. */
uint32_t byn_child_read(byn_child* c, int64_t max, int32_t* from, uint8_t** ptr, int64_t* len, bool* got, byn_alloc* alloc);
/* `child.wait()`: closes an untaken stdin, waits for the exit and frees c. 0 with the exit code in *code;
 * BYN_IO_SIGNALED with the signal in *detail (`IoError.signaled` with two empty strings); BYN_IO_OTHER when the status
 * cannot be read. A cancel while it waits drops the child (byn_child_drop) and returns BYN_STATUS_CANCELED. */
uint32_t byn_child_wait(byn_child* c, int32_t* code, int64_t* detail);
/* A Child's drop: SIGKILL to its process group and to itself unless the event loop already reaped it
 * (TerminateJobObject on Windows), then a wait of at most 1 s for its exit, shielded from cancel (other fibers run
 * meanwhile); past that one stderr line names the pid, and the event loop reaps the child later (under Io.Blocking it
 * stays unreaped). Frees c; NULL does nothing. */
void byn_child_drop(byn_child* c);
/* `ChildReader.read(max:)`: the read-ahead first, else one read of at most min(max, 64 KiB) bytes; 0 with *got false at
 * the end. Returns 0, BYN_IO_OTHER or BYN_STATUS_CANCELED. Windows: BYN_IO_UNSUPPORTED until T123. */
uint32_t byn_child_pipe_read(byn_child_pipe* p, int64_t max, uint8_t** ptr, int64_t* len, bool* got, byn_alloc* alloc);
/* Spec 027 T162, shape (c): the chunk reads into a caller buffer, with no allocation per chunk. `ChildReader.read(to:)`:
 * the read-ahead first, else one read of at most len bytes into ptr; *got 0 at the end (the null). `Child.read(to:)`:
 * the combined read of byn_child_read into ptr, *from the ChildStream. len below 1 traps. Returns 0, BYN_IO_OTHER or
 * BYN_STATUS_CANCELED; byn_child_read and byn_child_pipe_read are these into a stack buffer, then copied. Windows:
 * BYN_IO_UNSUPPORTED until T123. */
uint32_t byn_child_read_into(byn_child* c, uint8_t* ptr, int64_t len, int32_t* from, int64_t* got);
uint32_t byn_child_pipe_read_into(byn_child_pipe* p, uint8_t* ptr, int64_t len, int64_t* got);
/* `ChildReader.readLine(max:)`: the next line without its "\n" or "\r\n" (a last line without one at the end), at most
 * max bytes, into alloc; 0 with *got false at the end. Never buffers more than max + 2 bytes. A longer line fails
 * too_long_code (the program's IoError.lineTooLong) after consuming max bytes, so the next read goes on inside it; a
 * line that is not UTF-8 is consumed and fails BYN_IO_INVALID_UTF8. Also BYN_IO_OTHER or BYN_STATUS_CANCELED.
 * Windows: BYN_IO_UNSUPPORTED until T123. */
uint32_t byn_child_pipe_read_line(byn_child_pipe* p, int64_t max, byn_str* out, bool* got, uint32_t too_long_code, byn_alloc* alloc);
/* `ChildStdin.write(bytes)`: writes all n bytes, parking on back-pressure. SIGPIPE is ignored around each write(2), so
 * the parent never gets it; once the child closed its stdin the write fails closed_code (the program's
 * IoError.closed). Also BYN_IO_OTHER or BYN_STATUS_CANCELED (some bytes may have been written). Windows:
 * BYN_IO_UNSUPPORTED until T123. */
uint32_t byn_child_pipe_write(byn_child_pipe* p, const uint8_t* ptr, int64_t n, uint32_t closed_code);
/* A taken pipe's drop, and `ChildStdin.close()`: closes it (EOF for the child's stdin) and frees p; NULL does nothing. */
void byn_child_pipe_drop(byn_child_pipe* p);
/* The abort path (R12c): SIGKILL to each live child (TerminateJobObject on Windows, which ends its tree), with no
 * allocation and no wait; a child the event loop already reaped gets no signal. byn_panic_resume and the
 * panic-in-a-handler abort call it first, before any hook or flush. On POSIX streamed children share this process's
 * group (Q1311 (a), T166), and the first started child installs an SA_SIGINFO handler for SIGINT, SIGTERM, SIGHUP and
 * SIGQUIT, each where still SIG_DFL, that forwards a sent signal (byn_child_signal_sent) to each live child and
 * re-raises it under SIG_DFL; a terminal's signal already reached the children through the group. */
void byn_kill_all_children(void);
#ifndef _WIN32
/* Whether the handler forwards sig with this si_code and si_pid: SIGTERM always; SIGINT, SIGQUIT and SIGHUP only when
 * sent by kill(2) or sigqueue(3), not by the terminal. */
bool byn_child_signal_sent(int sig, int code, int pid);
/* After forwarding, the handler waits at most this long (default 100 ms; < 0 restores it) for the children to exit,
 * then writes one stderr line per child still running, `kill <pids>`, `kill -9 <pids>`, and `kill -- -<pgid>` when this
 * process leads its group (T167). For tests. */
void byn_child_set_notice_wait(int64_t ms);
#endif
/* For tests: the pid, the pipe's descriptor (-1 on Windows), this worker's live-list length, the number of children this
 * thread's event loop has registered and not yet given back (a reaped orphan leaves it; w3b review B), and the drop's
 * signal (0: SIGKILL; on Windows any other value skips the terminate) and wait in ms (< 0: 1000). */
int64_t byn_child_pid(const byn_child* c);
int byn_child_pipe_fd(const byn_child_pipe* p);
int64_t byn_child_live_count(void);
int64_t byn_sched_child_count(void);
#ifndef _WIN32
/* For tests: the live slots of the process's child table (spec 027 P7), every worker's children; the abort path and
 * the fatal-signal handler read this table, and the live-list length above is the calling worker's. */
int64_t byn_child_slot_count(void);
#endif
void byn_child_set_kill(int sig, int64_t wait_ms);

/* ── Scopes (internal, spec 027 T29) ─────────────────────────────────────── */

/* The status a suspending call returns when a cancel is pending. Error codes are numbered 1..n over the program's
 * byn_errors[] rows (the built-in variants, then the user ones; byn_w_error treats code > n as no error), and n, a
 * count of declared variants, never comes near 2^32 - 1, so no row uses this value. */
#define BYN_STATUS_CANCELED UINT32_MAX

typedef struct byn_scope byn_scope;
typedef struct byn_scope_child byn_scope_child;
typedef struct byn_cancel_cell byn_cancel_cell;
typedef struct byn_shield byn_shield;
/* An entry of the scheduler's timer heap: a sleeping fiber's wake, or a scope's deadline (spec 027 T70). index is its
 * place in the heap, -1 while it is not there. */
typedef struct byn_timer {
    int64_t wake;
    uint64_t seq;
    int64_t index;
    byn_fiber* fiber; /* the sleeper, or NULL for a deadline */
    byn_scope* scope; /* the scope whose deadline this is */
    byn_shield* shield; /* or the shield whose time limit this is (T76), else NULL */
    struct byn_sched_state* heap; /* the scheduler whose heap it was pushed on (`provide io:` nests schedulers, T95) */
} byn_timer;
/* A child's body: returns 0, an error code with *payload set to what the rethrow needs, or BYN_STATUS_CANCELED. */
typedef uint32_t byn_scope_fn(void* arg, void** payload);
/* A scope opened by a scheduled fiber, its owner, on storage the owner keeps until byn_scope_exit returns. Each
 * fiber also holds its pending cancel's target scope: a cancel of a scope targets its owner and, through every scope
 * inside it, each unfinished child, and a fiber keeps the outermost target (lowest depth) of those requested. */
struct byn_scope {
    byn_fiber* owner;
    byn_scope* outer; /* the owner's enclosing scope, or the scope the owner was spawned into */
    int64_t depth; /* 1 for an outermost scope, outer->depth + 1 otherwise */
    int64_t limit; /* the most children running at once; 0 for no cap */
    int64_t live; /* children spawned and not yet ended */
    byn_scope_child* children; /* the live children */
    uint32_t failure; /* the first child failure's code, 0 while none */
    void* payload; /* and its payload */
    bool canceled; /* a cancel targeting this scope was requested */
    bool waiting; /* the owner is parked until a child ends */
    byn_timer deadline; /* the `timeout:`/`until:` deadline on the timer heap; index -1 when none is armed */
    uint32_t deadline_code; /* the DeadlineError.exceeded code it fails the scope with */
    byn_cancel_cell* cell; /* the attached CancelSource's cell (T80), or NULL */
    byn_scope* cell_prev; /* the cell's other attached scopes */
    byn_scope* cell_next;
    const char* site_name; /* the next spawn's name and location for the deadlock panic (byn_scope_site), else NULL */
    const char* site_file;
    int site_line;
    byn_arena* arena; /* the arena the first failure's payload points into (a `.compute` child's), or NULL */
};
/* Opens s in the running scheduled fiber; limit is the `limit:` cap, 0 for none. */
void byn_scope_open(byn_scope* s, int64_t limit);
/* Spawns a child running fn(arg) into s, the running fiber's innermost scope. At the cap it first parks until a
 * child ends. Returns 0, or BYN_STATUS_CANCELED (nothing spawned) when a cancel is pending. A child's first failure
 * is recorded and cancels the scope (owner and unfinished children); later failures are dropped, payload and all. */
uint32_t byn_scope_spawn(byn_scope* s, byn_scope_fn* fn, void* arg);
/* `scope(workers: .compute)` (spec 027 R17, P6): byn_scope_spawn of a child that runs fn(arg) with byn_context on
 * `arena`, a byn_arena_new() the caller made and moved the arguments into. Under Io.Evented with a compute pool it is
 * placed on the least-loaded compute worker (P2), whose thread starts on first use; the child never touches s, and its
 * end reaches the parent's worker as a message, where the scope's bookkeeping runs. Under Io.Blocking and
 * Io.Simulated it runs inline to its end before the parent continues (R17); with no compute pool (no worker set on
 * this thread) it runs on this worker as a plain child does. The arena then goes where the child's values are read on
 * the parent's thread: a first failure's payload keeps it in s->arena (the reader relocates the payload, then frees
 * it with byn_scope_release_arena); a task's in t->arena (byn_task_release and byn_task_free_all free it, after the
 * join relocated the result); otherwise it is freed. Returns 0, or BYN_STATUS_CANCELED (nothing spawned, the arena
 * still the caller's) when a cancel is pending. */
uint32_t byn_scope_spawn_compute(byn_scope* s, byn_scope_fn* fn, void* arg, byn_arena* arena);
/* Frees s->arena, if any, and clears it. byn_scope_exit does when it returns anything but a failure. */
void byn_scope_release_arena(byn_scope* s);
/* Names the next child spawned into s, and its source location, for the deadlock panic (spec 027 D7). */
void byn_scope_site(byn_scope* s, const char* name, const char* file, int line);
/* Requests cancel of s: its owner and every unfinished child, with s as target. */
void byn_scope_cancel(byn_scope* s);
/* A cancel with target s for the fiber `id` resident on worker w, from any thread (P4): a child of s that lives on
 * another worker is canceled by id, through w's inbox, so a child that has already ended is skipped. On the calling
 * worker it acts at once. s must outlive the message: its owner's exit waits for its children. */
void byn_scope_cancel_child(byn_scope* s, byn_worker* w, uint64_t id);
/* Whether the running fiber's pending cancel targets s, so that s, and no other scope, ends the unwind. */
bool byn_scope_cancel_is_mine(const byn_scope* s);
/* Closes s: when `early` (the body left by return, break, continue or a failure) first cancels the unfinished
 * children, then parks until every child has ended. Returns BYN_STATUS_CANCELED when a cancel of an enclosing scope is
 * pending (it continues outward); otherwise clears a cancel that targets s and returns the first failure (its payload
 * in s->payload), else 0. */
uint32_t byn_scope_exit(byn_scope* s, bool early);
/* Arms a deadline on s (`until:`, a time on the scheduler's clock hook): when the clock reaches `until` before s
 * exits, and no child failure or other cancel of s came first, s fails with `code` (the program's
 * DeadlineError.exceeded) and is canceled as a first failure cancels it. A deadline at or before now fires at once.
 * Called again it keeps the earlier deadline. The deadline counts while the owner waits for children at a normal
 * exit; an early exit disarms it, so a `return` never turns into a DeadlineError. */
void byn_scope_deadline(byn_scope* s, int64_t until, uint32_t code);
/* byn_scope_deadline at now + nanos (`timeout:`); nanos <= 0 fires at once. */
void byn_scope_timeout(byn_scope* s, int64_t nanos, uint32_t code);

/* ── Tasks (spec 027 T56, R3) ─────────────────────────────────────────────── */

/* A kept `spawn` (`let t = spawn f(…)`): the child's end, at the start of a malloc'ed block the owner keeps on its
 * scope's list of tasks. When the child ends, done is set with its status: 0, an error code, or BYN_STATUS_CANCELED.
 * Under the default policy a failure goes to the scope as a bare spawn's does (the first failure fails and cancels it,
 * payload and all) and payload stays NULL; with `collect` (`policy: .collectAll`) it stays here, payload included, and
 * the scope does not see it. */
typedef struct byn_task byn_task;
struct byn_task {
    byn_scope* scope;
    byn_scope_fn* fn;
    void* arg;
    bool collect;
    bool done;
    bool joined; /* byn_task_keep ran: another join panics */
    uint32_t status;
    void* payload;
    byn_task** list; /* the list's head, NULL until spawned */
    byn_task* prev;
    byn_task* next;
    byn_arena* arena; /* a `.compute` child's arena, which its result and a collected payload point into, or NULL */
    void (*drop)(byn_task* t); /* releases the result of a child that ended with 0 when no join read it, or NULL */
    bool read; /* a join returned the child's status, so its caller has the result */
};
/* byn_scope_spawn of fn(arg) into s that fills t when the child ends, and links t into the list at *list. Returns 0, or
 * BYN_STATUS_CANCELED (nothing spawned, t not linked) when a cancel is pending. */
uint32_t byn_scope_spawn_task(byn_scope* s, byn_task* t, byn_scope_fn* fn, void* arg, bool collect, byn_task** list);
/* byn_scope_spawn_compute of fn(arg) into s that fills t when the child ends, on the parent's worker, as
 * byn_scope_spawn_task does. Returns 0, or BYN_STATUS_CANCELED (nothing spawned, t not linked, the arena still the
 * caller's). */
uint32_t byn_scope_spawn_compute_task(byn_scope* s, byn_task* t, byn_scope_fn* fn, void* arg, bool collect,
                                      byn_task** list, byn_arena* arena);
/* `t.join()`, called by the owner of t's scope: parks until the child has ended. Returns BYN_STATUS_CANCELED when a
 * cancel is pending on the owner (under the default policy a child failure cancels the owner first, so the scope's
 * exit reports it), else the child's status; a collected failure's payload is in t->payload. */
uint32_t byn_task_join(byn_task* t);
/* After a join has read t: when its child has ended, unlinks t and frees it, its payload and its arena, so a loop
 * that spawns and joins keeps no block per round; a child still running (a join that returned the cancel status)
 * leaves t to byn_task_free_all. */
void byn_task_release(byn_task* t);
/* byn_task_release for a join through a place that still names t afterwards (a list element, a field, a loop variable):
 * t stays on its list, so another byn_task_join of it panics instead of reading freed memory. */
void byn_task_keep(byn_task* t);
/* Frees each task left on the list at *list, its payload and its arena, then empties the list. Called after the tasks'
 * scope has exited, when every child has ended. */
void byn_task_free_all(byn_task** list);

/* ── Fiber (spec 027 T70, R8) ────────────────────────────────────────────── */

/* Fiber.yieldNow() is byn_sched_yield and Fiber.sleep(for: d) is byn_sched_sleep(d in nanoseconds): both park and
 * return 0, or BYN_STATUS_CANCELED. Fiber.checkCanceled(): BYN_STATUS_CANCELED when the running fiber has a pending
 * cancel, else 0, without suspending (0 outside a scheduled fiber); on a worker it first acts on the messages in the
 * worker's inbox, so a cancel posted from another worker is seen (P4). */
uint32_t byn_fiber_check_canceled(void);

/* ── Shields (spec 027 T76, R7) ───────────────────────────────────────────── */

/* A `shield(timeout: d) { }` or a `defer` body that reaches a suspend call, on storage the running fiber keeps until
 * byn_shield_exit returns. While it is active, a cancel targeting a scope around it is held, not delivered: the
 * fiber's suspend points do not see it and its waits park as usual. `region` is the shield's region as a cancel
 * target: its depth is above every scope and shield the fiber had open, so the scopes opened inside it are deeper
 * still, and its deadline is the shield's time limit on the timer heap. Each shield keeps its own budget (owner Q4):
 * every active shield inside a cancel's target holds it, and a `defer` shield arms its grace when a cancel first
 * reaches it, even one an enclosing shield holds already. When a limit passes, that shield stops holding: its held
 * cancel goes on outward and its region is canceled, so the body unwinds at its next suspend point that no shield
 * inside it still holds. An explicit shield's limit is capped at the time left on the enclosing armed shields. */
struct byn_shield {
    byn_shield* outer; /* the fiber's enclosing shield, or NULL */
    byn_scope region;
    byn_scope* held; /* the outermost cancel it holds while active, or NULL */
    int64_t nanos; /* the time limit */
    bool grace; /* a `defer` shield: the limit is armed only once a cancel is held, with the full time */
    bool expired; /* the limit passed: the shield holds nothing more */
    bool outward; /* it expired holding a cancel, which went on outward */
    struct byn_sched_state* sched; /* the scheduler current at its entry, which its limit is armed on: it outlives sh */
};
/* Enters sh in the running scheduled fiber (outside one it does nothing, and byn_shield_exit returns 0). An explicit
 * shield (grace false) arms its limit now, nanos <= 0 expiring at once; a `defer` shield (grace true) arms it when it
 * first holds a cancel. A cancel already pending on the fiber is held from now on. */
void byn_shield_enter(byn_shield* sh, int64_t nanos, bool grace);
/* Leaves sh, the running fiber's innermost shield, and hands a held cancel on (an enclosing active shield may hold it
 * again). Returns BYN_STATUS_CANCELED when a cancel is now pending on the fiber or the limit passed while sh held one
 * (an enclosing shield may hold it still), so the unwind continues outward; when the limit passed with no cancel held,
 * `code` (an explicit shield's DeadlineError.exceeded, 0 for a `defer` shield);
 * else 0. */
uint32_t byn_shield_exit(byn_shield* sh, uint32_t code);

/* ── Cancel cells (spec 027 T80, R6b, D2) ────────────────────────────────── */

/* A CancelSource's shared state, on storage its creator keeps (context.allocator, plan Decision 8): the canceled flag
 * and an intrusive doubly linked list of the scopes attached to it, linked through their byn_scope frames. Shared by
 * workers (phase 2, P4): the flag is atomic, and the list is under the cell's lock, a spin lock that is never held
 * across a fiber switch; each scope is linked and unlinked by its owner. */
struct byn_cancel_cell {
    int64_t canceled; /* atomic */
    int64_t lock; /* atomic: 1 while a thread walks or changes the list */
    byn_scope* scopes;
    int64_t handles; /* the live handles of a byn_cancel_source_new cell; unused by an init'ed one */
};
/* A source not yet canceled and attached to no scope. */
void byn_cancel_cell_init(byn_cancel_cell* c);
/* `CancelSource()` (T81, plan Decision 8): a cell made by byn_cancel_cell_init on the runtime heap, not
 * context.allocator, with a handle count of 1, so a child arena that made or holds it may end before it. */
byn_cancel_cell* byn_cancel_source_new(void);
/* `src.share()`: one more handle to the same cell, counted atomically. */
byn_cancel_cell* byn_cancel_source_share(byn_cancel_cell* c);
/* A handle's drop: one handle fewer; the last frees the cell. NULL (a moved handle) does nothing. An attached scope
 * holds its own handle until its exit, so the cell outlives every scope on its list. */
void byn_cancel_source_drop(byn_cancel_cell* c);
/* src.cancel(), from any thread: sets the flag and cancels every attached scope (its owner and children, without
 * failing it). A scope owned by the calling worker is canceled at once; each other worker that owns one gets one
 * message holding a shared handle (so the cell outlives it), and cancels its own scopes when it drains it (P4); a
 * cell made by byn_cancel_cell_init has no handle count and panics when it would cross. Later calls, and calls after
 * every attached scope ended, change nothing more. */
void byn_cancel_cell_cancel(byn_cancel_cell* c);
/* src.isCanceled: whether a cancel was requested. */
bool byn_cancel_cell_is_canceled(const byn_cancel_cell* c);
/* `scope(cancel: src)`: links s, opened and not exited, into c's list; byn_scope_exit unlinks it. A canceled cell
 * cancels s at once. A scope attaches at most one cell. */
void byn_scope_attach(byn_scope* s, byn_cancel_cell* c);

/* ── Channels (spec 027 T85, R9, D5) ────────────────────────────────────── */

/* A channel of fixed-size items on the runtime heap: a ring of `capacity` slot buffers of item_size bytes each, a
 * count of live senders and one receiver. The emitter puts what an item reaches into the general heap, owned by the item
 * alone, before byn_channel_send copies the item in; byn_channel_receive hands that ownership to the receiver. Parked
 * senders are served in the order they parked: a receive that frees a slot moves the first parked sender's item into
 * it. The channel is freed once the receiver and every sender are dropped. */
typedef struct byn_channel byn_channel;
/* Channel<T>.open(capacity: n): one sender, one receiver. A capacity below 1 panics at file:line. */
byn_channel* byn_channel_open(int64_t capacity, int64_t item_size, const char* file, int line);
/* Sender.share(): one more sender. */
void byn_channel_share(byn_channel* ch);
/* Sender.send: copies item_size bytes from item into a slot, parking while the channel is full. Returns 0 once the item
 * is in the channel; closed_code (the program's ChannelError.closed) when the receiver is gone, before or while it
 * waits, with nothing sent; BYN_STATUS_CANCELED, nothing sent, when a cancel is pending on entry or wakes it. A send
 * that must park outside a scheduled fiber panics. */
uint32_t byn_channel_send(byn_channel* ch, const void* item, uint32_t closed_code);
/* Whether a byn_channel_try_send now would queue: sets *room when a slot is free and no sender is parked, so the caller
 * prepares an item only when it will be taken. Returns closed_code when the receiver is gone. */
uint32_t byn_channel_try_room(byn_channel* ch, uint32_t closed_code, bool* room);
/* Sender.trySend (callbacks rule 22): copies item_size bytes from item into a slot and sets *queued when one is free
 * and no sender is parked; otherwise returns 0 with *queued false (the channel is full). Returns closed_code when the
 * receiver is gone. Never parks and checks no cancel, so it runs outside a fiber too; wakes a parked receiver. */
uint32_t byn_channel_try_send(byn_channel* ch, const void* item, uint32_t closed_code, bool* queued);
/* Receiver.receive: copies the oldest item into item and sets *got, parking while the channel is empty and a sender
 * lives. With the channel empty and every sender dropped it returns 0 with *got false (the `null`). Returns
 * BYN_STATUS_CANCELED (*got false, nothing taken) when a cancel is pending on entry or wakes it. */
uint32_t byn_channel_receive(byn_channel* ch, void* item, bool* got);
/* Sender.close() and a sender's drop: one sender fewer; the last one wakes a parked receiver. */
void byn_channel_sender_drop(byn_channel* ch);
/* The receiver's drop: drop_item (NULL for none) runs on each buffered item, and parked senders wake to fail with
 * their closed_code; later sends fail at once. */
void byn_channel_receiver_drop(byn_channel* ch, void (*drop_item)(void* item));
/* Items buffered, for tests. */
int64_t byn_channel_count(const byn_channel* ch);
/* `Rt.Internal.processId`: this process's id. */
int64_t byn_rt_process_id(void);

/* Interrupt forwarding (spec 029 R6, decisions 2026-12-03-016 and -017). A Bayān process's depth: `s` (the inherited
   `BAYAN_INTERRUPT_DEPTH`) read as ASCII digits only, leading zeros allowed, clamped to 0–6; NULL, empty or anything not a
   plain run of digits is 0. */
int byn_rt_interrupt_depth_of(const char* s);
/* This process's depth, read from `BAYAN_INTERRUPT_DEPTH` once (at the first call; the runtime never sets it). Every child
   the runtime starts gets min(depth + 1, 6) in that variable, over an inherited value or one given in `env:`. Off Windows,
   a process that receives SIGINT, SIGTERM, SIGHUP or SIGQUIT while it has listed groups (timed children, `runGroup`
   children) forwards the signal to each (SIGTERM to a `runGroup` group), waits until each leader is reaped and its group
   empty, sends SIGKILL after max(150 ms, 1500 ms - 250 ms x depth) (none at depth 6) or at once on a second signal, polls
   at most 100 ms more, then exits by the signal. An inherited ignore stays: no handler for an ignored signal. */
int byn_rt_interrupt_depth(void);
/* The groups listed for forwarding now (0 on Windows); for the runtime's tests. */
int byn_rt_interrupt_groups(void);
/* `Rt.Internal.runGroup`: `program` with `args`, as `Io.run` with no named argument, except that off Windows the child leads
   a process group of its own, listed for forwarding (SIGTERM on an interrupt). Its streams are captured and dropped. True with
   `*code` (may be NULL) set to its exit code; false when it did not start, the wait failed, a signal ended it or its output
   was not UTF-8 (`Io.run`'s `invalidUtf8`: the code is not kept). */
bool byn_rt_run_group(byn_str program, const byn_str* args, int64_t nargs, int32_t* code);

/* The index of the test block this process runs (`main` sets it under `--test <index>` when the program calls `Test.tempDir`),
   else -1. */
extern int64_t byn_test_index;

/* `Test.tempDir` (spec 029 R7): `tmp/test-<runid>-<n>/`, `<runid>` from `$BAYAN_TEST_RUN_ID` (decimal) and `<n>` from
   `byn_test_index`, created with its parents if missing and copied into `*out` from `alloc`. Panics outside a test block of a
   `bayan test` run and when the directory cannot be created. */
void byn_test_temp_dir(byn_str* out, byn_alloc* alloc);

/* `Test.skip(reason)` (spec §20): records `reason` (copied) and returns; the lowered block then runs its cleanups and returns, and
   `main` calls `byn_test_skip_report` once the block has ended. */
void byn_test_skip(byn_str reason);

/* If the block called `Test.skip`: flushes stdout, writes `skipped: <reason>` to stderr and returns true (the process exits 5). */
bool byn_test_skip_report(void);

/* ── Property tests (spec §20) ───────────────────────────────────────────── */

/* `--property <index> <value>…`: the program runs one case of the property at test index `index`, its parameters the `n` decimal
   `values` (byn_property_arg); `main` then runs the block as under `--test <index>`. Panics on a value that is not a decimal i64. */
void byn_property_case(int n, const char* const* values);
/* Whether this process runs one case (`--property`), so the block's body runs instead of its generated cases. */
bool byn_property_replaying(void);
/* The value of parameter `index` of the case being run; panics when there is none. */
int64_t byn_property_arg(int64_t index);
/* Runs the generated cases of the property at test index `index` with `n` parameters, parameter k from lo[k] through hi[k] and named
   names[k], each case a child of this program (`<self> --property <index> <value>…`, its output dropped), and returns true when
   every case passes. The cases are the same every run: first every parameter at its origin (0, or the bound nearest it), then at
   its lowest, then at its highest value, then BYN_PROPERTY_CASES - 3 drawn from a generator seeded by the FNV-1a hash of `title`,
   case k within 2^(k-3) of the origin until that covers the bounds. A case fails when its child exits other than 0 or is ended by
   a signal. On the first failure the case is shrunk: each parameter in turn, and again until none moves, takes the value closest
   to its origin that still fails (at most BYN_PROPERTY_SHRINKS more runs). Then it prints which case failed and the smallest
   failing case, keeps that case as the one to run, and returns false: `main` runs the block's body on it, so the block fails with
   that case's own output. Panics when a child cannot be started. */
#define BYN_PROPERTY_CASES 100
#define BYN_PROPERTY_SHRINKS 1000
bool byn_property_check(int64_t index, int64_t n, const int64_t* lo, const int64_t* hi, const char* const* names, const char* title);
/* After the block's body ran on the smallest failing case without failing (a flaky property): prints so and returns true, which
   fails the block; false otherwise. */
bool byn_property_rerun_passed(void);

/* `--fuzz <index> <file>`: the program runs one input of the `fuzz` test at test index `index`, read from `path` (byn_fuzz_input);
   `main` then runs the block as under `--test <index>`. Panics when the file cannot be read or is not UTF-8. */
void byn_fuzz_case(const char* path);
/* The input being run; panics when there is none. The bytes live until the process ends. */
byn_str byn_fuzz_input(void);
/* Runs the generated inputs of the `fuzz` test at test index `index`, each a child of this program (`<self> --fuzz <index> <file>`,
   its output dropped), and returns true when every input passes. Each input is written to `<dir>fuzz-input` before its child
   starts, `<dir>` the block's `Test.tempDir()` directory (`tmp/test-<run id>-<index>/`) in a `bayan test` run, else
   `tmp/fuzz-<pid>/`. The inputs are the same every run: the empty string, then BYN_FUZZ_INPUTS - 1 UTF-8 strings drawn from a
   generator seeded by the FNV-1a hash of `title`, input k at most min(256, 1 + k / 2) code points of ASCII, the separators and
   escapes of common formats, NUL and other controls, and two-, three- and four-byte code points. An input fails when its child
   exits other than 0 or is ended by a signal. The first failing input is kept as `<dir>fuzz-first`, then minimized: runs of
   code points are removed, halves first, while it still fails (at most BYN_FUZZ_RUNS more runs), and the result is kept as
   `<dir>fuzz-smallest`. Then it prints both, escaped, keeps the smallest as the input to run, and returns false: `main` runs the
   block's body on it, so the block fails with that input's own output. Panics when a child cannot be started or an input
   cannot be written. */
#define BYN_FUZZ_INPUTS 500
#define BYN_FUZZ_RUNS 1000
bool byn_fuzz_check(int64_t index, const char* title);

/* ── Assert diff (spec 029 R11–R17) ──────────────────────────────────────── */

/* The diff printed under a failed `assert a == b` (R11–R17), from the printed sides `left` and `right` (one line, element,
   entry or field per line) and their source text: a header naming the sides (R12), the R17 note when a side is over
   128 KiB, at most 40 diff lines (unchanged lines as `  x`, removed `- x`, added `+ x`, a run of unchanged lines left
   out as `  …`) and `… N more lines`; lines escaped (R14), a caret or column under two single-line sides (R15). Each
   line starts with PowerAssert's indent; no trailing newline. Empty (len 0) when the printed sides have no line that
   differs and neither was cut. The bytes are from malloc: free them with byn_assert_diff_free. */
byn_str byn_assert_diff(byn_str left, byn_str right, byn_str left_label, byn_str right_label);
void byn_assert_diff_free(byn_str diff);
/* A failed `assert a == b` whose sides qualify (R11, decided at compile time by type): panics with `message` (the
   power-assert text) and, when either side's one-line view (`left_view`, `right_view`: the string itself, or a struct's
   debug view) has more than one line or is over 80 columns, the diff of `left` and `right` (the sides one field per
   line) under it. A string side is passed as its own view (the same bytes): its `\` is escaped as byn_assert_diff
   escapes it; a struct's view and lines are debug text, whose `\` is escaped already, so it is not escaped again. The
   message is kept whole, past the 1024 bytes a panic message otherwise keeps. */
BYN_NORETURN void byn_panic_with_diff(byn_str message, byn_str left_view, byn_str right_view, byn_str left, byn_str right,
                                      byn_str left_label, byn_str right_label, const char* file, int line);
/* Like byn_panic_with_diff for struct/array sides built in temporary writers: formats the diff, releases all four
   writers before raising the panic (so `assertPanics` catches do not leak them), then panics. */
BYN_NORETURN void byn_panic_with_diff_bufs(byn_str message, byn_writer* left_view, byn_writer* right_view,
                                           byn_writer* left, byn_writer* right, byn_str left_label, byn_str right_label,
                                           const char* file, int line);


/* ── Decimal (`dec`, spec §3.1, revision 0024) ───────────────────────────── */

/* `dec`: .NET `System.Decimal`'s layout. `flags` holds the scale (0..=28) in bits 16..23 and the sign in bit 31; `hi`
   and `lo` are the 96-bit unsigned coefficient. A zero is never negative here. The value is ±coefficient / 10^scale. */
typedef struct byn_decimal {
    uint32_t flags;
    uint32_t hi;
    uint64_t lo;
} byn_decimal;

/* `a + b`, `a - b`, `a * b`, `a / b`, `a % b`: scale rules of spec §3.1 (the larger scale, the sum, the quotient's
   own, the larger), at most 28, rounded once to nearest, ties to even, when digits must go. Overflow and division by
   zero trap. `%` takes the dividend's sign. */
byn_decimal byn_decimal_add(byn_decimal a, byn_decimal b, const char* file, int line);
byn_decimal byn_decimal_sub(byn_decimal a, byn_decimal b, const char* file, int line);
byn_decimal byn_decimal_mul(byn_decimal a, byn_decimal b, const char* file, int line);
byn_decimal byn_decimal_div(byn_decimal a, byn_decimal b, const char* file, int line);
byn_decimal byn_decimal_rem(byn_decimal a, byn_decimal b, const char* file, int line);
byn_decimal byn_decimal_neg(byn_decimal a);
/* -1, 0 or 1 by numerical value: `1.50dec` and `1.5dec` compare equal. */
int byn_decimal_cmp(byn_decimal a, byn_decimal b);
/* `dec(n)` from a signed or an unsigned integer: exact, scale 0. */
byn_decimal byn_decimal_from_i64(int64_t v);
byn_decimal byn_decimal_from_u64(uint64_t v);
/* `I(d)`: truncated toward zero; traps when the result is out of the integer type of `bits` and `is_signed`. The bits
   come back in an int64_t (a u64 result as its two's complement). */
int64_t byn_decimal_to_int(byn_decimal d, int32_t bits, bool is_signed, const char* file, int line);
/* `I.tryFrom(d)`: false when `d` has a nonzero fraction or is out of the integer type's range. */
bool byn_decimal_try_int(byn_decimal d, int32_t bits, bool is_signed, int64_t* out);
/* `f64(d)`, `f32(d)` (`single`): the value rounded once to the target, to nearest, ties to even. */
double byn_decimal_to_f64(byn_decimal d, bool single);
/* `dec.tryFromF64(x, digits: n)`: `x` rounded to `digits` fractional digits (nearest, ties to even) at scale `digits`.
   False on nan, ±inf, or a coefficient past 2^96 - 1; `digits` outside 0..=28 traps. */
bool byn_decimal_try_from_f64(double x, int64_t digits, byn_decimal* out, const char* file, int line);
/* `dec.fromF64(x, digits: n)`: as byn_decimal_try_from_f64, trapping where it returns false. */
byn_decimal byn_decimal_from_f64(double x, int64_t digits, const char* file, int line);
/* `d.rounded(digits: n)`: to nearest, ties away from zero, at scale `digits` when `d`'s scale is larger (else `d`);
   `digits` outside 0..=28 traps. */
byn_decimal byn_decimal_rounded(byn_decimal d, int64_t digits, const char* file, int line);
/* `d.floor()`, `d.ceiling()`: toward −∞ and +∞, at scale 0. */
byn_decimal byn_decimal_floor(byn_decimal d);
byn_decimal byn_decimal_ceiling(byn_decimal d);
/* `dec.tryParse(text)`: an optional `-`, digits, then an optional `.` and 1..=28 digits; the written scale is kept.
   False when invalid or past 2^96 - 1. */
bool byn_decimal_parse(byn_str s, byn_decimal* out);
/* The digits with the scale's fractional digits after a `.` (`1.50`, `-0.025`); no exponent. */
void byn_w_decimal(byn_writer* w, byn_decimal d);
/* `{d, digits: n}` (Q1378): rounded to `digits` fractional digits (nearest, ties away from zero) when `d`'s scale is
 * larger, then zero-padded to `digits` fractional digits; never prints `-0`. */
void byn_decimal_w_digits(byn_writer* w, byn_decimal d, int64_t digits);
byn_str byn_decimal_string(byn_decimal d, byn_alloc* to);


/* ── Locks (spec 027 phase 2, plan P12–P14) ─────────────────────────────── */

/* `Mutex<T>`: an OS lock (pthread_mutex_t, SRWLOCK on Windows) and its `T`, in one block on the general heap (P13),
 * the payload at byn_mutex_value. The guard is the handle itself: byn_mutex_lock takes the lock and byn_mutex_unlock
 * releases it, on the same thread with no suspend point between (L064, checked by the compiler). A second lock by the
 * thread that holds it panics, naming the mutex's declaration and the first lock's line, instead of hanging (P12).
 * byn_mutex_free frees the block once the payload was dropped; the lock must be free. file and line name the
 * declaration (new) or the call (lock) and must outlive the mutex. */
typedef struct byn_mutex byn_mutex;
byn_mutex* byn_mutex_new(int64_t size, const char* file, int line);
void* byn_mutex_value(byn_mutex* m);
void byn_mutex_lock(byn_mutex* m, const char* file, int line);
void byn_mutex_unlock(byn_mutex* m);
void byn_mutex_free(byn_mutex* m);
/* `AsyncMutex<T>` (P14): its holder is a fiber; byn_async_mutex_lock parks the running fiber in a FIFO queue while
 * another holds it, and returns 0 holding it, or BYN_STATUS_CANCELED (not holding it, out of the queue) when a cancel
 * is pending. byn_async_mutex_unlock hands it to the first waiter, which is woken on its own worker (L065); the queue
 * and the holder are under a runtime lock, so the mutex may be shared between workers. A second lock by the holding
 * fiber panics as byn_mutex_lock's does; under Io.Blocking a lock that would wait panics at once (R12). */
typedef struct byn_async_mutex byn_async_mutex;
byn_async_mutex* byn_async_mutex_new(int64_t size, const char* file, int line);
void* byn_async_mutex_value(byn_async_mutex* m);
uint32_t byn_async_mutex_lock(byn_async_mutex* m, const char* file, int line);
void byn_async_mutex_unlock(byn_async_mutex* m);
void byn_async_mutex_free(byn_async_mutex* m);
/* For tests: the fibers waiting in m's queue, and whether m is held. */
int64_t byn_async_mutex_waiting(byn_async_mutex* m);
bool byn_async_mutex_held(byn_async_mutex* m);

/* `Arc<T>` (P16): a count and its `T` in one block on the general heap (P13), the payload at byn_arc_value. The handle
 * is the block's address: byn_arc_share counts one more handle and returns the same address; byn_arc_drop counts one
 * fewer, and the drop that takes the count to 0, on whichever thread it runs, calls drop (may be NULL) on the payload
 * and frees the block. The count is atomic, so handles may be dropped on several threads at once; the payload is read
 * only, so it needs no lock. */
typedef struct byn_arc byn_arc;
byn_arc* byn_arc_new(int64_t size, const char* file, int line);
void* byn_arc_value(byn_arc* a);
byn_arc* byn_arc_share(byn_arc* a);
void byn_arc_drop(byn_arc* a, void (*drop)(void* value));
/* For tests: the handles counted on a. */
int64_t byn_arc_count(byn_arc* a);

/* `Atomic<T>` (P16): the cell is a plain `T` in place (a local, a field, an `Arc`'s or a module's storage); these act on
 * it by address, per width, every one sequentially consistent (`__atomic` builtins, `Interlocked*` under MSVC). A
 * signed or `bool` `T` goes through the unsigned type of its width. add returns the old value and wraps;
 * compare_exchange stores `to` only when the cell holds `expect`, and returns whether it stored. */
uint8_t byn_atomic8_load(uint8_t* p);
void byn_atomic8_store(uint8_t* p, uint8_t v);
uint8_t byn_atomic8_add(uint8_t* p, uint8_t v);
uint8_t byn_atomic8_exchange(uint8_t* p, uint8_t v);
bool byn_atomic8_compare_exchange(uint8_t* p, uint8_t expect, uint8_t to);
uint16_t byn_atomic16_load(uint16_t* p);
void byn_atomic16_store(uint16_t* p, uint16_t v);
uint16_t byn_atomic16_add(uint16_t* p, uint16_t v);
uint16_t byn_atomic16_exchange(uint16_t* p, uint16_t v);
bool byn_atomic16_compare_exchange(uint16_t* p, uint16_t expect, uint16_t to);
uint32_t byn_atomic32_load(uint32_t* p);
void byn_atomic32_store(uint32_t* p, uint32_t v);
uint32_t byn_atomic32_add(uint32_t* p, uint32_t v);
uint32_t byn_atomic32_exchange(uint32_t* p, uint32_t v);
bool byn_atomic32_compare_exchange(uint32_t* p, uint32_t expect, uint32_t to);
uint64_t byn_atomic64_load(uint64_t* p);
void byn_atomic64_store(uint64_t* p, uint64_t v);
uint64_t byn_atomic64_add(uint64_t* p, uint64_t v);
uint64_t byn_atomic64_exchange(uint64_t* p, uint64_t v);
bool byn_atomic64_compare_exchange(uint64_t* p, uint64_t expect, uint64_t to);

#endif
