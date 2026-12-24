# `Io.run` from several threads (2026-12-24)

Two coordination asks (Dalil 2026-12-23, inherited pipe ends; Lawh 2026-12-21, `byn_groups` slots) and a third race found
while reading the code: the `SIGPIPE` disposition was set and restored for the whole process around each run with input.

- `byn_pipe`: `pipe2(O_CLOEXEC)` on Linux and FreeBSD; on macOS a read-write lock keeps opening a pipe and starting a program apart.
- `byn_group_reserve`: the slot is reserved under a lock before the start. The list still holds 8 groups: a ninth timed run at once is refused.
- `byn_nosigpipe_begin`/`_end`: the descriptor's switch on macOS, a blocked signal in the writing thread elsewhere.
- Test: `runtime/tests/io-run-threads.c`. On the old runtime, 6 to 17 of 480 children inherited a pipe end, 8 timed children were
  listed as 1, and 2 of 3 runs died of `SIGPIPE`.
