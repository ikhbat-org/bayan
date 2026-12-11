/* byn_assert_diff (spec 029 T15a–T15c): the receipt example of R11–R13 gives the spec's lines; R12 shortens a long or
 * multi-line label; the 40-line cap and its exact N (R16); a minimal diff, gaps of unchanged lines, and the bound past
 * 1,000 edits that gives one replaced block; equal sides give nothing. T15b: `\r`, a tab, a trailing space, a wide
 * character and Arabic text (R14, R15). T15c: two 1 MiB strings that differ on every line give the header, the note,
 * 40 lines and an exact N; two whose ends agree give the omitted-middle note (R17). Every result is freed (run.sh builds
 * this under ASan where the compiler has it). Prints "ok", else one line per failed check with what came out.
 *   assert-diff        the checks
 *   assert-diff rss    the 1 MiB pair only, then `rss <kib> ms <ms>`: the peak RSS growth over the two strings and the
 *                      time of the call (the R17 bound, measured without ASan)
 *   assert-diff wide   byn_panic_with_diff on two 32 MiB one-line strings of control characters, then `rss <kib>` from
 *                      Panic.onPanic: the peak RSS growth up to the panic (R11's width test is bounded, R17)
 *   assert-diff fields byn_panic_with_diff on a struct's debug lines: "ok" when the panic message holds the diff with each
 *                      `\` as the debug view wrote it (not escaped twice), else the message */
#if !defined(_WIN32) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700
#ifdef __APPLE__
#define _DARWIN_C_SOURCE /* ru_maxrss */
#endif
#endif
#include "bayan-rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifndef _WIN32
#include <sys/resource.h>
#endif

static int failed;

static byn_str str(const char* s) { return (byn_str){(const uint8_t*)s, (int64_t)strlen(s)}; }

/* The diff of `l` and `r` (labels `ll`, `rl`) is `want` exactly. */
static void expect(const char* name, byn_str l, byn_str r, const char* ll, const char* rl, const char* want) {
    byn_str d = byn_assert_diff(l, r, str(ll), str(rl));
    if ((size_t)d.len != strlen(want) || memcmp(d.ptr, want, strlen(want)) != 0) {
        printf("%s:\n%.*s\n--- wanted:\n%s\n", name, (int)d.len, (const char*)d.ptr, want);
        failed = 1;
    }
    byn_assert_diff_free(d);
}

#define I "       " /* PowerAssert's indent */

/* `n` lines `<i><tag>\n`, i from 0, as one malloc'd string. */
static byn_str numbered(int n, const char* tag, int changed_every) {
    size_t cap = (size_t)n * 32 + 1, len = 0;
    char* s = (char*)malloc(cap);
    for (int i = 0; i < n; i++)
        len += (size_t)snprintf(s + len, cap - len, "%d%s\n", i, changed_every && i % changed_every == 0 ? tag : "");
    return (byn_str){(const uint8_t*)s, (int64_t)len};
}

/* 65,536 lines of 16 bytes (1 MiB): `%08d-<tag>\n`, the tag `left-a` or `rite-b`; with `middle`, the right side is the
 * left one with line 30,000 changed. */
static byn_str mebibyte(const char* tag, bool middle) {
    char* s = (char*)malloc(65536 * 16 + 1);
    for (int i = 0; i < 65536; i++) snprintf(s + i * 16, 17, "%08d-%s\n", i, middle && i == 30000 ? "rite-b" : tag);
    return (byn_str){(const uint8_t*)s, 65536 * 16};
}

/* The line `i` (0-based) of `d`, without its `\n`, and the number of lines. */
static int lines(byn_str d) {
    int n = d.len > 0;
    for (int64_t i = 0; i < d.len; i++) n += d.ptr[i] == '\n';
    return n;
}

static const char* line(byn_str d, int i, int* len) {
    int64_t at = 0;
    for (; i > 0 && at < d.len; at++)
        if (d.ptr[at] == '\n') i--;
    int64_t end = at;
    while (end < d.len && d.ptr[end] != '\n') end++;
    *len = (int)(end - at);
    return (const char*)d.ptr + at;
}

