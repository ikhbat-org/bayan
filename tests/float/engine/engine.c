/* Float engine checks (docs/float.md F2): the runtime's engine (byn_fp_*, runtime/bayan-rt.c) called directly, before
 * F3 routes Bayān's formatting and tryParse to it. Includes bayan-rt.c for its static functions; build it alone
 * (tests/float/engine.sh does, also with -DBYN_FP_PORTABLE_MUL).
 *   engine unit                 self-checks: wide multiply, uscale against the exact product at every table entry, every
 *                               caller's power of ten inside the table, the shortest buffer bound, boundary texts
 *   engine logs                 `log10pow2 x v`, `log2pow10 x v`, `skewed x v` over every exponent the engine reaches
 *                               (engine.sh compares them with bc)
 *   engine ivy FILE             fixed-width vectors (corpus/fpfmt-fixed.tsv): fast path for n <= 18, decimal buffer for all n
 *   engine digits-cases         stdin `<f64|f32> <bits>` → `<type> <bits> <neg> <mant> <e2> <n>` per n of the F1.6 list
 *   engine digits-check         stdin `<type> <bits> <n> <text>` (from bc): byn_fp_w_digits_by's text must equal it
 *   engine digits-diff N SEED   fast vs exact `digits:` differential: random bits and stdin `<type> <bits>` lines
 *   engine f32 LO HI            every f32 with bits in [LO, HI): format, parse back bit for bit, no shorter text parses back
 * Prints `<check>: <diffs> diffs / <checks> checks` per check and the first differences; exits 1 on any difference. */
#include "../../../runtime/bayan-rt.c"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int64_t shown;

static void diff(const char* fmt, const char* a, const char* b, const char* c) {
    if (shown++ < 10) {
        printf(fmt, a, b, c);
        printf("\n");
    }
}

static int report(const char* name, int64_t diffs, int64_t checks) {
    printf("%s: %lld diffs / %lld checks\n", name, (long long)diffs, (long long)checks);
    return diffs != 0;
}

static uint64_t sm_state;
static uint64_t splitmix64(void) {
    uint64_t z = (sm_state += 0x9E3779B97F4A7C15u);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9u;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBu;
    return z ^ (z >> 31);
}

static uint8_t text_buf[1 << 16];
static byn_writer text_writer(void) {
    byn_writer w = {text_buf, sizeof text_buf, 0, BYN_WRITE_STRICT, "engine.c", 0, NULL};
    return w;
}

static const char* text_of(byn_writer* w) {
    text_buf[w->len] = 0;
    return (const char*)text_buf;
}

static const char* short_text(uint64_t bits, bool single) {
    byn_writer w = text_writer();
    byn_fp_w_short(&w, bits, single);
    return text_of(&w);
}

static const char* digits_text(uint64_t bits, bool single, int64_t n, bool exact) {
    byn_writer w = text_writer();
    byn_fp_w_digits_by(&w, bits, single, n, exact);
    return text_of(&w);
}

static uint64_t parse_bits(const char* s, bool single) {
    byn_str t = {(const uint8_t*)s, (int64_t)strlen(s)};
    return byn_fp_parse_bits(t, single ? &byn_fp_f32 : &byn_fp_f64, false);
}

static uint64_t bits_of_f64(double v) {
    uint64_t b;
    memcpy(&b, &v, sizeof b);
    return b;
}

static char hex[3][32];
static const char* hx(int slot, uint64_t v) {
    snprintf(hex[slot], sizeof hex[slot], "%016llx", (unsigned long long)v);
    return hex[slot];
}

/* ── unit ── */

#if defined(__SIZEOF_INT128__)
typedef unsigned __int128 u128;
#endif

