# bench

Local benchmark harness (A2.2 to A2.4). `bench/run.sh` runs by hand and nothing fails on a slow result there; the nightly workflow (below) gates on ratios. Scratch and build outputs go under `tmp/bench/` (gitignored); only `bench/results/*.txt` is committed.

Needs the bootstrap `bayan` (built on demand with `bash scripts/bootstrap-build.sh`, or set `BAYAN_BIN`). `cc`, `rustc`, `zig` and `go` are optional: a missing one prints `n/a (no <tool>)` in its cells.

| Script | Measures | Writes |
| --- | --- | --- |
| `bash bench/run.sh` | Hashing (FNV-1a 64 over 8 MiB, 16 passes) and parsing (decimal integers in CSV lines, 4 MiB, 8 passes) in Bayan, C (`cc -O2`), Rust (`rustc -O`), Zig (`-O ReleaseFast`) and Go (`go build`, default flags), plus the self-hosted lexer (`src/lexer`, `--time`) on `src/semantics/*.byn` concatenated. Each program generates its input from the same LCG seed and times only its work loop with a monotonic clock. Median of `BENCH_RUNS` (default 5) runs, ratio to C. Checksums must agree across languages before the table is printed. | `results/<commit>.txt` |
| `bash bench/baseline.sh` | Clean build time of the self-hosted compiler (`src/semantics` with its `parser` and `lexer` siblings, empty `BAYAN_CACHE`), rebuild time after a one-file change (on a copy), and sizes in bytes of the NativeAOT `bayan` and three goldens (`arithmetic`, `collection-copy`, `collection-literals`) built by it. One run each, wall seconds. Then (plan 025 pass 1, and pass 3 on Linux) it builds a release compiler (`--mode fast`, `src/driver`) and with it `bench/programs/hash` and `parse`, and appends one row per build: wall seconds, peak RSS (`/usr/bin/time`), `size` text and file bytes, the driver's `--verbose` phase seconds, and the `strace -fc` total and I/O syscall counts (`NA` off Linux or without strace). | `results/<commit>-baseline.txt`, `results/<commit>-baseline.tsv` |
| `bash bench/friction.sh` | Counts in `src/**/*.byn` of `unsafe`, `@allow`, `...Unchecked(` calls and `@unformatted`, and the BYN50xx diagnostics `bayan check` reports on the self-hosted package. The textual counts skip comment-only lines but include string literals. | `results/<commit>-friction.txt` |

Tests: `bash bench/run.test.sh`, `bash bench/baseline.test.sh`, `bash bench/friction.test.sh`.

## Runner and micro suite (plan 025)

`tools/bench/runner.byn` times a command: `--warmup` runs (default 2) are discarded, then `--runs` runs (default 10) give one TSV line `name\tmedian_ns\tiqr_ns\truns`. The child's output is discarded, each stream capped at its first and last 64 KiB; a non-zero exit fails the runner with that code and the command named.

```
bayan run tools/bench/runner.byn -- --runs 10 --name hash -- tmp/bench/bin/bayan-hash
```

`--diff` compares two such files by name: it prints `slower` for each row whose median rose more than `--max-pct` percent and exits 1 if any did. A row only in the new file prints `only-new` and does not fail. Exit 3, with the file and the reason on stderr, means the input is bad: a row only in the old file (`only-old`), a file with no rows, or a non-blank line that is not `name\t<integer>...`. Exit 2 is a usage error or an unreadable file.

```
bayan run tools/bench/runner.byn -- --diff old.tsv new.tsv --max-pct 10
```

`bench/micro/main.byn` runs five kernels (float_fmt, float_parse, int_fmt_parse, text_scan over ~1 MB, buffered_io over a 10 MB temp file it removes), each calibrated to a batch of at least 100 ms, and prints `name\tns_per_op` lines and a `sink` accumulator. `--dir D` puts the buffered_io file at `D/lines.txt` (default: a new directory under `$TMPDIR`, else `/tmp`, removed at the end); a failed write or read stops the suite with a non-zero exit and the path on stderr; a bad argument exits 2.

```
bayan run bench/micro/main.byn
```

Tests: `bayan test tools/bench/runner.byn` (median, IQR and `--diff`).

## Go column

`bench/programs/go/hash.go` and `parse.go` do the same work as the C versions and print the same checksums. `go build` is run with no flags. Without `go`, the cells say `n/a (no go)`.

## Nightly run

`.github/workflows/bench-nightly.yml` runs `bench/run.sh` once a day on `dev`, and on demand. GitHub fires a schedule only from the default branch, so the nightly starts once the workflow is on `main`; dispatch it from `main` as well (cache entries saved by a run on `dev` are not visible to runs on `main`). It uses two jobs, `ubuntu-latest` and `macos-latest`, each limited to 30 minutes. If `dev` has not moved since the last good run, a job stops at once with "no new commits".

- Results: the table and the ratios are an artifact of the run, kept 14 days. The baseline ratios and the last good sha are kept in an `actions/cache` entry per OS (expires after 7 days unused; the next run then stores a new baseline).
- Gate: a run fails when Bayan/C on `hash` or `parse` is more than 10% worse than the baseline for that OS. Raw times are printed, never gated. The baseline is fixed: the first run on an OS stores it, and only a dispatch with `rebaseline` checked replaces it (after an accepted slowdown, or to clear a red night). A failed run stores nothing.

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
