# Memory ceiling: every Bayān program stops at 4 GB (owner 2026-12-13)

Status: implemented on `feat/memory-ceiling`, not merged.
Release: unscheduled
Sources: owner decision 2026-12-13 after Neon and Fable (tmp/memsafe/fable-answer.txt, neon-answer.txt); `docs/memory-leaks.md`; spec §9.

Decided by the owner after Neon and Fable (answers: tmp/memsafe/fable-answer.txt, neon-answer.txt). Branch `feat/memory-ceiling` off dev.

## Acceptance criteria
1. Runtime (`runtime/bayan-rt.c`, and the same text in `bootstrap/bayan-rt.c` and the embedded copy in `src/driver/runtime.byn`, kept identical):
   a `_Thread_local int64_t` counter of bytes requested, bumped in `byn_general_resize` (by `new_size`) and where `byn_arena_take` mallocs a chunk.
   When it passes `min(64 MiB, limit/16)` it resets and calls `byn_memory_check()`, which reads the process footprint:
   macOS `task_info(TASK_VM_INFO).phys_footprint`; Linux `VmRSS + VmSwap` from `/proc/self/status`; Windows `PROCESS_MEMORY_COUNTERS_EX.PrivateUsage`;
   wasm32 (and any target without one of these) skips the check. No atomics, no change to `byn_release`.
2. The limit: `BAYAN_MAX_MEMORY`, read once, lazily at the first check. Unset or empty = 4 GiB. Integer with optional `K`/`M`/`G` suffix,
   case-insensitive, 1024-based; a bare number is bytes; `0` = no limit. A malformed value keeps 4 GiB and prints one stderr line
   `bayan: BAYAN_MAX_MEMORY=<value> is not a size; using 4G` once.
3. Over the limit: a normal panic through the existing panic path (`byn_panic_str`, so `defer panicking`, stdout flush and child kill run),
   message formatted with `snprintf` into a stack buffer (no heap allocation):
   `memory limit exceeded: this process holds 4.1 GB, the limit is 4 GB (set BAYAN_MAX_MEMORY, e.g. 16G, or 0 for no limit)`
   (one decimal for the held amount; the limit printed as given or in G). Before panicking, raise the limit by 256 MiB so a caught panic cannot loop
   at the same point and a leak that keeps going trips again.
4. Re-entrancy: `byn_memory_check` must not allocate and must not run while it is already running on this thread (a `_Thread_local` guard).
5. Tests (run only on wp1 Linux, never on the Mac):
   - `run/` case: a program that leaks in a loop (e.g. `var s = ""` and `s = $"{s}xxxxxxxx"` 200,000 times, or a List of 1 MB strings) run with
     `BAYAN_MAX_MEMORY=64M` (the case's env line, as other run/ cases set env) panics with the message above; expected stderr/exit from the run.
   - `run/` case: `BAYAN_MAX_MEMORY=0` with a small program prints normally (off works); a malformed value prints the one warning line.
   - runtime C test (scripts/test.sh `runtime` part) for the size parser: `4G`, `64m`, `1024`, `0`, `12X`, `` (empty).
   - `src/driver/bounds.byn`: a bound beside "bound: list-drop" that runs the leaking program with `BAYAN_MAX_MEMORY=64M` and asserts it dies with the
     message and a peak under 200 MB.
6. `docs/memory-leaks.md`: a section "Process ceiling" (what, default, env var, how to raise for big builds); spec runtime section gets one paragraph;
   CHANGELOG `## [Unreleased]` line.
7. Sanitizer and Fil-C cells (`scripts/hardening/sanitize.sh`, `scripts/hardening/filc.sh`) export `BAYAN_MAX_MEMORY=0`.
8. The compiler itself (a Bayān program) runs under the same default; a self-build must pass under 4 GB (recorded peak ~1 GB).
9. Break-test: remove the check call → the 64M run/ case fails.

## How the writer works (wp1)
- Check out `feat/memory-ceiling` from origin. Build and test in wp1's Debian WSL only, every command under
  `systemd-run --user --scope -q -p MemoryMax=10G` (build: `bash scripts/bootstrap-build.sh --out tmp/w`; then `BAYAN_EXE=tmp/w/bayan-stage1`).
  Run only the selectors this change touches (`bayan test tests/cases --only 'run/<new cases>'`, `scripts/test.sh --only runtime`, the bounds test),
  plus `emit/run-c` with `BAYAN_UPDATE=1` for the new run/ cases. Expected files come from the run, never typed by hand.
- Compiler/runtime source and golden files go in separate commits (conventional prefixes, no AI attribution). Regenerate `bootstrap/bayan.c` last,
  in its own commit, per the repo's bootstrap rule.
- Push `feat/memory-ceiling` to origin. Do not merge, do not touch dev or main.
- Report: commits, test counts, the break-test result, anything left open.