static int unit_mul(void) {
#if defined(__SIZEOF_INT128__)
    int64_t bad = 0, n = 0;
    uint64_t edge[] = {0, 1, 2, 0xFFFFFFFFu, 0x100000000u, UINT64_MAX, UINT64_MAX - 1, (uint64_t)1 << 63};
    for (int i = 0; i < 8; i++)
        for (int j = 0; j < 8; j++) {
            uint64_t lo, hi = byn_fp_mul64(edge[i], edge[j], &lo);
            u128 p = (u128)edge[i] * edge[j];
            n++;
            if (hi != (uint64_t)(p >> 64) || lo != (uint64_t)p) bad++, diff("mul64 %s * %s", hx(0, edge[i]), hx(1, edge[j]), "");
        }
    for (int i = 0; i < 1000000; i++) {
        uint64_t x = splitmix64(), y = splitmix64(), lo, hi = byn_fp_mul64(x, y, &lo);
        u128 p = (u128)x * y;
        n++;
        if (hi != (uint64_t)(p >> 64) || lo != (uint64_t)p) bad++, diff("mul64 %s * %s", hx(0, x), hx(1, y), "");
    }
    return report("mul64", bad, n);
#else
    printf("mul64: skipped (no 128-bit integer to check against)\n");
    return 0;
#endif
}

/* uscale(x, c) against the exact product P = x · (pmHi · 2^64 − pmLo): floor(P / 2^(128 + s)), sticky when anything
 * below is nonzero. uscale skips the low word of x · pmLo and reads a middle word of 0 or 1 as no remainder: pm is
 * 10^p rounded up, so such a P is x · 10^p (scaled) plus the table's rounding, an exact value. Those cases may differ
 * from P in the sticky bit only; they are counted, any other difference fails. */
static int unit_uscale(void) {
#if defined(__SIZEOF_INT128__)
    int64_t bad = 0, n = 0, edge = 0;
    for (int p = BYN_POW10_MIN; p <= BYN_POW10_MAX; p++) {
        uint64_t hi_w = byn_pow10_tab[p - BYN_POW10_MIN][0], lo_w = byn_pow10_tab[p - BYN_POW10_MIN][1];
        for (int k = 0; k < 2000; k++) {
            uint64_t x = splitmix64() | (uint64_t)1 << 63;
            int s = k < 64 ? k : (int)(splitmix64() % 64);
            if (k == 64) x = (uint64_t)1 << 63;
            if (k == 65) x = UINT64_MAX;
            byn_fp_scaler c = {hi_w, lo_w, s};
            byn_fp_unrounded got = byn_fp_uscale(x, c);
            /* P = A·2^64 − B, A = x·hi_w (128 bits), B = x·lo_w (128 bits): P as (p2, p1, p0) words */
            u128 a = (u128)x * hi_w, b = (u128)x * lo_w;
            uint64_t a1 = (uint64_t)(a >> 64), a0 = (uint64_t)a, b1 = (uint64_t)(b >> 64), b0 = (uint64_t)b;
            uint64_t p0 = 0 - b0, borrow0 = b0 != 0;
            uint64_t p1 = a0 - b1 - borrow0;
            uint64_t borrow1 = (u128)a0 < (u128)b1 + borrow0;
            uint64_t p2 = a1 - borrow1;
            uint64_t want = p2 >> s | (uint64_t)((s > 0 && (p2 & (((uint64_t)1 << s) - 1)) != 0) || p1 != 0 || p0 != 0);
            n++;
            uint64_t middle = a0 - b1;
            if (got != want) {
                if (getenv("SHOW_EDGE"))
                    printf("edge p=%d s=%d x=%s got=%s want=%s middle=%llu\n", p, s, hx(0, x), hx(1, got), hx(2, want),
                           (unsigned long long)middle);
                if ((got ^ want) == 1 && middle <= 1) edge++;
                else {
                    char ps[16];
                    snprintf(ps, sizeof ps, "%d/%d", p, s);
                    bad++, diff("uscale x=%s p/s=%s got %s", hx(0, x), ps, hx(1, got));
                }
            }
        }
    }
    printf("uscale: %lld cases where the middle word is 0 or 1 (sticky bit only, allowed)\n", (long long)edge);
    return report("uscale", bad, n);
#else
    printf("uscale: skipped (no 128-bit integer to check against)\n");
    return 0;
#endif
}

