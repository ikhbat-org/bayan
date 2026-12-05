# Bayān float formatting and parsing handoff (lessons from Zig PR #37793)
Status: received (2026-12-03); queued as tasklist T10, not started
Release: unscheduled
Sources: the owner (Opus and Neon, after https://codeberg.org/ziglang/zig/pulls/37793)

## Notes on receipt (2026-12-03, before F0)
The handoff below is kept as received. These points in it no longer match the repo; F0 resolves each and records the result in `docs/float.md`:
- **No C# compiler or test project.** The C# compiler was removed in spec 019b (tag `csharp-final`); `dotnet` runs only in the weekly ddc job. Ground rule 6's C# exception for `gen-pow10`/`verify-pow10` and F1.4's .NET reference oracle need a replacement: a Bayān `BigInt` if `core`/`std` has one, else a decision (owner) between a small Bayān big-integer module in `tools/float/` and running the oracle inside the ddc job. Rule 6's "no throwaway big-integer library" stands until then.
- **"Base 0.3.3-dev"** is stale (`dev` is past 0.4.3); `claude/BAYAN-HARDENING.md` is `docs/handoffs/2026-11-27-hardening.md`, and its findings log is wherever plan 020 put it.
- **F0.2 "C# bootstrap compiler"** reads as the self-hosted compiler in `src/` plus the C seed `bootstrap/bayan.c`.
- **New scripts** follow decision 2026-11-28-012 (Bayān in `tools/<area>/`), which the handoff's rule 6 already matches.
- **F1 oracle (owner agreed, 2026-12-03).** Zig's std is the cross-oracle, with curated vectors (Ryu, Eisel-Lemire, Clinger, Go strconv) and the round-trip property. This replaces F1.4's .NET `double.ToString` / `double.Parse` oracle. Parse is compared bit for bit. Format is compared after normalizing both sides to (sign, digits, exponent), so Bayān's display syntax is not tested against Zig's.
- **Zig version rule (owner: "make sure we're comparing against the latest").** Zig PR 37793 ("std.fmt.float: new floating-point formatting/parsing algorithm") merged to zig master on 2026-12-02. The latest stable, 0.17.1 (2026-11-02), and the newest master build checked (0.18.0-dev.1374+ee68fbe0c, 2026-12-01) do not contain it. The oracle zig is pinned separately from the build toolchain (`.zig-version`, 0.17.0), to a master build that contains the merge commit, or to 0.18.0 once released. When F1 starts, re-check ziglang.org/download and codeberg for later float fixes, pin the newest, and record the pinned version string in F1.
- **Not covered by Zig.** Bayān's own spec tests pin tie-breaking at exact midpoints and the display policy (`-0.0`, NaN/Inf, trailing `.0`, fixed vs scientific cutoffs). Zig now uses the same algorithm family, so the published vectors are the independent anchor and shared bugs are a blind spot. Stratify the inputs: subnormal boundaries, parse inputs over 19 digits, exact 5^k midpoints, f32 double rounding. Locale check: run under `LC_NUMERIC=de_DE.UTF-8` to prove no libc float path remains.
- **Input sizes.** Per commit: about 200k f64 and 100k f32 stratified inputs (specials, min/max subnormal and normal, 2^k and 10^k ± 2 ULP, curated vectors, seeded random bits), about 1 to 3 s. Nightly and pre-merge F1 gate: exhaustive f32 (2^32 format to parse round trip) plus 10M stratified f64 against Zig.
- **F0 baseline additions.** A formatting-contract snapshot (current outputs on goldens plus a syntax matrix: `-0.0`, `1.0`, `1e-5`, `1e20`, `NaN`) so intentional changes are told apart from regressions. A libc symbol audit of the linked binary (snprintf, strtod, strtof imports) that becomes T10's zero-libc-float gate. `.rodata` and `.text` bytes tracked separately (pow10 tables). ns/op split by regime: short normal decimals vs subnormals and midpoints over 19 digits. The earlier F0 items stay (format/parse ns/op, binary size, locale).

For: the coding agent. Base: `dev`, 0.3.3-dev, revisions 0001–0024 applied. Written 2026-12-03, revised the same day after review. Runs beside current milestone work, `claude/BAYAN-HARDENING.md` and `claude/BAYAN-TOOLING.md`.

Zig merged a new float formatting and parsing engine on 2026-12-02 (codeberg.org/ziglang/zig/pulls/37793, Marc Tiehuis). It follows Russ Cox's "unrounded scaling" design:
- article: research.swtch.com/fp
- proof: research.swtch.com/fp-proof
- standalone Go reference: github.com/rsc/fpfmt
- production Go: `src/internal/strconv/uscale.go`, `pow10gen.go`, `pow10tab.go`, `math.go`, `decimal.go`

**Treat Go's `internal/strconv` as the reference implementation.** Where this handoff and that code disagree, the code wins; log the disagreement in `docs/float.md`.

This handoff applies the parts that fit Bayān. It changes no syntax and no diagnostics, and it must not change any output the spec already defines.

---

## 0. Ground rules (read first)

1. **Spec output is fixed.** SPEC §6.6 already defines float text: shortest round-trip digits, fixed notation for `1e-5 ≤ |x| < 1e15`, exponential outside it, lowercase, no `+`, no leading exponent zeros, integral values without a point, `-0`, `nan`, `inf`, `-inf`. SPEC §6.2 and revision 0015 define `f64.tryParse` / `f32.tryParse`: correctly rounded, out of range gives `±∞`. The new engine must produce exactly this. A golden diff means one engine has a bug: log it (§4), don't change the golden.
2. **No spec, grammar or diagnostic edits.** Anything user-visible goes into a **draft** revision in `docs/revisions/` marked `Status: draft`. Do not apply it. §5 lists them.
3. **Own directories.**
   - `docs/float.md`: inventory, design notes, how to run, status table.
   - `tests/float/`: corpora, exhaustive and fuzz runners, known findings.
   - `bench/float/`: benchmarks.
   - `tools/float/`: the table generator and table verifier.
   - Engine code goes in its proper library home (`core`) from the start, even if incomplete.
4. **One swap point.** Replacing the current implementation is the only change to in-flight code. It is one commit, rebased on `dev`, landed **between** milestone waves, and never edits a file the current wave is changing.
5. **Report-only CI.** New jobs are non-blocking. Existing CI must not get slower.
6. **Tooling language.** Bayān or POSIX shell. Plain C only if the engine has to live in the runtime C for now (see F2). C# only inside the existing compiler/test projects (NativeAOT-safe, no reflection). No Python, Node or Deno.
   - **Exception for the table tools:** `gen-pow10` and `verify-pow10` need arbitrary-precision integers. If F0 finds no `BigInt` in Bayān's `core`/`std`, write them in C# inside an existing test project using `System.Numerics.BigInteger`. Note in `docs/float.md` that they move to Bayān once a `BigInt` exists. Do not write a throwaway big-integer library for them.
7. **Licences.** Known: `rsc/fpfmt` is BSD-3-Clause, Go's `internal/strconv` is under Go's BSD-style licence, Zig's `std` is MIT. All permissive. Check `uscalec`'s licence before using it. Record in `docs/float.md` the exact repository, commit and licence text of everything you port from, and credit the source in each file header.
8. **Speed work must not slow v0.0.1-level paths.** No new dependency of the default build on anything external.

## 1. What to take from Zig (and what not to)

| Zig did | Bayān takes | Why |
|---|---|---|
| One primitive (`uscale`: x·2^e·10^p in "unrounded" form, with half and sticky bits) shared by shortest printing, fixed printing and parsing | **Yes** | One table, one proof, one set of tests |
| Smaller code: f64 engine 10.6 KiB in small mode (vs 30.4 KiB before) and 23.2 KiB in fast mode (vs 45.4) | **Measure, don't assume** | A full table of ~690 128-bit entries is ~10.8 KiB of `.rodata` on its own. Zig's small-mode figure uses compact tables; its fast-mode figure uses the full table. Expect a full-table engine to land nearer the fast-mode number |
| Writes into a caller buffer that must be at least `min_buffer_size`; no allocation | **Yes**, through `Display.formatInto(ref StrBuf, …)` | Already Bayān's shape. Shortest mode reserves a fixed maximum once; `digits:` reserves per call (F2.9) |
| ≤64-bit floats share a 64-bit engine; larger floats use a 128-bit engine | **Yes**, f32 and f64 share one engine, written generically over mantissa and exponent widths | f16/f80/f128 are not Bayān types; a generic engine keeps them cheap later (parked, §6) |
| Full-precision fixed output (`{d.50}` on 123.1 gives the exact binary value, not padded zeros) | **Yes**, for `{x, digits: n}` | The old Zig output was wrong. Bayān should be right from the start. Tie rule: §5, F-R1 |
| Corrected tie-to-even test expectations | **Yes**, as corpus cases | |
| Fallback for long parse inputs | **Yes**, bounded (F2.8) | Zig's old f128 parse fallback took about 1.1 ms per call (f128 can need ~11 500 digits). An f64 fallback capped at 768 digits runs in microseconds, but the cap must be explicit |
| Exhaustive f16/f32 tests, fuzzed f64 against a reference | **Yes** | See F1 |
| A `comptime` constant computed with `@log10(floatMax(F))` returned infinity on one target and broke CI | **Lesson** | Compute every engine constant with integer arithmetic (fixed-point `log10(2)`, `log2(10)`), never with float math at compile time |
| Case option for `inf`/`nan` only | Decide (§5, F-R2) | Bayān already has `case:` |
| Hex float output | **No** | SPEC rejects hex floats in `tryParse`; park |
| `parseFloat` alias, `render` vs `format` naming | **No** | Bayān's names are settled (`tryParse`, `formatInto`) |
| Compact tables only in small build modes | **Only if** a size-optimised build mode exists (F0 checks) | |

Benchmarks in the PR and the article are the authors' own (Zig: shortest f64 format 14.5 ns vs 28.6 ns old std, parse 16.5 ns vs 19.1 ns, on a Ryzen 5 5600X). Treat them as targets to measure, not facts.

## 2. Phases

Do them in order; each stands alone. Each ends with a row in the `docs/float.md` status table (phase, state, how to run, last result), tests passing and findings logged.

### F0. Inventory (read-only)

See *Notes on receipt* for the F0 baseline additions (formatting-contract snapshot, libc symbol audit, `.rodata`/`.text` split, ns/op by regime).

Record in `docs/float.md`:
1. **Where float text is produced and read today**, for every path:
   - runtime `formatInto` for `f32` / `f64` (runtime C or `core`?),
   - `f32.tryParse` / `f64.tryParse`,
   - the compiler reading float literals (lexer / const evaluation),
   - comptime formatting (`string(x)` or interpolation folded at compile time, if any),
   - the self-hosted compiler's equivalents, if they exist yet.
2. **Which algorithm each path uses.** Especially: does any path call libc (`snprintf`, `printf("%.17g")`, `strtod`, `strtof`)? Does the C# bootstrap compiler use `double.ToString` / `double.Parse`, with which culture, and on which .NET runtime version?
3. **Locale exposure.** libc formatting and parsing read `LC_NUMERIC`. That breaks SPEC's "no ambient culture" rule. If any path uses libc, run the corpus under a comma-decimal locale (e.g. `LC_ALL=de_DE.UTF-8`) and log what breaks.
4. **f32 shortest.** Check that `f32` prints the shortest digits for **f32** (`0.1f` → `0.1`), not the f64 digits of the widened value (`0.10000000149011612`).
5. **`digits:` on floats.** Confirm from SPEC §6.6 / §16.4 and the implementation that `n` counts **fractional** digits (as `dec.rounded(digits:)` does), not significant digits. Record what `{x, digits: n}` does today for `n = 0`, for large `n`, for large `|x|` (does it stay in fixed notation above `1e15`?), for ties, for negative values that round to zero, and for `nan`/`inf`.
6. **Language support the engine needs**, and whether `core` code can use it today:
   - 64×64→128-bit multiply (high and low words),
   - count leading/trailing zeros,
   - `bitcast<u64>(f64)`, `bitcast<u32>(f32)` and back,
   - a `const` table of ~700 pairs of `u64` in `.rodata`,
   - an arbitrary-precision `BigInt` (for Ground rule 6's exception).
   If the wide multiply is missing, note how the runtime C gets it on each target (`unsigned __int128` on GCC/Clang, `_umul128`/`__umulh` on MSVC) and draft F-R5.
7. **Literal rules vs `tryParse` rules.** List where they differ (`_` separators; is an out-of-range literal like `1e400` a compile error?). F1.5 needs this.
8. **Build modes.** Is there a size-optimised mode?

### F1. Oracles and corpus (before touching the engine)

The oracle is Zig std plus curated vectors, not .NET; see *Notes on receipt* (item 4 below is superseded, and the pinned zig version string is recorded here when F1 starts).

Build the tests first, against the **current** implementation, so the swap is checked by evidence.

1. **Round-trip property:** for every tested `x`, `f64.tryParse(string(x))` is bit-identical to `x` (`nan` excluded; `-0` included). Same for f32 with `f32.tryParse`.
2. **Shortest property:** no shorter digit string parses back to `x`. Among equally short candidates the output is the one closest to `x`; if two are equally close, the one whose last digit is even.
3. **Exhaustive f32:** all 2^32 bit patterns, format → parse → compare, plus agreement with the reference. Nightly, report-only, chunked so it can run in parallel.
4. **f64 fuzz:** random bit patterns plus random decimal strings, against an independent reference in the C# bootstrap's test project:
   - Format with `double.ToString("G", CultureInfo.InvariantCulture)` and, for f32, `float.ToString("G", CultureInfo.InvariantCulture)`, so f32 values are never widened to `double`. (`"G"` and `"R"` are equivalent on .NET Core 3.0+; use `"G"`. F0 confirms the runtime version.)
   - Compare **digits and exponent** only, then render them through SPEC §6.6's notation rules, because .NET's notation differs.
   - Parse with `double.Parse` / `float.Parse` and `CultureInfo.InvariantCulture` **only on strings that already passed Bayān's grammar check**. .NET accepts whitespace, a leading `+`, `.5`, `5.`, `Infinity` and `NaN`, so it must never be the judge of what is accepted.
5. **Comptime-vs-runtime oracle:** the same float formatted at compile time and at run time gives the same text. For parsing, compare only the shared numeric core: after the lexer has removed literal-only syntax (`_`) and on inputs inside the literal's accepted range, the compiler and `tryParse` produce the same bits. This also becomes a self-hosting check once the compiler is written in Bayān.
6. **`digits:` oracle:**
   - **Fast vs exact differential:** for every input where F2.7's fast path applies, the fast path and the exact path produce byte-identical text. Run it on random inputs and on the whole hard-case corpus.
   - **Exact checks** against `System.Numerics.BigInteger` arithmetic for `n ∈ {0, 1, 2, 17, 18, 19, 50, 1074, 1075}` on the hard-case corpus, plus `0`, `-0`, `0.125`, `123.1`, `-0.001`, `1e20`, `1e-100`, `f64.max`, the smallest subnormal and their f32 equivalents.
   - **Boundary cases with expected text:** `{0.6, digits: 0}` → `1`, `{0.5, digits: 0}` → `0`, `{0.006, digits: 2}` → `0.01`, `{0.004, digits: 2}` → `0.00`, `{9.99, digits: 1}` → `10.0`, `{0.96, digits: 1}` → `1.0`, `{99.96, digits: 1}` → `100.0`.
7. **Hard-case corpus** in `tests/float/corpus/` (one case per line: input, expected bits or text, reason). **Generate every long decimal string (exact midpoints, 768-digit cases) with `BigInteger` in the corpus generator; never type one in by hand.**
   - `0`, `-0`, `5e-324` (min subnormal), largest subnormal, `2.2250738585072014e-308` (min normal), `1.7976931348623157e308` (max),
   - powers of two at every exponent (the lower neighbour is closer, so the "skewed" path runs),
   - `0.1`, `0.2`, `0.1 + 0.2`, `1e23`, `9007199254740993` (2^53 + 1),
   - values at the notation boundaries: `1e-5`, just below `1e-5`, `1e15`, just below `1e15`, and `-1.0000000000000001e-5` (longest fixed-notation output, see F2.9),
   - integral values below `1e15` (no decimal point),
   - tie-to-even parse cases with more than 19 digits, and inputs of 768+ significant digits whose last digit decides the rounding (`2.2250738585072011e-308` and its relatives),
   - **exact midpoints:** 2^-1075 written out exactly (half the smallest subnormal) → `0` by ties to even, and the same value plus one unit in its last digit → `5e-324`; `2^1024 − 2^970` written out exactly → `inf`; `-1e-400` → `-0` (sign kept),
   - **exponent wraparound:** `0.` followed by 100 000 zeros then `1e100000`; `1` followed by 100 000 zeros then `e-100000` (huge digit runs cancelling huge exponents; catches 32-bit exponent overflow); `1e99999999999999999999` → `inf`; `0e99999999999999999999` → `0` (zero with a giant exponent is never `inf`),
   - **long but irrelevant past the cutoff:** `1.000…0001` with 10 000 zeros (time bound),
   - **f32:** `0.1f`, `16777217`, max, min subnormal, every power of two, and **double-rounding traps** that go wrong if f32 is parsed through f64 and then cast: `7.038531e-26`, `16777217.000000001` (must give `16777218`) and the standard f32 double-rounding test set,
   - Zig's corrected tie-to-even expectations (`0.01563`, `3.1415` cases from the PR) and the historic test cases it imported, where the licence allows.
8. **Rejection corpus** for `tryParse` (SPEC §6.2). Each must return `null`:
   - `_`, leading, trailing and inner spaces, leading `+`, `inf`, `nan`, hex (`0x1p0`), empty string, lone `-`, lone `.`, `1e`, `1e+`, `1e-`,
   - an embedded NUL (`"1.0\0"`, `"1\0.5"`): important if the engine starts in runtime C on length-delimited strings,
   - non-ASCII digits (`١.٥`, fullwidth `１`): this tests "no ambient culture",
   - `.5`, `5.`, `00`, `01.5`: include each one **only if** SPEC §6.2's literal form rejects it; otherwise put it in the accept corpus. Record which.

Anything the current implementation gets wrong goes to `tests/float/known/` and the findings log. It is not fixed in F1.

### F2. Engine

Port `internal/strconv/uscale.go`'s design. Location: `core` in Bayān if F0 shows the needed operations exist; otherwise runtime C now, with a `docs/float.md` note and a follow-up to move it to `core` once the wide multiply lands.

1. **Unrounded value:** a `u64` with the integer in the high 62 bits, then the half bit, then the sticky bit. Helpers: `floor`, `ceil`, `round` (ties to even), `div` and right shift that keep sticky correct, `unmin`, and **`nudge`**, which shortest mode uses to make the interval endpoints open or closed depending on whether the mantissa is odd (`uscale(min).nudge(+odd).ceil()`, `uscale(max).nudge(-odd).floor()`).
2. **`uscale(x, e, p)` and the table's sign convention.** Copy Go's convention exactly:
   - each table entry is stored as `pmHi` (the high 64 bits **rounded up**) and `pmLo`, where the true 128-bit mantissa is `pmHi·2^64 − pmLo` (subtracted, not added),
   - compute `hi, mid = pmHi · x` first,
   - only when `hi`'s low `s` bits are all zero (`hi >> s << s == hi`) can the correction reach the result, so only then compute `pmLo · x` and subtract it, propagating the borrow into `hi`,
   - then shift by `s` and fold the discarded bits into the half and sticky bits.

   **This guard is only correct with the subtracted, rounded-up convention.** A conventional `(hi, lo)` table with the low product *added* can carry into `hi` when its low `s` bits are all ones, which this guard never checks, and the results are silently wrong. Do not mix conventions. A unit test must compare `uscale` against an exact big-integer product for random `x` at every table entry.
3. **Table:** generated by `tools/float/gen-pow10`, checked in, with a header line naming the generator and its hash. Never computed at program start (SPEC §4.2: no runtime static initialisers).
   - **Range:** rsc's standalone `fpfmt` uses `p ∈ [−343, 341]`; Go's production `pow10gen.go` uses `[−348, 347]`. Derive the range Bayān needs from every caller (shortest, fixed and parse, f32 and f64), check whether any caller clamps `p` before lookup, and record the result. If unsure, use Go's `[−348, 347]`. Add a test that every caller's reachable `p` is inside the table.
4. **Table verifier** `tools/float/verify-pow10`. Two checks:
   - **Entries:** every `(pmHi, pmLo)` equals the exact ceiling of `10^p` scaled to `[2^127, 2^128)`, rebuilt with big integers.
   - **Proof condition:** the fp-proof post's condition is about the **product**, not the entry: for each table entry `pm` and every `b`-bit input `x`, the middle `m` bits of `x · pm` (mod `2^(b+m)`) must be at least 2, so no carry or borrow from the discarded low bits can change the result. The parameters are `b = 53, m ≥ 66` for fixed width, `b = 55, m ≥ 66` for shortest and `b = 64, m ≥ 73` for parsing, each over its own range of `p`. Port the post's modular-minimisation search (`modfirst` / `modmin`), which finds the worst-case `x` per entry without enumerating all `x`. If porting it is too much for this phase, ship the entries check alone, mark the proof check "not yet built" in the status table, and rely on the proof as published for the same table (verified bit-identical by the entries check).
5. **Integer log approximations:** `log10Pow2(e)` and `log2Pow10(p)` as fixed-point multiply-and-shift. A test checks them against exact values for every exponent the engine can reach (the Zig comptime lesson).
6. **Shortest:** follow Go's `Short`: scale the two midpoints with `nudge`, take the integer range that rounds back to `x`; if a candidate ending in zero exists use it (trim zeros), else if only one candidate exists use it, else use the correctly rounded `round()` value (ties to even). Use the skewed lower midpoint at powers of two. f32 uses f32 neighbours.
7. **Fixed `digits: n` (fractional digits).** `n` counts digits after the point, but the work depends on **significant** digits:
   - Let `k = ⌊log10 |x|⌋ + 1` (the number of integer digits; computed with the integer log approximation and corrected by one if needed). Significant digits needed: `sig = k + n`.
   - **Always zero (`sig < 0`):** `|x| < 0.1 · 10^-n`, so the result rounds to zero. Write `0` (and `.` plus `n` zeros when `n > 0`) directly; the sign follows F-R1.
   - **One unit or zero (`sig == 0`):** `|x|` is in `[0.1 · 10^-n, 10^-n)`, which can round either way (`{0.6, digits: 0}` is `1`, `{0.006, digits: 2}` is `0.01`). Scale with `uscale` by `10^n` and `round()`: the result is `0` or `1` unit in the last place, and exact halves (`{0.5, digits: 0}`) go to even (`0`). Never treat `sig == 0` as zero.
   - **Fast path:** `1 ≤ sig ≤ 18`: `uscale` to `sig` significant digits, round, re-round once if the digit count overflows (Go's `FixedWidth` with `fmt == 'f'` does this with `u.div(10)`).
   - **Exact path:** `sig > 18`. Use the decimal buffer from F2.8, never big-integer work proportional to `n`. Every finite f64 is an exact decimal that ends by fractional digit **1074** (f32: **149**) and has at most **767** significant digits, so the exact path computes at most that many digits; every digit past the end of the exact value is a written `'0'`.
   - Examples that show why `n` alone is the wrong gate: `{1e20, digits: 2}` needs 23 significant digits (exact path); `{1e-100, digits: 105}` needs about 5 (fast path).
   - Notation for large `|x|` is F-R1 question 2; implement whatever F0 found the current behaviour to be until the revision is decided.
8. **Parse:**
   - SPEC grammar check first (F1.8), no locale, no allocation. Accumulate the decimal exponent with saturation, so huge exponents and long zero runs can't wrap (F1.7).
   - ≤19 significant digits: `uscale` fast path.
   - More than 19: truncate to 19 digits and compute the results for the truncated value and for it plus one unit in the last place. If both give the same float, that's the answer.
   - Otherwise the fallback: a fixed-size **decimal shift buffer** in the style of Go's `strconv/decimal.go` (about 800 decimal digits on the stack, roughly 1 KiB). Keep at most the first 768 significant digits for f64 (derive and test the f32 bound) plus a "nonzero digit truncated" flag that acts as sticky. Shift by powers of two until the value is in range, then round. No allocation, no `BigInt`, time linear in input length. The same buffer serves F2.7's exact path.
   - Zero with any exponent gives `±0`. Out of range gives `±∞`; underflow gives `±0` or a subnormal, correctly rounded, with the sign kept.
   - Parse f32 directly to f32, never through f64 and a cast (that rounds twice; F1.7's traps catch it).
9. **Writing and buffer sizes:**
   - **Shortest mode:** reserve a fixed maximum once. Derive it from **both** notations and assert it in a test: the longest exponential output (`-1.2345678901234567e-308`, 24 bytes) and the longest fixed output (`-1.0000000000000001e-5` prints `-0.000010000000000000001`, also 24 bytes). If the derivation gives a different number, the test and `docs/float.md` record the real one.
   - **`digits: n`:** reserve `sign + max(1, k + 1) + (n > 0 ? n + 1 : 0)` per call (no point when `n = 0`; the `+ 1` on `k` covers rounding that carries into a new leading digit, as in `{9.99, digits: 1}` → `10.0` and `{99.96, digits: 1}` → `100.0`), or append in chunks to `StrBuf`. Assert in debug builds that the written length never exceeds the reservation. `{-f64.max, digits: 2}` is 313 bytes (sign, 309 integer digits, the point, 2 digits), so a fixed buffer is wrong here.
   - Write digits two at a time from a 200-byte `"00".."99"` table. No libc on any path.
10. **Code size:** record `.text` + `.rodata` size of the engine per target, with the table's share listed separately. If F0 found a size-optimised mode, add a compact table (store every k-th power and multiply up) for that mode only, behind the same API, and test both.

### F3. Swap

1. Route runtime `formatInto(f32/f64)`, `f32.tryParse`, `f64.tryParse` and the compiler's literal and comptime paths to the engine. The C# bootstrap may keep using .NET for its own literal parsing if F1's comptime-vs-runtime oracle passes; record the choice.
2. Every golden under `tests/cases/` must be byte-identical. If one differs, F1's oracles decide which side is wrong: an old-engine bug becomes a finding with a reproducer and goes to the user before the golden changes.
3. One commit, between waves.

### F4. Benchmarks

`bench/float/`, report-only, weekly:
- shortest f64 / f32 format, fixed `digits: 2` and `digits: 10`, `{1e20, digits: 2}` (exact path), parse short and 19+-digit inputs, parse 800-digit inputs,
- old engine vs new engine vs libc (`snprintf("%.17g")`, `strtod`) as a baseline only,
- ns/op, binary size of the engine (table separately), and the worst-case parse time for the long-input corpus.
Record the machine. Compare against Zig's published numbers only as a sanity range.

## 3. Cadence
- **Per PR:** the hard-case corpus, rejection corpus, `digits:` differential on the corpus and a 100 000-value f64 fuzz run (fast, report-only at first).
- **Nightly:** exhaustive f32, a long f64 fuzz run, the random `digits:` differential, comptime-vs-runtime oracle.
- **Weekly:** benchmarks, table verifier.

## 4. Findings
Use `docs/hardening/findings.md` if `claude/BAYAN-HARDENING.md` H0 created it; otherwise `docs/float.md#findings`. Each finding: input, expected (with the oracle that says so), actual, which path, reproducer under `tests/float/known/`.

## 5. Draft revisions (write as `Status: draft`; do not apply)

**F-R1. `digits:` on floats.** State that `{x, digits: n}` prints the exact decimal value of the binary float rounded to `n` **fractional** digits, and answer:
1. **Tie rule.** Recommended: **ties to even on the exact binary value**, as IEEE 754, glibc `printf`, Go, Rust and Zig after this PR do. Reason: ties away from zero would not make floats behave like `dec.rounded()`. Decimal halfway values such as `0.15` or `2.55` are not ties in binary (`0.15` is `0.1499999999999999944…`), so both rules print `{0.15, digits: 1}` as `0.1`. The rules only differ on exact binary fractions (`0.5`, `0.25`, `0.125`, `2.5`), so ties away from zero would look consistent with `dec` without being so. Floats keep IEEE rounding; `dec` keeps decimal rounding. Keep the rule behind one function so it can be switched. The draft lists ties away from zero as the rejected alternative, with this reason.
2. **Notation for large values.** Does `{1e20, digits: 2}` stay in fixed notation (`100000000000000000000.00`) or follow §6.6's `1e15` threshold (`1.00e20`)? Recommended: `digits:` always means fixed notation, since the user asked for decimal places.
3. **Negative values that round to zero.** Does `{-0.001, digits: 2}` print `-0.00` (sign kept) or `0.00`? This is separate from how `-0.0` prints. Recommended: `-0.00`, the same rule §6.6 already uses when it prints `-0.0` as `-0`, and the same as IEEE and `printf`; `{-0.0, digits: 2}` is `-0.00` too. List `0.00` as the alternative in the draft, because readers may not expect the sign.
4. **`digits: 0`.** `{1.5, digits: 0}` prints `2` and `{2.5, digits: 0}` prints `2` (ties to even), with no trailing point.
5. **Large runtime `n`.** Is there a cap, or does it rely on `StrBuf` running out of memory? Recommended: no cap in the spec, but output past fractional digit 1074 (f64) / 149 (f32) is zero padding, so the cost stays linear in `n` with no extra arithmetic.
6. `nan`/`inf` ignore `digits:`.

**F-R2. `case:` on floats.** Either `case: .upper` changes every letter (`NAN`, `INF`, `1E15`), or only the special values (Zig), or it's rejected on floats. Default proposal: every letter, so one option means one thing.

**F-R3. Notation option.** SPEC has only the automatic notation. Zig exposes decimal and scientific modes. Draft a named option (e.g. `notation: .fixed / .scientific`, name checked against GRAMMAR §1) or record that it stays out. Park unless a real use shows up in the Sūq reference app.

**F-R4. Parse guarantees.** Add to revision 0015's text: no input length limit, time linear in input length, no allocation, zero with any exponent is `±0`, and the sign survives underflow. This makes the DoS bound part of the contract.

**F-R5. Wide multiply** (only if F0 found it missing): a `core` intrinsic for the 128-bit product of two `u64` (name per GRAMMAR rules), lowered to `unsigned __int128` or `_umul128`/`__umulh`. Needed by the engine, hashing and fixed-point code.

## 6. Parking lot
- f16 / f128 types: the generic engine and a 128-bit variant make them cheap later.
- Hex float formatting and parsing.
- `dec` formatting reusing the digit writer and decimal buffer.
- Moving the engine from runtime C to `core` if F2 had to start in C.
- Moving `gen-pow10` / `verify-pow10` from C# to Bayān once a `BigInt` exists.

## 7. Questions for the user (don't block; take the default and note it)
1. F-R1 answers. Defaults for the implementation: ties to even; fixed notation for `digits:`; `-0.00` for negative values that round to zero; no cap on `n`.
2. Should the swap (F3) wait for the 0.4 boundary? Default: land between waves if goldens are identical; otherwise wait and report.
3. If F0 finds libc on a path today, is that a bug to fix in the current milestone or in this handoff? Default: this handoff, and log the locale finding now.

## 8. Done means
- F1 oracles pass on the new engine with zero known diffs, or every diff is a logged finding the user has seen.
- No libc float formatting or parsing on any Bayān path.
- Goldens byte-identical.
- Table entries verified; proof check built or marked "not yet built".
- `docs/float.md` shows how to run everything, the last results, code size and benchmark numbers.
- Draft revisions F-R1 to F-R4 (and F-R5 if needed) written, not applied.
