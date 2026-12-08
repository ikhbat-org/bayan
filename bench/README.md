# bench

Local benchmark harness (A2.2 to A2.4). `bench/run.sh` runs by hand and nothing fails on a slow result there; the nightly workflow (below) gates on ratios. Scratch and build outputs go under `tmp/bench/` (gitignored); only `bench/results/*.txt` is committed.

Needs the bootstrap `bayan` (built on demand with `bash scripts/bootstrap-build.sh`, or set `BAYAN_BIN`). `cc`, `rustc`, `zig` and `go` are optional: a missing one prints `n/a (no <tool>)` in its cells.

| Script | Measures | Writes |
| --- | --- | --- |
| `bash bench/run.sh` | Hashing (FNV-1a 64 over 8 MiB, 16 passes) and parsing (decimal integers in CSV lines, 4 MiB, 8 passes) in Bayan, C (`cc -O2`), Rust (`rustc -O`), Zig (`-O ReleaseFast`) and Go (`go build`, default flags), plus the self-hosted lexer (`src/lexer`, `--time`) on `src/semantics/*.byn` concatenated. Each program generates its input from the same LCG seed and times only its work loop with a monotonic clock. Median of `BENCH_RUNS` (default 5) runs, ratio to C. Checksums must agree across languages before the table is printed. | `results/<commit>.txt` |
| `bash bench/baseline.sh` | Clean build time of the self-hosted compiler (`src/semantics` with its `parser` and `lexer` siblings, empty `BAYAN_CACHE`), rebuild time after a one-file change (on a copy), and sizes in bytes of the NativeAOT `bayan` and three goldens (`arithmetic`, `collection-copy`, `collection-literals`) built by it. One run each, wall seconds. Then (plan 025 pass 1, and pass 3 on Linux) it builds a release compiler (`--mode fast`, `src/driver`) and with it `bench/programs/hash` and `parse`, and appends one row per build: wall seconds, peak RSS (`/usr/bin/time`), `size` text and file bytes, the driver's `--verbose` phase seconds, and the `strace -fc` total and I/O syscall counts (`NA` off Linux or without strace, `ERR` with a warning when strace fails). Pass 2 builds a counter compiler (the same release build with `BAYAN_CC="${BAYAN_CC:-cc} -DBYN_ALLOC_STATS"`), reruns the three builds with it and adds `alloc_calls alloc_bytes alloc_peak_bytes arena_calls arena_bytes` (summed over every process of the build; peak is the largest one); a failed counter build or run gives `NA` there and a warning, not a failed script. `text_bytes` is `.text` on Linux and the page-aligned `__TEXT` segment on macOS, so it compares only within one OS. A `time` without `-o` (busybox) gives `NA` RSS and a warning; `BENCH_TIME` names another `time`. A `baseline-*` scratch dir is swept only when nothing inside it changed in 24 h. | `results/<commit>-baseline.txt`, `results/<commit>-baseline.tsv` |
| `bash bench/friction.sh` | Counts in `src/**/*.byn` of `unsafe`, `@allow`, `...Unchecked(` calls and `@unformatted`, and the BYN50xx diagnostics `bayan check` reports on the self-hosted package. The textual counts skip comment-only lines but include string literals. | `results/<commit>-friction.txt` |

`bash bench/baseline.sh --diff old.tsv new.tsv` compares two baseline TSVs row by row (by `os` and `workload`) and exits 1 when `alloc_calls`, `alloc_bytes` or `text_bytes` rose more than 5%, or `strace_io_syscalls` more than 10%. It prints one line per column, `worse`, `ok`, `skip` (`NA` on both sides; `NA` or `ERR` on one side, `ERR` on both, or a gated column missing from the old file is `worse`, so a new gated column needs a rebaseline) or `report` (wall, RSS and the other columns, never gated), and `only-old`/`only-new` for unmatched rows, which pass. Exit 2 is a usage error or a file with no `os` and `workload` columns.