/* Every caller's p: shortest and fixed width over every exponent and leading-bit count, f64 and f32, and parsing at
 * its clamps. The debug build's prescale panics outside the table, so reaching the end is the check. */
static int unit_range(void) {
    int64_t n = 0;
    for (int single = 0; single <= 1; single++) {
        const byn_fp_kind* k = single ? &byn_fp_f32 : &byn_fp_f64;
        int fields = (1 << k->exp_bits) - 1;
        for (int field = 0; field < fields; field++) {
            for (int lead = 0; lead <= (field == 0 ? k->mant_bits - 1 : 0); lead++) {
                uint64_t mant = field == 0 ? (uint64_t)1 << lead : (uint64_t)1 << k->mant_bits;
                for (int variant = 0; variant < 2; variant++) {
                    uint64_t m0 = variant == 0 ? mant : mant | (mant - 1);
                    int exp = (field == 0 ? 1 : field) + k->bias;
                    int s = 64 - byn_fp_len64(m0), p;
                    byn_fp_short(m0 << s, exp - s - k->mant_bits, k, &p);
                    for (int nd = 1; nd <= 18; nd++) byn_fp_fixed_width(m0 << s, exp - s - k->mant_bits, nd, 0, false, &p);
                    n++;
                }
            }
        }
        int pmin = single ? -70 : -345, pmax = single ? 40 : 310;
        uint64_t ds[] = {1, 9, 1234567890123456789u, 9999999999999999999u};
        for (int i = 0; i < 4; i++) {
            byn_fp_parse_short(ds[i], pmin, 0, k);
            byn_fp_parse_short(ds[i], pmax, 0, k);
            n += 2;
        }
    }
    /* `digits:` fast path: sig <= 18 with any exponent; digits from 0 to 18 */
    for (int single = 0; single <= 1; single++) {
        uint64_t top = single ? 0x7F800000u : 0x7FF0000000000000u, step = single ? 0x00800000u : 0x0010000000000000u;
        for (uint64_t b = 1; b < top; b += step)
            for (int64_t d = 0; d <= 18; d++) {
                digits_text(b, single, d, false);
                n++;
            }
    }
    return report("range", 0, n);
}

/* The shortest text is at most BYN_FP_SHORT_MAX bytes, and the two longest forms reach it. */
static int unit_buffer(void) {
    int64_t bad = 0, n = 0;
    size_t longest = 0, longest_exp = 0;
    for (int i = 0; i < 2000000; i++) {
        uint64_t b = splitmix64();
        if (i % 4 == 1) b = (b & 0x800FFFFFFFFFFFFFu) | (uint64_t)(splitmix64() % 3 == 0 ? 0x001 : 0x3EB + splitmix64() % 30) << 52;
        bool single = i % 2 == 1;
        if (single) b &= 0xFFFFFFFFu;
        size_t len = strlen(short_text(b, single));
        if (len > longest) longest = len;
        if (strchr((const char*)text_buf, 'e') && len > longest_exp) longest_exp = len;
        n++;
        if (len > BYN_FP_SHORT_MAX) bad++, diff("buffer %s: %s", hx(0, b), short_text(b, single), "");
    }
    const char* t = short_text(0xbee4f8b588e368f2u, false);
    n++;
    if (strcmp(t, "-0.000010000000000000003") != 0 || strlen(t) != BYN_FP_SHORT_MAX) bad++, diff("buffer fixed: %s", t, "", "");
    n++;
    if (longest_exp != BYN_FP_SHORT_MAX) bad++, diff("buffer: no exponential text reached the reservation", "", "", "");
    printf("buffer: longest random text %zu bytes (exponential %zu); reservation %d\n", longest, longest_exp, BYN_FP_SHORT_MAX);
    return report("buffer", bad, n);
}

