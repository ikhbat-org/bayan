/* Float engine F4 microbenchmark (docs/float.md, docs/handoffs/2026-12-03-float-engine.md).
 * Report-only: compares Bayan's float engine (`byn_w_f64`, `byn_w_f32`, `byn_fp_w_digits`, `byn_float_parse`)
 * against libc (`snprintf`, `strtod`) on shortest formatting, fixed `digits:`, and short/19+/800-digit/100KB parsing.
 * Build & run via `sh bench/float/run.sh`. */
#define _POSIX_C_SOURCE 200809L
#include "../../runtime/bayan-rt.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec;
}

static uint64_t f64_bits(double v) {
    uint64_t b = 0;
    memcpy(&b, &v, sizeof(b));
    return b;
}

static volatile uint64_t sink = 0;

static void report_row(const char* name, double ns_bayan, double ns_libc, uint64_t iters) {
    double ratio = ns_libc > 0.0 ? ns_bayan / ns_libc : 0.0;
    printf("%-24s %10.1f %10.1f %8.2fx  (n=%llu)\n",
           name, ns_bayan, ns_libc, ratio, (unsigned long long)iters);
}

int main(void) {
    static const double f64_vals[] = {
        0.0, -0.0, 1.0, -1.0, 0.1, 0.3, 3.141592653589793, 1.2345678901234567e12,
        1e-7, 1e20, 2.2250738585072014e-308, 1.7976931348623157e308, 5e-324, 12345.6789, 0.000123456789
    };
    static const float f32_vals[] = {
        0.0f, -0.0f, 1.0f, 0.1f, 3.1415927f, 1.234567e6f, 1e-6f, 1e20f, 1.1754944e-38f, 3.4028235e38f, 1.4e-45f
    };
    static const char* short_strs[] = {
        "0", "1", "-42.5", "0.1", "3.14159", "123.456", "1e-5", "2.5e10"
    };
    static const char* long19_strs[] = {
        "3.14159265358979323846", "1.2345678901234567890123e-12",
        "9.007199254740993e15", "2.2250738585072011e-308", "1.7976931348623157e308"
    };

    char d800[820];
    d800[0] = '1'; d800[1] = '.';
    for (int i = 0; i < 800; i++) d800[2 + i] = (char)('0' + ((i * 7 + 3) % 10));
    d800[802] = '\0';
    byn_str s800 = { (const uint8_t*)d800, 802 };

    size_t n100k = 100012;
    char* d100k = (char*)malloc(n100k + 1);
    if (!d100k) return 2;
    d100k[0] = '0'; d100k[1] = '.';
    memset(d100k + 2, '0', 100000);
    memcpy(d100k + 100002, "1e100000", 9);
    byn_str s100k = { (const uint8_t*)d100k, 100010 };

    uint8_t buf[256];
    char cbuf[256];
    uint64_t acc = 0;

    printf("%-24s %10s %10s %9s\n", "benchmark", "bayan ns", "libc ns", "ratio");
    printf("%-24s %10s %10s %9s\n", "------------------------", "----------", "----------", "---------");

    /* 1. Shortest f64 */
    {
        uint64_t N = 300000;
        size_t M = sizeof(f64_vals) / sizeof(f64_vals[0]);
        double t0 = now_ns();
        for (uint64_t i = 0; i < N; i++) {
            byn_writer w = { buf, sizeof(buf), 0, BYN_WRITE_TRUNCATE, NULL };
            byn_w_f64(&w, f64_vals[i % M]);
            acc += (uint64_t)w.len;
        }
        double t1 = now_ns();
        for (uint64_t i = 0; i < N; i++) {
            acc += (uint64_t)snprintf(cbuf, sizeof(cbuf), "%.17g", f64_vals[i % M]);
        }
        double t2 = now_ns();
        report_row("fmt_f64_shortest", (t1 - t0) / (double)N, (t2 - t1) / (double)N, N);
    }

    /* 2. Shortest f32 */
    {
        uint64_t N = 300000;
        size_t M = sizeof(f32_vals) / sizeof(f32_vals[0]);
        double t0 = now_ns();
        for (uint64_t i = 0; i < N; i++) {
            byn_writer w = { buf, sizeof(buf), 0, BYN_WRITE_TRUNCATE, NULL };
            byn_w_f32(&w, f32_vals[i % M]);
            acc += (uint64_t)w.len;
        }
        double t1 = now_ns();
        for (uint64_t i = 0; i < N; i++) {
            acc += (uint64_t)snprintf(cbuf, sizeof(cbuf), "%.9g", (double)f32_vals[i % M]);
        }
        double t2 = now_ns();
        report_row("fmt_f32_shortest", (t1 - t0) / (double)N, (t2 - t1) / (double)N, N);
    }

    /* 3. Fixed digits: 2 */
    {
        uint64_t N = 200000;
        double v = 12345.6789;
        uint64_t b = f64_bits(v);
        double t0 = now_ns();
        for (uint64_t i = 0; i < N; i++) {
            byn_writer w = { buf, sizeof(buf), 0, BYN_WRITE_TRUNCATE, NULL };
            byn_fp_w_digits(&w, b, false, 2);
            acc += (uint64_t)w.len;
        }
        double t1 = now_ns();
        for (uint64_t i = 0; i < N; i++) {
            acc += (uint64_t)snprintf(cbuf, sizeof(cbuf), "%.2f", v);
        }
        double t2 = now_ns();
        report_row("fmt_f64_digits2", (t1 - t0) / (double)N, (t2 - t1) / (double)N, N);
    }

    /* 4. Fixed digits: 10 */
    {
        uint64_t N = 200000;
        double v = 3.141592653589793;
        uint64_t b = f64_bits(v);
        double t0 = now_ns();
        for (uint64_t i = 0; i < N; i++) {
            byn_writer w = { buf, sizeof(buf), 0, BYN_WRITE_TRUNCATE, NULL };
            byn_fp_w_digits(&w, b, false, 10);
            acc += (uint64_t)w.len;
        }
        double t1 = now_ns();
        for (uint64_t i = 0; i < N; i++) {
            acc += (uint64_t)snprintf(cbuf, sizeof(cbuf), "%.10f", v);
        }
        double t2 = now_ns();
        report_row("fmt_f64_digits10", (t1 - t0) / (double)N, (t2 - t1) / (double)N, N);
    }

    /* 5. Exact path {1e20, digits: 2} */
    {
        uint64_t N = 100000;
        double v = 1e20;
        uint64_t b = f64_bits(v);
        double t0 = now_ns();
        for (uint64_t i = 0; i < N; i++) {
            byn_writer w = { buf, sizeof(buf), 0, BYN_WRITE_TRUNCATE, NULL };
            byn_fp_w_digits(&w, b, false, 2);
            acc += (uint64_t)w.len;
        }
        double t1 = now_ns();
        for (uint64_t i = 0; i < N; i++) {
            acc += (uint64_t)snprintf(cbuf, sizeof(cbuf), "%.2f", v);
        }
        double t2 = now_ns();
        report_row("fmt_f64_1e20_digits2", (t1 - t0) / (double)N, (t2 - t1) / (double)N, N);
    }

    /* 6. Parse short */
    {
        uint64_t N = 500000;
        size_t M = sizeof(short_strs) / sizeof(short_strs[0]);
        byn_str bstrs[8];
        for (size_t i = 0; i < M; i++) {
            bstrs[i].ptr = (const uint8_t*)short_strs[i];
            bstrs[i].len = (int64_t)strlen(short_strs[i]);
        }
        double out = 0.0;
        double t0 = now_ns();
        for (uint64_t i = 0; i < N; i++) {
            if (byn_float_parse(bstrs[i % M], false, &out)) acc += f64_bits(out);
        }
        double t1 = now_ns();
        for (uint64_t i = 0; i < N; i++) {
            char* end = NULL;
            out = strtod(short_strs[i % M], &end);
            acc += f64_bits(out);
        }
        double t2 = now_ns();
        report_row("parse_f64_short", (t1 - t0) / (double)N, (t2 - t1) / (double)N, N);
    }

    /* 7. Parse 19+ digits */
    {
        uint64_t N = 300000;
        size_t M = sizeof(long19_strs) / sizeof(long19_strs[0]);
        byn_str bstrs[5];
        for (size_t i = 0; i < M; i++) {
            bstrs[i].ptr = (const uint8_t*)long19_strs[i];
            bstrs[i].len = (int64_t)strlen(long19_strs[i]);
        }
        double out = 0.0;
        double t0 = now_ns();
        for (uint64_t i = 0; i < N; i++) {
            if (byn_float_parse(bstrs[i % M], false, &out)) acc += f64_bits(out);
        }
        double t1 = now_ns();
        for (uint64_t i = 0; i < N; i++) {
            char* end = NULL;
            out = strtod(long19_strs[i % M], &end);
            acc += f64_bits(out);
        }
        double t2 = now_ns();
        report_row("parse_f64_19plus", (t1 - t0) / (double)N, (t2 - t1) / (double)N, N);
    }

    /* 8. Parse 800-digit input */
    {
        uint64_t N = 10000;
        double out = 0.0;
        double t0 = now_ns();
        for (uint64_t i = 0; i < N; i++) {
            if (byn_float_parse(s800, false, &out)) acc += f64_bits(out);
        }
        double t1 = now_ns();
        for (uint64_t i = 0; i < N; i++) {
            char* end = NULL;
            out = strtod(d800, &end);
            acc += f64_bits(out);
        }
        double t2 = now_ns();
        report_row("parse_f64_800digit", (t1 - t0) / (double)N, (t2 - t1) / (double)N, N);
    }

    /* 9. Worst-case 100KB long-input parse */
    {
        uint64_t N = 200;
        double out = 0.0;
        double worst_b = 0.0, worst_c = 0.0;
        for (uint64_t i = 0; i < N; i++) {
            double a = now_ns();
            if (byn_float_parse(s100k, false, &out)) acc += f64_bits(out);
            double d = now_ns() - a;
            if (d > worst_b) worst_b = d;
        }
        for (uint64_t i = 0; i < N; i++) {
            char* end = NULL;
            double a = now_ns();
            out = strtod(d100k, &end);
            acc += f64_bits(out);
            double d = now_ns() - a;
            if (d > worst_c) worst_c = d;
        }
        report_row("parse_f64_100k_worst", worst_b, worst_c, N);
    }

    sink = acc;
    free(d100k);
    return 0;
}