The counters come from the C runtime: built with `-DBYN_ALLOC_STATS`, `runtime/bayan-rt.c` counts general allocations and resizes (calls, requested bytes, peak live bytes: the allocator's usable block sizes, with `byn_release` and resizes subtracting the freed block) and arena takes, and at exit writes one line `alloc_calls\talloc_bytes\talloc_peak_bytes\tarena_calls\tarena_bytes` appended to `$BYN_ALLOC_STATS_OUT`, else to stderr. Without the define nothing is counted.

Tests: `bash bench/run.test.sh`, `bash bench/baseline.test.sh`, `bash bench/friction.test.sh`; the counters in `bash runtime/tests/run.sh` (`alloc-stats`).

## Runner and micro suite (plan 025)

`tools/bench/runner.byn` times a command: `--warmup` runs (default 2) are discarded, then `--runs` runs (default 10) give one TSV line `name\tmedian_ns\tiqr_ns\truns`. The child's output is discarded, each stream capped at its first and last 64 KiB; a non-zero exit or a failed start makes the runner exit 4, with the command and its exit code on stderr.

```
bayan run tools/bench/runner.byn -- --runs 10 --name hash -- tmp/bench/bin/bayan-hash
```

`--diff` compares two such files by name: it prints `slower` for each row whose median rose more than `--max-pct` percent (a finite number, 0 or more) and exits 1 if any did; a rise from an old median of 0 prints `was 0` instead of a percentage. A row only in the new file prints `only-new` and does not fail. Exit 3, with the file and the reason on stderr, means the input is bad: a row only in the old file (`only-old`), a file with no rows, or a non-blank line that is not `name\t<integer>...`. Exit 2 is a usage error or an unreadable file.

```
bayan run tools/bench/runner.byn -- --diff old.tsv new.tsv --max-pct 10
```

`bench/micro/main.byn` runs five kernels (float_fmt, float_parse, int_fmt_parse, text_scan over ~1 MB, buffered_io over a 10 MB temp file it removes), each calibrated to a batch of at least 100 ms, and prints `name\tns_per_op` lines and a `sink` accumulator. float_parse and int_fmt_parse use one arena per calibration batch, the others one per op (each kernel keeps the cheaper, measured in the source). `--dir D` puts the buffered_io file at `D/lines.txt` and refuses (exit 2) when that file already exists (default: a new directory under `$TMPDIR`, else `/tmp`, removed at the end; a `bayan-bench-micro-*` directory older than 24 h, left by a killed run, is removed at start); a failed write or read stops the suite with a non-zero exit and the path on stderr; a bad argument exits 2.

```
bayan run bench/micro/main.byn
```

Tests: `bayan test tools/bench/runner.byn` (median, IQR and `--diff`); the micro sweep and `--dir` refusal in `bench/baseline.test.sh`.

## IDE ping (spec 027 P1)

`bench/programs/ide-ping/main.byn` measures P1's reply time: the program started as `ide-ping serve <self>` is the server (one fiber keeps a child running, the program itself started as `<self> sleep 30`, which sleeps with `Fiber.sleep`, so the bench needs no Unix command; another answers `ping N` stdin lines with `pong N`); started with a server command it is the client, which waits for the server's `ready`, sends `--warmup` (default 100) unmeasured and `--runs` (default 1000) measured pings one at a time, times each from the write to the reply's line, and prints a `tools/bench/runner.byn`-style row `ide-ping\tmedian_ns\tiqr_ns\truns` and a microsecond summary. A wrong reply, a server that does not start or a non-zero server exit makes it exit 1; a bad argument exits 2. P1's bound is a median of at most 10 ms.

```
bayan build bench/programs/ide-ping/main.byn --mode fast -o tmp/bench/ide-ping
tmp/bench/ide-ping --runs 1000 tmp/bench/ide-ping serve tmp/bench/ide-ping
```

| OS | Machine | Samples | Median reply | p90 | Commit |
| --- | --- | --- | --- | --- | --- |
| Linux x86-64 | cloud container, 4 CPUs, load 0.28 | 5 runs × 1000 pings (100 warmup each) | 27–29 µs per run (median of medians 29 µs) | 31–36 µs | a9cf7d6a6 (`--mode fast`) |
| macOS arm64 | Apple M1 Max, 10 CPUs, load ~8 (busy working machine, not unloaded) | 5 runs × 1000 pings (100 warmup each) | 8 µs every run | 10–11 µs | 5ba058fa26 (`--mode fast`) |
| Windows x86-64 | wlt1, AMD Family 25 Model 80, 16 CPUs | 5 runs × 1000 pings (100 warmup each) | 26–27 µs per run (median of medians 27 µs) | 32–33 µs | a5dafb4a6 = 5ba058fa26 + row script (`--mode fast`) |

All three medians are under 0.3% of the 10 ms bound, so P1's 1 MiB fiber stack (Decision 1) stands.

## Go column

`bench/programs/go/hash.go` and `parse.go` do the same work as the C versions and print the same checksums. `go build` is run with no flags. Without `go`, the cells say `n/a (no go)`.

## Nightly run

`.github/workflows/bench-nightly.yml` runs `bench/run.sh` once a day on `dev`, and on demand. GitHub fires a schedule only from the default branch, so the nightly starts once the workflow is on `main`; dispatch it from `main` as well (cache entries saved by a run on `dev` are not visible to runs on `main`). It uses two jobs, `ubuntu-latest` and `macos-latest`, each limited to 30 minutes. If `dev` has not moved since the last good run, a job stops at once with "no new commits".

- Results: the table and the ratios are an artifact of the run, kept 14 days. The baseline ratios and the last good sha are kept in an `actions/cache` entry per OS (expires after 7 days unused; the next run then stores a new baseline).
- Gate: a run fails when Bayan/C on `hash` or `parse` is more than 10% worse than the baseline for that OS. Raw times are printed, never gated. The baseline is fixed: the first run on an OS stores it, and only a dispatch with `rebaseline` checked replaces it (after an accepted slowdown, or to clear a red night). A failed run stores nothing.
- Baseline job: a third job (`baseline`, `ubuntu-latest`, at most 60 minutes) runs `bench/baseline.sh` and gates its TSV with `bench/baseline.sh --diff` against the stored one, with the same fixed-baseline, `rebaseline` and skip rules in its own cache entry. The TSV and text are an artifact kept 14 days.

Sample table (a local run at `c7bb68e0f`, with the Go column):

```
bayan bench c7bb68e0f (Darwin arm64, median of 5 runs, ratio to C, lower is better)
benchmark bayan                    c                        rust                     zig                      go                       checksum
hash     174.2 ms (1.01x)         173.0 ms (1.00x)         176.8 ms (1.02x)         172.8 ms (1.00x)         175.3 ms (1.01x)         12143377579992967301
parse    30.5 ms (0.66x)          46.2 ms (1.00x)          21.9 ms (0.47x)          69.5 ms (1.50x)          34.4 ms (0.75x)          14091657157103084200
lexer    11.5 ms (n/a)            n/a (no port)            n/a (no port)            n/a (no port)            n/a (no port)            -
```

## Notes

- Losses are reported as measured; nothing is dropped.
- The lexer benchmark has no C, Rust, Zig or Go port, so those cells print `n/a (no port)` and it has no ratio to C.
- Bayan's monotonic clock (`Io.monotonicNanos`) ticks in microseconds on this machine, so Bayan timings are microsecond-granular.
- The self-hosted package is built from a copy laid out as `src/app` (semantics), `src/parser`, `src/lexer` with a generated `package.byn` (`capabilities: [.fs]`), because the bootstrap resolves sibling modules from `src/`. The BYN5014 warnings come from that generated manifest having no `grammar`.
- Rebuild after a one-file change appends a function to `bigint.byn` in the copy. The bootstrap rebuilds the whole program, so the rebuild time is about the clean build time (no incremental gain is hidden or claimed).