/* Texts the handoff (F1.6 boundary list, F-R1 defaults) and the F0 contract snapshot name. The input is a decimal read
 * by the engine's parse, or `0x` and the bits. */
static int unit_texts(void) {
    struct {
        const char* in;
        int single;
        int64_t digits; /* -1: shortest; -2: byn_fp_w_digits with 2 (the routed entry point, revision 0030) */
        const char* want;
    } cases[] = {
        {"0", 0, -1, "0"},
        {"-0", 0, -1, "-0"},
        {"1", 0, -1, "1"},
        {"0x7FF8000000000000", 0, -1, "nan"},
        {"0x7FF0000000000000", 0, -1, "inf"},
        {"0xFFF0000000000000", 0, -1, "-inf"},
        {"1e-5", 0, -1, "0.00001"},
        {"9.999999999999999e-6", 0, -1, "9.999999999999999e-6"},
        {"1e15", 0, -1, "1e15"},
        {"999999999999999.9", 0, -1, "999999999999999.9"},
        {"1e20", 0, -1, "1e20"},
        {"0.1", 0, -1, "0.1"},
        {"0.30000000000000004", 0, -1, "0.30000000000000004"},
        {"123456789012345", 0, -1, "123456789012345"},
        {"5e-324", 0, -1, "5e-324"},
        {"1.7976931348623157e308", 0, -1, "1.7976931348623157e308"},
        {"0x3E70000000000000", 0, -1, "5.960464477539063e-8"}, /* F1-1: 2^-24; ...062e-8 reads as the next double down */
        {"0xbee4f8b588e368f2", 0, -1, "-0.000010000000000000003"},
        {"-0", 1, -1, "-0"},
        {"1", 1, -1, "1"},
        {"1e-5", 1, -1, "0.00001"},
        {"1e15", 1, -1, "1e15"},
        {"1e20", 1, -1, "1e20"},
        {"0.1", 1, -1, "0.1"},
        {"16777216", 1, -1, "16777216"},
        {"3.4028235e38", 1, -1, "3.4028235e38"},
        {"1e-45", 1, -1, "1e-45"},
        {"0x15ae43fd", 1, -1, "7.038531e-26"}, /* F1-2 */
        {"0.6", 0, 0, "1"},
        {"0.5", 0, 0, "0"},
        {"1.5", 0, 0, "2"},
        {"2.5", 0, 0, "2"},
        {"-0.5", 0, 0, "-0"},
        {"0.006", 0, 2, "0.01"},
        {"0.004", 0, 2, "0.00"},
        {"9.99", 0, 1, "10.0"},
        {"0.96", 0, 1, "1.0"},
        {"99.96", 0, 1, "100.0"},
        {"0.15", 0, 1, "0.1"}, /* F1-4 */
        {"2.55", 0, 1, "2.5"}, /* F1-4 */
        {"0.125", 0, 2, "0.12"},
        {"0.375", 0, 2, "0.38"},
        {"-0.001", 0, 2, "-0.00"},
        {"-0", 0, 2, "-0.00"},
        {"0", 0, 3, "0.000"},
        {"1e20", 0, 2, "100000000000000000000.00"},
        {"1e20", 1, -2, "100000002004087734272.00"}, /* F1-5, 0030 items 2 and 7: fixed, from the f32's own value */
        {"0.125", 0, -2, "0.12"},
        {"1e15", 0, -2, "1000000000000000.00"},
        {"0x7FF8000000000000", 0, -2, "nan"},
        {"0xFFF0000000000000", 0, -2, "-inf"},
    };
    int64_t bad = 0, n = 0;
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        bool single = cases[i].single != 0;
        uint64_t bits = strncmp(cases[i].in, "0x", 2) == 0 ? strtoull(cases[i].in + 2, NULL, 16) : parse_bits(cases[i].in, single);
        const char* got;
        if (cases[i].digits == -1) got = short_text(bits, single);
        else if (cases[i].digits == -2) {
            byn_writer w = text_writer();
            byn_fp_w_digits(&w, bits, single, 2);
            got = text_of(&w);
        } else got = digits_text(bits, single, cases[i].digits, false);
        n++;
        if (strcmp(got, cases[i].want) != 0) {
            char what[64];
            snprintf(what, sizeof what, "%s%s n=%lld", cases[i].in, single ? "f" : "", (long long)cases[i].digits);
            bad++, diff("text %s: got %s, want %s", what, got, cases[i].want);
        }
    }
    return report("texts", bad, n);
}