static bool line_is(byn_str d, int i, const char* want) {
    int len;
    const char* p = line(d, i, &len);
    return (size_t)len == strlen(want) && memcmp(p, want, (size_t)len) == 0;
}

static void check(bool ok, const char* what) {
    if (!ok) {
        printf("%s\n", what);
        failed = 1;
    }
}

static double now_ms(void) {
    struct timespec t;
    timespec_get(&t, TIME_UTC);
    return (double)t.tv_sec * 1000 + (double)t.tv_nsec / 1e6;
}

static long peak_kib(void) {
#ifdef _WIN32
    return 0;
#else
    struct rusage u;
    getrusage(RUSAGE_SELF, &u);
#ifdef __APPLE__
    return u.ru_maxrss / 1024;
#else
    return u.ru_maxrss;
#endif
#endif
}

static void rss(void) {
    byn_str l = mebibyte("left-a", false), r = mebibyte("rite-b", false);
    /* Touch both, so the baseline holds them. */
    volatile unsigned sum = 0;
    for (int64_t i = 0; i < l.len; i += 4096) sum += l.ptr[i] + r.ptr[i];
    long before = peak_kib();
    double t0 = now_ms();
    byn_str d = byn_assert_diff(l, r, str("left"), str("right"));
    double ms = now_ms() - t0;
    long after = peak_kib();
    printf("rss %ld ms %.0f\n", after - before, ms);
    byn_assert_diff_free(d);
    free((void*)l.ptr);
    free((void*)r.ptr);
}

static long wide_before;

static void wide_hook(byn_panic_info info) {
    (void)info;
    printf("rss %ld\n", peak_kib() - wide_before);
    fflush(stdout);
    _Exit(0);
}

/* R11 decides on the one-line view: its width is counted without escaping the whole side (32 MiB of U+0001 would
 * escape to 160 MiB). */
static void wide(void) {
    size_t n = (size_t)32 << 20;
    uint8_t* l = (uint8_t*)malloc(n);
    uint8_t* r = (uint8_t*)malloc(n);
    memset(l, 1, n);
    memset(r, 1, n);
    r[n - 1] = 2;
    byn_str ls = {l, (int64_t)n}, rs = {r, (int64_t)n};
    wide_before = peak_kib();
    byn_on_panic = wide_hook;
    byn_panic_with_diff(str("assert l == r"), ls, rs, ls, rs, str("l"), str("r"), NULL, 0);
}

static void fields_hook(byn_panic_info info) {
    const char* want = "assert x == y\n"
                       I "diff (- left: x, + right: y):\n"
                       I "- path: \"C:\\\\Users\\\\Aisha\\tq\"\n"
                       I "+ path: \"C:\\\\Users\\\\Bilal\\tq\"\n"
                       I "  note: \"Salam, world! Salam, world! Salam, world! Salam, world! Salam, world!\"";
    if ((size_t)info.message.len == strlen(want) && memcmp(info.message.ptr, want, strlen(want)) == 0) printf("ok\n");
    else printf("%.*s\n", (int)info.message.len, (const char*)info.message.ptr);
    fflush(stdout);
    _Exit(0);
}

/* A struct side: its view and lines are the debug view's text, which escaped `\` as `\\` and left a tab raw; the diff
 * escapes the tab (R14) and leaves each `\\` as it is. */
static void fields(void) {
    byn_str lv = str("Row { path: \"C:\\\\Users\\\\Aisha\tq\", note: \"Salam, world! Salam, world! Salam, world! Salam, world! Salam, world!\" }");
    byn_str rv = str("Row { path: \"C:\\\\Users\\\\Bilal\tq\", note: \"Salam, world! Salam, world! Salam, world! Salam, world! Salam, world!\" }");
    byn_str ll = str("path: \"C:\\\\Users\\\\Aisha\tq\"\nnote: \"Salam, world! Salam, world! Salam, world! Salam, world! Salam, world!\"\n");
    byn_str rl = str("path: \"C:\\\\Users\\\\Bilal\tq\"\nnote: \"Salam, world! Salam, world! Salam, world! Salam, world! Salam, world!\"\n");
    byn_on_panic = fields_hook;
    byn_panic_with_diff(str("assert x == y"), lv, rv, ll, rl, str("x"), str("y"), NULL, 0);
}

