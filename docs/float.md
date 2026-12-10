# Float formatting and parsing

Status: F0 done, F1 partly done (the Zig oracle is written but has not run yet; see F1). No engine code yet (F2), no swap (F3).
Release: unscheduled
Sources: `docs/handoffs/2026-12-03-float-engine.md` (the plan; its *Notes on receipt* override its body), `docs/handoffs/2026-12-10-1450-float-f0-f1.md` (this phase's brief), SPEC §6.2, §6.6, revision 0015.

## Status

| Phase | State | How to run | Last result (2026-12-10, Linux x86-64, gcc, `dev` 00af058) |
|---|---|---|---|
| F0 inventory | done | read-only; the snapshot is `tests/float/known/contract-snapshot.byn` | 5 paths; libc on 2 of them (format and parse); no `BigInt`, no `bitcast`, no wide multiply |
| F1 corpus + exact oracle | done | `sh tests/float/run.sh` | parse 0/1283, reject 0/66, roundtrip 0/301 273, syntax 0/301 283, **shortest 396/293 399** (50 distinct values), **literals 94/1083** |
| F1 Zig oracle | written, not run | `ORACLE_ZIG=<zig> sh tests/float/run.sh` | not run: ziglang.org is blocked by this session's network policy, so no Zig build was downloaded or pinned |
| F1 locale run | done on macos-arm64 | `run.sh` runs it when `de_DE.UTF-8` is installed | ran under `LC_NUMERIC=de_DE.UTF-8` on macos-arm64: 0 new diffs. Not run on the Linux box (`locale -a`: C, C.utf8, POSIX) |
| F1 exhaustive f32, 10M f64 | not built | — | nightly job; not started |
| F1 `digits:` oracle (F1.6) | not built | — | only the snapshot and the reproducers below |
| F2 engine, F3 swap, F4 benchmarks | not started | — | — |

## How to run

```sh
sh tests/float/run.sh                 # everything; report-only; logs in tmp/float/
BAYAN=tmp/bootstrap-build/bayan-stage1 sh tests/float/run.sh   # test a given compiler (its runtime is the engine)
ORACLE_ZIG=tmp/zig/zig sh tests/float/run.sh                   # also the Zig cross-oracle
SEED=7 N64=2000000 N32=1000000 sh tests/float/run.sh            # a longer random stream
sh tests/float/run.sh --update-known  # accept the current diffs as the baseline (tests/float/known/diffs.txt)
sh tests/float/gen-corpus.sh          # rebuild the checked-in corpus from its inputs (bc; about 12 s)
```

`run.sh` exits 0 when every diff it sees is already in `tests/float/known/diffs.txt`, 1 when there is a new one (a regression or an unlogged finding; it prints the first five), and prints how many known diffs are gone (fixed). It takes 18 s on macos-arm64 with a warm compile cache (200k f64 + 100k f32; the first run adds the cold literals compile, see Corpus). A step that exits badly, fails to build or writes no fresh log exits 2 and names the step. `BAYAN` defaults to `scripts/pinned-bayan.sh`.

Files:
- `tools/float/check.byn`: the driver (Bayān). Classes: `parse`, `reject`, `roundtrip`, `shortest`, `syntax`, `zig-format`; see its header.
- `tests/float/oracle/exact-parse.sh`: the exact parse oracle (POSIX sh, awk, bc). It computes the correctly rounded f64/f32 bits of a decimal with integer arithmetic, ties to even, with overflow and gradual underflow. It needs no libc float, no BigInt and no network, and it is independent of Zig and of the engine.
- `tests/float/oracle/oracle.zig`: the Zig std oracle (formatting with `{e}`, parsing with `std.fmt.parseFloat`), fed only grammar-valid texts.
- `tests/float/gen-corpus.sh`: builds `corpus/curated.tsv` (inputs typed in `curated.in`, bits from the exact oracle) and `corpus/generated.tsv` (powers of two, exact midpoints, ±1 in the last digit, all computed by bc), plus the 10 KB to 100 KB inputs into `tmp/float/long.tsv` at run time.
- `tests/float/literals.sh`: the comptime-vs-runtime oracle (F1.5). It writes every corpus input as a literal and compares it with `tryParse` on the same text.
- `tests/float/corpus/reject.in`: the rejection corpus (F1.8), percent-escaped.
- `tests/float/known/`: one reproducer per finding (`.byn` + current `.stdout`), the contract snapshot, and `diffs.txt` (the baseline).

## F0. Inventory

### Paths (handoff F0.1, F0.2)

| # | Path | Where | Algorithm | libc |
|---|---|---|---|---|
| 1 | Runtime format, `string(x)` / `$"{x}"` / `formatInto` for f64 and f32 | `runtime/bayan-rt.c:446` `byn_w_float` (`byn_w_f64` :498 with 17 digits, `byn_w_f32` :499 with 9); called from the emitter at `src/emitter/cprint/helpers.byn:329` | For p = 1..17 (f32: 9): `snprintf("%.*e", p-1)`, then `strtod` it back; the first p that reads back wins. The text is then laid out per §6.6 | **yes**: `snprintf`, `strtod`, `atoi` (no `_l`, so it follows the process locale) |
| 2 | Runtime parse, `f64.tryParse` / `f32.tryParse` | `runtime/bayan-rt.c:1644` `byn_float_form` (grammar), `:1663` `byn_float_parse`; lowered at `src/emitter/cprint/builtin.byn:132` | Grammar check in C, then `strtod_l` / `strtof_l` with a `"C"` locale object (`byn_c_locale`, :1635; `_strtod_l` / `_strtof_l` on Windows). It copies to a NUL-terminated buffer and `malloc`s one when the input is 64 bytes or more | **yes**: `strtod_l`, `strtof_l`, `newlocale` |
| 3 | `{x, digits: n}` | `src/emitter/cprint/func.byn:804` helper `bynh_w_digits` (C text in the emitter) | `s = v * 10^n` in double, round half away from zero to `int64`, print the integer and fraction. If `|s| >= 9e15` it falls back to `byn_w_f64(v)` (shortest, possibly exponential, no fraction digits). An f32 is widened first | none itself; the fallback is path 1 |
| 4 | Compiler, float literals | `src/semantics/express.byn:1111`: `f64.tryParse(text without _)`; f32 (`f` suffix or f32 target) is `f64(f32(value))` (:1119, and :197 for a constant converted to f32). Integer literals in float context: `bigToF64` (`src/semantics/bigint.byn:361`, 128-bit, ties to even) | The compiler is a Bayān program, so this is path 2 running inside it | yes (path 2) |
| 5 | Compiler, writing a float constant into C | `src/emitter/cprint/data.byn:141` `t6FloatLiteral` → `src/semantics/bound.byn:277` `realText` | `$"{v}"` (path 1 inside the compiler), relaid in C#'s `R` form; the C compiler parses it back. f32 constants are written as `((float)<f64 text>)`, exact because the value already is an f32 | yes (path 1, then the C compiler) |

Also:
- `std.json` reads numbers with `f64.tryParse` (`lib/std/json/reader.byn:252`, and the copy in `src/semantics/stdsource.byn:1205`), and writes them with `$"{value}"` unless it kept the source text (`lib/std/json/value.byn:119`).
- **Comptime formatting:** none. Interpolation of a constant is not folded; the only float-to-text step in the compiler is path 5.
- **Self-hosted compiler vs seed:** `src/driver/runtime.byn` embeds the runtime C (generated from `runtime/`; `byn_w_float` at :1563, `byn_float_parse` at :2780), and `bootstrap/bayan-rt.c` is a copy with the same line numbers. There is no separate float code in the compiler: both read and write floats through the runtime they link.
- **C# bootstrap:** removed in spec 019b. Revision 0015 records that it parsed literals with `double.Parse(…, InvariantCulture)`. The self-hosted compiler replaced that with path 2.
- **`dec` ↔ float** (`f64(d)`, `dec.fromF64`): not built. The semantics and emitter have no lowering for them.

### libc symbol audit (handoff *F0 baseline additions*)

`nm -D --undefined-only` on a program built by the current compiler (`tmp/float/check`, Linux glibc) shows these float or locale imports: `__snprintf_chk`, `strtod`, `strtod_l`, `strtof_l`, `newlocale`. `runtime/libc-uses.txt` lists `snprintf`, `strtod`, `strtod_l`, `strtof_l`, `newlocale`, `_strtod_l`, `_strtof_l`, `_create_locale`. T10's zero-libc-float gate is that none of these remain for float use. `snprintf` stays for the non-float messages.

### Locale exposure (F0.3)

- Parse (path 2) passes an explicit `"C"` locale, so `LC_NUMERIC` cannot change it.
- Format (path 1) calls plain `snprintf` and `strtod`, which read the C library's current locale. The runtime never calls `setlocale`, so a Bayān program stays in the `"C"` locale whatever `LC_NUMERIC`/`LC_ALL` say. **Latent:** a linked C library (through `extern`) that calls `setlocale(LC_ALL, "")` would make `string(1.5)` print `1,5` under a comma locale (finding F0-L below).
- The `LC_NUMERIC=de_DE.UTF-8` run on macos-arm64 gave 0 new diffs, as the point above predicts; it was not run on the Linux box, which lacks the locale. `run.sh` runs it where the locale exists and compares its diffs with `known/diffs.txt` like the others, so a locale effect shows up as a new diff.
- `byn_c_locale` initialises a static lazily and without a lock. A first `tryParse` racing on two threads could create the locale twice (a leak, not a wrong value).

### f32 shortest (F0.4)

`string(0.1f)` is `0.1`, not `0.10000000149011612`: path 1 searches up to 9 digits and compares as `float`. The comparison is `(float)strtod(text)`, though: an f64 parse followed by a cast, which rounds twice. That makes F1-2 below. `{x, digits: n}` on an f32 works on the widened value and, past the fast range, prints f64 digits (F1-5).

### `digits:` on floats (F0.5)

- SPEC §6.6 names `{x, digits: 2}` but does not define it for floats. The implementation (path 3) treats `n` as **fractional** digits, rounds **half away from zero** on the f64 product `x * 10^n`, and the compiler accepts only `n` in `0..=15` (BYN2203 otherwise). There is no runtime `n`.
- Snapshot (current output, `tests/float/known/contract-snapshot.stdout`):

| Input | Output | Note |
|---|---|---|
| `{0.5, digits: 0}` `{1.5, …0}` `{2.5, …0}` `{-0.5, …0}` | `1` `2` `3` `-1` | ties away from zero (F-R1 recommends ties to even: `0 2 2 -0`) |
| `{0.6, digits: 0}` `{0.006, digits: 2}` `{0.004, digits: 2}` | `1` `0.01` `0.00` | as the handoff expects |
| `{9.99, digits: 1}` `{0.96, digits: 1}` `{99.96, digits: 1}` | `10.0` `1.0` `100.0` | carries into a new digit correctly |
| `{0.125, digits: 2}` `{0.375, digits: 2}` | `0.13` `0.38` | exact binary ties, away from zero |
| `{0.15, digits: 1}` `{2.55, digits: 1}` | `0.2` `2.6` | **wrong under either tie rule** (F1-4): the exact values are below the half |
| `{-0.001, digits: 2}` `{-0.0, digits: 2}` | `-0.00` `0.00` | sign kept for a negative value that rounds to zero, lost for `-0.0` (F-R1 question 3) |
| `{1e20, digits: 2}` `{1e15, digits: 2}` `{9e15, digits: 1}` `{123.1, digits: 15}` | `1e20` `1e15` `9e15` `123.1` | past `9e15` after scaling: falls back to shortest, with no fraction digits and possibly exponential (F-R1 question 2) |
| `{nan, digits: 2}` `{inf, digits: 2}` | `nan` `inf` | `digits:` ignored |
| `{f32(1e20), digits: 2}` | `1.0000000200408773e20` | f64 digits of the widened f32 (F1-5) |

### Formatting-contract snapshot (shortest)

f64: `-0.0` → `-0`, `1.0` → `1`, `1e-5` → `0.00001`, `9.999999999999999e-6` → `9.999999999999999e-6`, `1e15` → `1e15`, `999999999999999.9` → `999999999999999.9`, `1e20` → `1e20`, `0.1` → `0.1`, `0.30000000000000004`, `123456789012345.0` → `123456789012345`, `5e-324`, `nan`, `inf`, `-inf`.
f32: `-0`, `1`, `0.00001`, `1e15`, `1e20`, `0.1`, `16777216`, `3.4028235e38`, `1e-45`, `nan`, `inf`.
The `syntax` class checks §6.6's layout (cutoffs, no `+`, lowercase, integral without a point) on every value the driver formats: 0 differences in 301 283.
The goldens that pin float text today are `tests/cases/run/float-format.*` and `float-try-parse.*`; F3 must keep them byte-identical.

### Language support the engine needs (F0.6)

| Need | Today |
|---|---|
| 64×64→128 multiply | **missing**: no `u128`, no `mulHigh`-style member (BYN2002/BYN2003). The runtime C can use `unsigned __int128` (GCC/Clang) and `_umul128`/`__umulh` (MSVC). Draft F-R5 is not written yet; it is owed if F2 starts in `core` |
| leading/trailing zero count | **missing** (`leadingZeros`, `trailingZeros`, `leadingZeroCount` are not members of `u64`) |
| `bitcast<u64>(f64)` and back | **missing**: SPEC §6.2 lists it, but the compiler reports BYN2002 `unknown type bitcast`. `check.byn` gets bits with exact power-of-two scaling instead |
| `const` table of u64 | works (`const table: u64[4] = [...]` compiles and indexes); whether it lands in `.rodata` was not checked |
| arbitrary-precision `BigInt` in `core`/`std` | **none**: `grep -rn BigInt lib` finds nothing, and `lib/` holds only `std` (encoding, fs, json, path, regex, time). The compiler's `src/semantics/bigint.byn` `Big` is a fixed 128-bit integer (`lo`, `hi`) for literals, not exported and not arbitrary precision |

So F2 cannot start in `core` today: the engine starts in the runtime C (handoff F2, "otherwise runtime C now"), or waits for the wide multiply, clz and `bitcast`.

### Literal rules vs `tryParse` rules (F0.7)

- Shared form: `-`? digits (`.` digits)? (`e`|`E` (`+`|`-`)? digits)?; `00` and `01.5` are accepted (revision 0015: "one or more digits"); `.5`, `5.` are rejected. The literal also takes `_` (removed before the parse), the `f` suffix, and a leading `-` as a negation (so `-0.0` is `-(0.0)`).
- Out of range: `1e400` as a literal is `inf` with no diagnostic (revision 0015, recorded and unchanged), the same as `f64.tryParse("1e400")`.
- **Differs:** an f32 literal is parsed as f64 and narrowed (two roundings). `f32.tryParse` rounds once. See F1-3.

### Build modes (F0.8)

`bayan build --mode debug|safe|fast`. There is no size-optimised mode, so the compact-table variant (F2.10) is not needed.

### Size and speed baseline

Not measured as ns/op. Code size of the current engine in a `safe` build (`nm -S`): `byn_w_float` 1055 bytes and `byn_float_parse` 669 bytes of `.text`, plus `byn_float_form` and `byn_c_locale` (inlined or small). There are no tables in `.rodata`. The real cost sits in glibc's `printf`/`strtod` machinery, which every program links already for other uses.

## F1. Oracles and corpus

### Oracle version (Zig version rule)

**Not pinned.** The brief asks for the newest ziglang.org master build that contains PR 37793 (merged 2026-12-02). From this session, `ziglang.org` is refused by the network policy (HTTP 403 at the proxy), and no zig is installed. So `oracle.zig` is written but has not been compiled. It uses only long-stable std calls (`std.fmt.bufPrint` with `{e}` and `{x:0>16}`, `std.fmt.parseFloat`, `std.c.read`/`write`/`getenv`) and may need small fixes on the first build. To finish: put a master zig ≥ the merge (check `zig version` against the PR's merge commit) at `tmp/zig/zig`, run `run.sh`, write its version string here, and re-run `--update-known` if Zig finds new diffs (each new diff becomes a finding first).

Until then the independent reference is the exact oracle `exact-parse.sh` (bc integer arithmetic) for parsing, plus the round-trip, shortest-length and §6.6-layout properties for formatting. What the properties cannot see without Zig: whether, among equally short candidates, the engine picks the closest one (F1.2's second half).

### Corpus (per run)

Timing per platform: macos-arm64 (Apple M1 Max, `sh tests/float/run.sh` with a warm compile cache): 18 s in all; the literals program (1083 calls in 22 functions of at most 50) compiles cold in 49 s wall (28 s CPU), 1.4 s from the cache, and runs in 0.2 s. Linux x86-64 and Windows: not measured.

| Set | Size | Source |
|---|---|---|
| Curated parse vectors | 123 (f64 78, f32 45) | `corpus/curated.in`: specials, bounds, handoff F1.7 list, Ryu d2s/f2s regression values, Eisel-Lemire and Clinger hard cases, Go `strconv` `atof_test.go` midpoints. Inputs only; vectors marked "recalled" were written from memory of those suites and stand for their value class. Every expected bit comes from bc |
| Generated parse vectors | 1155 | `gen-corpus.sh`: every 13th f64 power of two written out exactly (to 1074 digits) and every 9th f32 one; exact midpoints `(2M+1)·2^(E-1)` for five M over about 30 exponents each, with −1 and +1 in the last digit; subnormal midpoints (half the min subnormal → 0, +1 digit → `5e-324`; the max-subnormal/min-normal midpoint); the overflow midpoint `2^1024 − 2^970` → `inf` |
| Long inputs | 5 | `1.` + 10 000 zeros + `1`; `0.` + 100 000 zeros + `1e100000`; `1` + 100 000 zeros + `e-100000` (f64 and f32); built at run time |
| Rule-only vectors | 3 | `1e99999999999999999999` → inf, `1e-99999999999999999999` → 0, `0e99999999999999999999` → 0: the oracle folds giant exponents by rule (marked `rule` in the corpus) |
| Rejections | 33 inputs × f64/f32 | `corpus/reject.in`: `_`, spaces, tab, `+`, `inf`/`nan`/`infinity`, hex, empty, lone `-`/`.`, `1e`, `1e+`, `1e-`, embedded NUL, Arabic-Indic and fullwidth digits, `.5`, `5.`, `-.5`, `1..2`, `1e5.5`, `--1`, `1,5`, suffixes. `00` and `01.5` are in the accept corpus (rev 0015 accepts them) |
| Random f64 | 200 000 | every binade 2^e ±2 ULP (10 230), then splitmix64 seed 1: uniform bits, subnormals, 2^e ±2 ULP, 10^p ±2 ULP and short decimals `d·10^p` |
| Random f32 | 100 000 | the same over f32 (1 270 binade values first) |
| Literals | 1083 | every corpus input up to 400 bytes, as a literal (`literals.sh`) |

### Results (2026-12-10)

| Class | Diffs / checks | Distinct |
|---|---|---|
| parse (vs exact oracle) | 0 / 1283 | — |
| reject | 0 / 66 | — |
| roundtrip | 0 / 301 273 | — |
| syntax (§6.6 layout) | 0 / 301 283 | — |
| shortest | 396 / 293 399 | 46 f64 values (all powers of two) + 4 f32 values (3 powers of two, `7.038531e-26`): F1-1, F1-2 |
| literals (comptime vs runtime) | 94 / 1083 | all f32: F1-3 |
| zig-format, zig parse | not run | — |

An extra run with 3 000 000 random f32 values (seed 7) found no f32 shortest failure beyond those four. The exhaustive f32 sweep would settle this.

## Findings

Each finding lists the input, what is expected and by which oracle, the actual result, the path, and its reproducer under `tests/float/known/`. None is fixed in F1. `diffs.txt` holds every diff line as the baseline.

- **F1-1, f64 shortest fails at 46 powers of two.** Input e.g. 2^-24 (bits `3e70000000000000`). Expected `5.960464477539062e-8` (16 digits; it reads back by the exact oracle, and SPEC §6.6 says shortest). Actual `5.9604644775390625e-8`. Others: `8.2090736025967525e-289`, `5.3169119831396635e36`, `7.1202363472230444e-307`, and 42 more in `diffs.txt` (class `shortest`, `binade`). Path 1. Cause: the loop takes the correctly rounded p-digit text, and at a power of two the lower half-interval is half as wide, so the nearest 16-digit decimal falls outside while a farther one inside goes unseen. Reproducer: `f64-pow2-not-shortest.byn`. The text still reads back (no roundtrip failure). It is only longer than needed.
- **F1-2, f32 shortest fails on 4 values.** `7.038531e-26` (`15ae43fd`) prints `7.0385307e-26`. `1.5474251e26`, `1.2379401e27`, `1.2621775e-29` (powers of two) print 9 digits. Expected the 8-digit texts (exact oracle and `f32.tryParse` read them back). Path 1, `single`: the read-back test `(float)strtod(text)` rounds twice, and for the powers of two it is F1-1's cause again. Reproducer: `f32-format-not-shortest.byn`.
- **F1-3, f32 literals round twice.** `16777217.000000001f` is `16777216`; `f32.tryParse` and the exact oracle give `16777218` (bits `4b800001`). `7.038531e-26f` is `15ae43fe`; tryParse and the exact oracle give `15ae43fd`. 94 of 1083 corpus literals differ, all f32 and all near f32 midpoints. Path 4 (`express.byn:1119`, `:197`). Revision 0015 records the narrowing as the current literal behaviour; the handoff's comptime-vs-runtime oracle (F1.5) requires the two to agree. Reproducer: `f32-literal-double-rounding.byn`.
- **F1-4, `digits:` rounds a rounded product.** `{0.15, digits: 1}` → `0.2`, `{2.55, digits: 1}` → `2.6`. Expected `0.1` and `2.5` under ties-to-even and under ties-away alike, since the exact binary values are below the half (exact decimal expansion, handoff F-R1.1). Path 3: `v * 10^n` is rounded to f64 before the half test. Reproducer: `digits-scaled-rounding.byn`.
- **F1-5, `digits:` on f32 can print f64 digits.** `{f32(1e20), digits: 2}` → `1.0000000200408773e20`; `string(f32(1e20))` is `1e20`. Path 3 takes a `double` and falls back to `byn_w_f64`. Reproducer: `digits-f32-wide.byn`.
- **F0-L, latent locale dependence in format.** Path 1 uses plain `snprintf`/`strtod`. It is not observable today because the runtime never calls `setlocale`. It becomes observable if any linked code does. No reproducer: one needs an `extern` C call to `setlocale`.

### Where the handoff and the repo disagree

- Handoff F1.7/F2.9 call `-1.0000000000000001e-5` the longest fixed-notation output (`-0.000010000000000000001`). That text reads to the same double as `-1e-5` (the exact oracle gives `bee4f8b588e368f1` for both), so it prints `-0.00001`. A 24-byte fixed output comes from the next double (`bee4f8b588e368f2`, written `-1.0000000000000002e-5`), which prints `-0.000010000000000000003` (17 digits, the closest of the shortest). F2.9's buffer test should use that value.
- Handoff ground rule 6 and F1.4/F1.6 name C# `BigInteger` and .NET. There is no C# here (spec 019b). The parse oracle uses bc (POSIX), and the `digits:` exact checks (F1.6) are not built: they need either the bc approach extended to fixed formatting, or the owner's BigInt decision (open question 1).
- Handoff ground rule 1 says "-0" for `-0.0` and integral values without a point. The current engine matches that.

## Open questions (owner)

1. **Big integer for the F2 table tools** (`gen-pow10`, `verify-pow10`): `core`/`std` has none. The options are a small Bayān big-integer module in `tools/float/`, generating and checking the table with `bc` in POSIX shell (the route `exact-parse.sh` already takes), or the ddc job. The handoff forbids a throwaway BigInt until the owner decides; nothing is built.
2. **Network for the Zig oracle:** allow `ziglang.org` (or provide a master zig ≥ the PR 37793 merge) so the pin can be recorded and `zig-format` / Zig parse run.
3. **F1-3:** is the f32 literal's double rounding a bug in this handoff (F3 routes literals through the new engine) or a rev-0015 behaviour to keep? Default: fix in F3, as the handoff's §7.3 default says.
4. F-R1 to F-R4 are drafted as revisions 0030–0033 (`Status: draft`), with the §7 defaults. F-R5 (wide multiply) is owed if F2 goes to `core`.