/* Bits that read back: tryParse of every text above and of a few named inputs. */
static int unit_parse(void) {
    struct {
        const char* text;
        int single;
        uint64_t bits;
    } cases[] = {
        {"0", 0, 0},
        {"-0", 0, 0x8000000000000000u},
        {"0e99999999999999999999", 0, 0},
        {"1e99999999999999999999", 0, 0x7FF0000000000000u},
        {"-1e-400", 0, 0x8000000000000000u},
        {"1e-99999999999999999999", 0, 0},
        {"2.2250738585072011e-308", 0, 0x000FFFFFFFFFFFFFu},
        {"2.2250738585072012e-308", 0, 0x0010000000000000u},
        {"9007199254740993", 0, 0x4340000000000000u},
        {"1e23", 0, 0x44B52D02C7E14AF6u},
        {"16777217.000000001", 1, 0x4B800001u},
        {"7.038531e-26", 1, 0x15AE43FDu},
        {"1.00000005960464477550", 1, 0x3F800001u},
        {"00", 0, 0},
        {"01.5", 0, 0x3FF8000000000000u},
    };
    int64_t bad = 0, n = 0;
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        uint64_t got = parse_bits(cases[i].text, cases[i].single);
        n++;
        if (got != cases[i].bits) bad++, diff("parse %s: got %s, want %s", cases[i].text, hx(0, got), hx(1, cases[i].bits));
        uint64_t slow = byn_fp_parse_bits((byn_str){(const uint8_t*)cases[i].text, (int64_t)strlen(cases[i].text)},
                                          cases[i].single ? &byn_fp_f32 : &byn_fp_f64, true);
        n++;
        if (slow != cases[i].bits) bad++, diff("parse (decimal) %s: got %s, want %s", cases[i].text, hx(0, slow), hx(1, cases[i].bits));
    }
    /* the fast path and the decimal buffer agree on random short decimals and on random bits' texts */
    for (int i = 0; i < 300000; i++) {
        char s[64];
        bool single = i % 3 == 0;
        if (i % 2 == 0) {
            uint64_t d = splitmix64() % 10000000000000000000u;
            int e = (int)(splitmix64() % (single ? 110 : 660)) - (single ? 70 : 345);
            snprintf(s, sizeof s, "%llue%d", (unsigned long long)d, e);
        } else {
            uint64_t b = splitmix64();
            if (single) b &= 0x7FFFFFFFu;
            else b &= 0x7FFFFFFFFFFFFFFFu;
            if ((single ? b >> 23 : b >> 52) == (single ? 0xFFu : 0x7FFu)) continue;
            snprintf(s, sizeof s, "%s", short_text(b, single));
            n++;
            if (parse_bits(s, single) != b) bad++, diff("roundtrip %s: %s", hx(0, b), s, "");
        }
        byn_str t = {(const uint8_t*)s, (int64_t)strlen(s)};
        const byn_fp_kind* k = single ? &byn_fp_f32 : &byn_fp_f64;
        n++;
        if (byn_fp_parse_bits(t, k, false) != byn_fp_parse_bits(t, k, true)) bad++, diff("parse fast vs decimal %s", s, "", "");
    }
    /* the grammar: rejections */
    const char* reject[] = {"", "-", ".", "1e", "1e+", "1e-", ".5", "5.", "+1", " 1", "1 ", "inf", "nan", "0x1p0", "1_0", "1.0\x00"};
    for (size_t i = 0; i < sizeof reject / sizeof reject[0]; i++) {
        double v;
        byn_str t = {(const uint8_t*)reject[i], (int64_t)(i == sizeof reject / sizeof reject[0] - 1 ? 4 : strlen(reject[i]))};
        n++;
        if (byn_fp_parse(t, false, &v)) bad++, diff("reject %s accepted", reject[i], "", "");
    }
    return report("parse", bad, n);
}

