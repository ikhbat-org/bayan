# Plan 025: benchmark harness (tasklist T11)

Status: done (waves 1–2 landed in 0.4.4)
Release: 0.4.4
Sources: Neon design 2026-12-03 (owner relayed), work/tasklist.md T11

## Decisions
- Zero new dependencies. `strace` is optional and Linux only.
- Order: side task between waves (tasklist T11). Its F0 float numbers feed T10.

## Layout
- `tools/bench/runner.byn`: Bayān; replaces hyperfine and a diff script. Warmups, N-run median and IQR via `Uptime`/`Duration`, child spawn, TSV output, `--diff` gate.
- `bench/baseline.sh`, extended: shell orchestrator of three passes. Runs `bayan build --emit-c` and full builds, scrapes the driver's own parse/check/emit timings, runs `size`/`nm`, and `strace` on Linux only.
- Allocation counters in the C runtime behind `BYN_ALLOC_STATS`. The runtime's source of truth is the embedded runtime in `src/driver/runtime.byn` (check with grep for `byn_arena_resize`); `bootstrap/bayan-rt.c` is regenerated from it, so the edit goes in the source and bootstrap is regenerated.
- `bench/micro/main.byn`: Bayān micro suite timed with `Uptime`, ~100 ms calibration loops, printed accumulator sink, `name\tns_per_op` lines. Migrates to spec §20 `bench` blocks once tasklist T7 builds them.

## Three-pass rule
1. Release build, no counters, no strace: wall time, driver phase split, peak RSS (`/usr/bin/time`), `size`.
2. `BYN_ALLOC_STATS` build: general `byn_alloc` calls/bytes/peak and arena bump calls/bytes, one TSV line at exit.
3. Linux only (wp1, VM, CI ubuntu): `strace -fc` once; `NA` elsewhere.

## Allocation counting
Runtime counters only; no `-Wl,--wrap`. Misses: raw libc/CRT allocations that bypass `byn_alloc` (stdio buffers, loader).

## Micro suite (5 kernels, now)
- float_fmt and float_parse: fixed corpus (short, subnormal, boundary, random f64); feeds T10 F0.
- int_fmt_parse.
- text_scan: UTF-8 validation and line split over ~1 MB.
- buffered_io: line read/write of a 10 MB temp file.

## Macro workloads
- Compiler self-build (clean and one-file rebuild).
- Text-heavy run: `bench/programs/parse` extended with float and text lines.
- `bench/programs/hash`: compute-bound, isolates emitted C quality.
- The golden suite is not a timing workload (many tiny spawns, fork/exec and filesystem noise); it stays for correctness and binary size.

## Nightly fit (2 jobs a night)
1. `bench/run.sh` unchanged (hash and parse vs C, Rust, Zig, Go).
2. The extended `bench/baseline.sh`, writing `bench/results/<commit>-baseline.tsv`.

## Gates
- Fail: Bayān/C wall ratio on hash and parse > 10% worse (existing); general `byn_alloc` calls or bytes > 5%; `.text` size > 5%; Linux I/O syscall count > 10%.
- Report only: raw wall times, micro ns/op, driver phase split, C compile and link time, peak RSS, arena bump counts.

## Decided: strace stays
Optional Linux-only pass 3 (Neon pick, owner agreed 2026-12-03). A runtime read/write/open counter would miss libc-internal syscalls (stdio flushes, stat, lseek), uninstrumented C I/O and allocator mmap/brk churn. strace misses non-Linux hosts and call-site attribution; accepted.

## Estimate
~390 lines, 0 new dependencies: runner.byn ~140, micro/main.byn ~120, runtime counters ~45, baseline.sh ~60, bench-nightly.yml ~25.