int main(int argc, char** argv) {
    if (argc > 1 && strcmp(argv[1], "rss") == 0) {
        rss();
        return 0;
    }
    if (argc > 1 && strcmp(argv[1], "wide") == 0) wide();
    if (argc > 1 && strcmp(argv[1], "fields") == 0) fields();

    /* R11–R13: the receipt example, as the spec prints it. */
    expect("receipt",
           str("Aisha\n2 × dates  4.00\n1 × laban 1.25\nTotal 5.25\n"),
           str("Aisha\n2 × dates  4.00\n1 × laban 1.50\nTotal 5.50\n"), "render(order)", "expected",
           I "diff (- left: render(order), + right: expected):\n"
           I "  Aisha\n"
           I "  2 × dates  4.00\n"
           I "- 1 × laban 1.25\n"
           I "+ 1 × laban 1.50\n"
           I "- Total 5.25\n"
           I "+ Total 5.50");

    /* R12: over 60 columns, or more than one line, is the bare side. 60 columns of `é` (two bytes each) fit. */
    expect("labels", str("a\n"), str("b\n"),
           "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", "render(\n    order)",
           I "diff (- left, + right):\n" I "- a\n" I "+ b\n" I "  ^");
    expect("label of 60 columns", str("a\n"), str("b\n"),
           "éééééééééééééééééééééééééééééééééééééééééééééééééééééééééééé", "",
           I "diff (- left: éééééééééééééééééééééééééééééééééééééééééééééééééééééééééééé, + right):\n" I "- a\n" I "+ b\n" I "  ^");

    /* A minimal diff: one added line between unchanged ones. */
    expect("insert", str("a\nb\nc\n"), str("a\nx\nb\nc\n"), "l", "r",
           I "diff (- left: l, + right: r):\n" I "  a\n" I "+ x\n" I "  b\n" I "  c");
    /* A missing last `\n` is a difference on that line. */
    expect("last newline", str("a\nb\n"), str("a\nb"), "l", "r",
           I "diff (- left: l, + right: r):\n" I "  a\n" I "- b\n" I "+ b");

    /* Three unchanged lines each side of a change; the rest are one `  …` row each run. */
    {
        byn_str l = numbered(20, "", 0);
        char* rr = (char*)malloc((size_t)l.len + 2);
        memcpy(rr, l.ptr, (size_t)l.len);
        /* line 10 is "10\n" at offset 20 (lines 0–9 are 2 bytes each): make it "1X\n". */
        rr[21] = 'X';
        expect("gaps", l, (byn_str){(const uint8_t*)rr, l.len}, "l", "r",
               I "diff (- left: l, + right: r):\n" I "  …\n" I "  7\n" I "  8\n" I "  9\n" I "- 10\n" I "+ 1X\n"
               I "  11\n" I "  12\n" I "  13\n" I "  …");
        free((void*)l.ptr);
        free(rr);
    }

    /* R16: 100 changed lines each side are 200 diff lines: 40 printed, `… 160 more lines`. */
    {
        byn_str l = numbered(100, "", 0), r = numbered(100, "b", 1);
        byn_str d = byn_assert_diff(l, r, str("l"), str("r"));
        check(lines(d) == 42, "cap: not 42 lines");
        check(line_is(d, 1, I "- 0") && line_is(d, 2, I "+ 0b") && line_is(d, 40, I "+ 19b"), "cap: first rows");
        check(line_is(d, 41, I "… 160 more lines"), "cap: not `… 160 more lines`");
        byn_assert_diff_free(d);
        free((void*)l.ptr);
        free((void*)r.ptr);
    }

    /* Past 1,000 edits the region between the common head and tail is one replaced block: 3,000 lines with every
     * even one changed (2,999 lines each side between line 0 and the unchanged last line) give 5,998 rows, one
     * unchanged line after: 5,999 diff lines, 40 printed. */
    {
        byn_str l = numbered(3000, "", 0), r = numbered(3000, "e", 2);
        double t0 = now_ms();
        byn_str d = byn_assert_diff(l, r, str("l"), str("r"));
        double ms = now_ms() - t0;
        check(line_is(d, 1, I "- 0") && line_is(d, 2, I "+ 0e") && line_is(d, 3, I "- 1") && line_is(d, 4, I "+ 1"),
              "bound: not one replaced block");
        check(line_is(d, 41, I "… 5959 more lines"), "bound: not `… 5959 more lines`");
        check(ms < 2000, "bound: over 2 s");
        byn_assert_diff_free(d);
        free((void*)l.ptr);
        free((void*)r.ptr);
    }

    /* Equal printed sides, neither cut: nothing. */
    {
        byn_str d = byn_assert_diff(str("same\n"), str("same\n"), str("l"), str("r"));
        check(d.len == 0, "equal: not empty");
        byn_assert_diff_free(d);
    }

    /* T15b, R14: `\r`, a tab and trailing spaces are escaped, `\` too, as a log line escapes them. */
    expect("carriage return", str("a\r\nb\n"), str("a\nb\n"), "l", "r",
           I "diff (- left: l, + right: r):\n" I "- a\\r\n" I "+ a\n" I "  b");
    expect("backslash", str("C:\\x\n"), str("C:/x\n"), "l", "r",
           I "diff (- left: l, + right: r):\n" I "- C:\\\\x\n" I "+ C:/x\n" I "    ^");
    /* R15: a caret under the first differing column of the printed line. */
    expect("tab", str("x\ty"), str("x y"), "l", "r",
           I "diff (- left: l, + right: r):\n" I "- x\\ty\n" I "+ x y\n" I "   ^");
    expect("trailing space", str("abc  "), str("abc"), "l", "r",
           I "diff (- left: l, + right: r):\n" I "- abc\\u{20}\\u{20}\n" I "+ abc\n" I "     ^");
    /* A wide character takes two columns. */
    expect("wide", str("日本語abc"), str("日本語abd"), "l", "r",
           I "diff (- left: l, + right: r):\n" I "- 日本語abc\n" I "+ 日本語abd\n" I "          ^");
    /* Right-to-left text: the column as text, counted the same way (from 1). */
    expect("arabic", str("سلام عليكم يا عائشة"), str("سلام عليكم يا بلال"), "l", "r",
           I "diff (- left: l, + right: r):\n" I "- سلام عليكم يا عائشة\n" I "+ سلام عليكم يا بلال\n"
           I "  first difference at column 15");

    /* T15c, R17: two 1 MiB strings that differ on every line are diffed on 4,096 + 4,096 lines each: 16,384 diff
     * lines, 40 printed. */
    {
        byn_str l = mebibyte("left-a", false), r = mebibyte("rite-b", false);
        double t0 = now_ms();
        byn_str d = byn_assert_diff(l, r, str("render(order)"), str("expected"));
        double ms = now_ms() - t0;
        check(lines(d) == 43, "mebibyte: not 43 lines");
        check(line_is(d, 0, I "diff (- left: render(order), + right: expected):"), "mebibyte: header");
        check(line_is(d, 1, I "… the middle of each side over 128 KiB is omitted: its first and last 64 KiB are diffed"),
              "mebibyte: note");
        check(line_is(d, 2, I "- 00000000-left-a") && line_is(d, 3, I "+ 00000000-rite-b"), "mebibyte: first rows");
        check(line_is(d, 42, I "… 16344 more lines"), "mebibyte: not `… 16344 more lines`");
        check(ms < 2000, "mebibyte: over 2 s");
        byn_assert_diff_free(d);
        free((void*)r.ptr);
        /* Ends that agree: the difference is in the middle. */
        r = mebibyte("left-a", true);
        expect("middle", l, r, "a", "b",
               I "diff (- left: a, + right: b):\n"
               I "… the difference lies in the omitted middle: each side over 128 KiB is diffed on its first and last 64 KiB");
        free((void*)l.ptr);
        free((void*)r.ptr);
    }

    if (!failed) printf("ok\n");
    return failed;
}