/* ── logs: exponents the engine reaches. Shortest: e + z over f64 and f32 (subnormals included), fixed width: e + 63,
 * prescale: every p in the table. */
static void logs(void) {
    for (int x = -1200; x <= 1100; x++) printf("log10pow2 %d %d\n", x, byn_fp_log10_pow2(x));
    for (int x = BYN_POW10_MIN; x <= BYN_POW10_MAX; x++) printf("log2pow10 %d %d\n", x, byn_fp_log2_pow10(x));
    for (int x = -1100; x <= 1100; x++) printf("skewed %d %d\n", x, byn_fp_skewed(x));
}

/* ── ivy: fixed-width vectors */
static bool parse_hexfloat(const char* s, uint64_t* bits) {
    /* 0x1.hhhh p±e: value = M · 2^E, M the hex digits as an integer */
    if (strncmp(s, "0x", 2) != 0) return false;
    s += 2;
    uint64_t m = 0;
    int frac = 0, e = 0, sign = 1;
    bool dot = false;
    for (; *s && *s != 'p'; s++) {
        if (*s == '.') {
            dot = true;
            continue;
        }
        int v = *s >= 'a' ? *s - 'a' + 10 : *s >= 'A' ? *s - 'A' + 10 : *s - '0';
        m = m << 4 | (uint64_t)v;
        if (dot) frac += 4;
    }
    if (*s != 'p') return false;
    s++;
    if (*s == '-') sign = -1, s++;
    else if (*s == '+') s++;
    for (; *s; s++) e = e * 10 + (*s - '0');
    int e2 = sign * e - frac; /* value = m · 2^e2 */
    /* normalize to f64: 53-bit mantissa */
    int len = byn_fp_len64(m);
    if (len > 53) return false;
    m <<= 53 - len;
    e2 -= 53 - len;
    int field = e2 + 1075; /* value = m · 2^e2 with m in [2^52, 2^53) */
    if (field <= 0) {
        int sh = 1 - field;
        if (sh > 63 || (m & (((uint64_t)1 << sh) - 1)) != 0) return false;
        *bits = m >> sh;
        return true;
    }
    if (field >= 0x7FF) return false;
    *bits = (uint64_t)field << 52 | (m & (((uint64_t)1 << 52) - 1));
    return true;
}

static int ivy(const char* file) {
    FILE* f = fopen(file, "r");
    if (!f) {
        printf("ivy: cannot open %s\n", file);
        return 1;
    }
    char line[256], hf[64];
    int64_t bad = 0, n = 0;
    while (fgets(line, sizeof line, f)) {
        if (line[0] == '#') continue;
        int nd;
        unsigned long long want_d;
        int want_p;
        if (sscanf(line, "%63s %d %llu %d", hf, &nd, &want_d, &want_p) != 4) continue;
        uint64_t bits;
        if (!parse_hexfloat(hf, &bits)) {
            bad++, diff("ivy: unreadable %s", hf, "", "");
            continue;
        }
        byn_fp_parts parts;
        byn_fp_split(bits, &byn_fp_f64, &parts);
        int s = 64 - byn_fp_len64(parts.mant);
        char what[64];
        snprintf(what, sizeof what, "%s n=%d", hf, nd);
        if (nd <= 18) {
            int p;
            uint64_t d = byn_fp_fixed_width(parts.mant << s, parts.exp - s - 52, nd, 0, false, &p);
            n++;
            if (d != want_d || -p != want_p) {
                char got[64];
                snprintf(got, sizeof got, "%llue%d", (unsigned long long)d, -p);
                bad++, diff("ivy fast %s: got %s", what, got, "");
            }
        }
        /* the decimal buffer: n significant digits, ties to even */
        byn_fp_dec a;
        a.neg = false;
        a.trunc = false;
        byn_fp_dec_assign(&a, parts.mant);
        byn_fp_dec_shift(&a, parts.exp - 52);
        byn_fp_dec_round(&a, nd, true);
        unsigned long long d = 0;
        for (int i = 0; i < nd; i++) d = d * 10 + (unsigned long long)(i < a.nd ? a.d[i] - '0' : 0);
        int p = a.dp - nd;
        n++;
        if (d != want_d || p != want_p) {
            char got[64];
            snprintf(got, sizeof got, "%llue%d", d, p);
            bad++, diff("ivy decimal %s: got %s", what, got, "");
        }
    }
    fclose(f);
    return report("ivy", bad, n);
}

/* ── digits: the F1.6 list of n */
static const int64_t digit_counts[] = {0, 1, 2, 17, 18, 19, 50, 1074, 1075};

static int digits_cases(void) {
    char type[8], hb[32];
    while (scanf("%7s %31s", type, hb) == 2) {
        bool single = strcmp(type, "f32") == 0;
        uint64_t bits = strtoull(hb, NULL, 16);
        byn_fp_parts parts;
        if (!byn_fp_split(bits, single ? &byn_fp_f32 : &byn_fp_f64, &parts)) continue;
        int mb = single ? 23 : 52;
        for (size_t i = 0; i < sizeof digit_counts / sizeof digit_counts[0]; i++)
            printf("%s %s %d %llu %d %lld\n", type, hb, parts.neg, (unsigned long long)parts.mant, parts.exp - mb,
                   (long long)digit_counts[i]);
    }
    return 0;
}

static char want_buf[1 << 16];
static int digits_check(void) {
    char type[8], hb[32];
    long long nd;
    int64_t bad = 0, n = 0;
    while (scanf("%7s %31s %lld %65535s", type, hb, &nd, want_buf) == 4) {
        bool single = strcmp(type, "f32") == 0;
        uint64_t bits = strtoull(hb, NULL, 16);
        const char* got = digits_text(bits, single, nd, false);
        n++;
        if (strcmp(got, want_buf) != 0) {
            char what[64];
            snprintf(what, sizeof what, "%s %s n=%lld", type, hb, nd);
            bad++, diff("digits %s: got %s, want %s", what, got, want_buf);
        }
    }
    return report("digits", bad, n);
}

static int64_t dd_bad, dd_n;
static void digits_diff_one(uint64_t bits, bool single) {
    const byn_fp_kind* k = single ? &byn_fp_f32 : &byn_fp_f64;
    byn_fp_parts parts;
    if (!byn_fp_split(bits, k, &parts)) return;
    static char fast[1 << 12];
    for (int64_t d = 0; d <= 40; d++) {
        /* only where the fast path applies */
        int64_t sig = parts.exp >= 0 ? 1 + byn_fp_log10_pow2(1 + parts.exp) + d : 1 + d - byn_fp_log10_pow2(-parts.exp);
        if (sig > 18) break;
        snprintf(fast, sizeof fast, "%s", digits_text(bits, single, d, false));
        const char* exact = digits_text(bits, single, d, true);
        dd_n++;
        if (strcmp(fast, exact) != 0) {
            char what[64];
            snprintf(what, sizeof what, "%s %s n=%lld", single ? "f32" : "f64", hx(0, bits), (long long)d);
            dd_bad++, diff("digits-diff %s: fast %s, exact %s", what, fast, exact);
        }
    }
}

static int digits_diff(long long count, unsigned long long seed) {
    sm_state = seed;
    char type[8], hb[32];
    while (scanf("%7s %31s", type, hb) == 2) digits_diff_one(strtoull(hb, NULL, 16), strcmp(type, "f32") == 0);
    for (long long i = 0; i < count; i++) {
        bool single = i % 2 == 1;
        uint64_t b = splitmix64();
        /* half of them near 1: where n reaches far before the fast path ends */
        if (i % 4 < 2) b = single ? (b & 0x807FFFFFu) | (uint32_t)(100 + splitmix64() % 60) << 23
                                 : (b & 0x800FFFFFFFFFFFFFu) | (uint64_t)(990 + splitmix64() % 70) << 52;
        if (single) b &= 0xFFFFFFFFu;
        digits_diff_one(b, single);
    }
    return report("digits-diff", dd_bad, dd_n);
}

/* ── f32: every bit pattern in a range */
static int f32_range(uint64_t lo, uint64_t hi) {
    int64_t bad = 0, n = 0;
    char text[64], shorter[64];
    for (uint64_t b = lo; b < hi; b++) {
        if ((b >> 23 & 0xFF) == 0xFF) continue;
        snprintf(text, sizeof text, "%s", short_text(b, true));
        n++;
        if (parse_bits(text, true) != b) {
            bad++, diff("f32 %s: %s does not read back", hx(0, b), text, "");
            continue;
        }
        /* shortest: the digits one shorter, rounded down and up, must not read back */
        byn_fp_parts parts;
        byn_fp_split(b, &byn_fp_f32, &parts);
        if (parts.mant == 0) continue;
        int s = 64 - byn_fp_len64(parts.mant), p;
        uint64_t d = byn_fp_short(parts.mant << s, parts.exp - s - 23, &byn_fp_f32, &p);
        while (d % 10 == 0) d /= 10, p++;
        if (d < 10) continue;
        for (int up = 0; up <= 1; up++) {
            uint64_t c = d / 10 + (uint64_t)up;
            snprintf(shorter, sizeof shorter, "%s%llue%d", parts.neg ? "-" : "", (unsigned long long)c, p + 1);
            if (parse_bits(shorter, true) == b) {
                bad++, diff("f32 %s: %s is shorter than %s", hx(0, b), shorter, text);
                break;
            }
        }
    }
    return report("f32", bad, n);
}

int main(int argc, char** argv) {
    sm_state = 1;
    const char* mode = argc > 1 ? argv[1] : "";
    if (strcmp(mode, "unit") == 0) {
        int bad = 0;
        bad |= unit_mul();
        bad |= unit_uscale();
        bad |= unit_range();
        bad |= unit_buffer();
        bad |= unit_texts();
        bad |= unit_parse();
        return bad;
    }
    if (strcmp(mode, "logs") == 0) {
        logs();
        return 0;
    }
    if (strcmp(mode, "ivy") == 0 && argc > 2) return ivy(argv[2]);
    if (strcmp(mode, "digits-cases") == 0) return digits_cases();
    if (strcmp(mode, "digits-check") == 0) return digits_check();
    if (strcmp(mode, "digits-diff") == 0 && argc > 3) return digits_diff(atoll(argv[2]), strtoull(argv[3], NULL, 10));
    if (strcmp(mode, "f32") == 0 && argc > 3) return f32_range(strtoull(argv[2], NULL, 0), strtoull(argv[3], NULL, 0));
    fprintf(stderr, "usage: engine unit|logs|ivy FILE|digits-cases|digits-check|digits-diff N SEED|f32 LO HI\n");
    return 2;
}
