# 031 — 0.5.6 release gates: Fil-C fibers and the leak-check ratchet
Status: resolved for 0.5.6 (fiber cases excluded visibly; leak gate per 029 (e)+(b)); the pthread fiber backend stays a 0.5.7 item
Date: 2026-12-16
Release: unscheduled (blocks 0.5.6)
Sources: dry run 49658244279; Neon neon-think1 (Fil-C fibers) and neon-think2 (leaks), 2026-12-16; decisions 020, 029

## Question
The 0.5.6 dry run failed on leak-check (16 rows over, 8 `runtime/*` keys leak on CI and not on wp1) and local Fil-C exits 3 (6 fiber cases unchecked).

## Neon, Fil-C (claims, not tested)
- 0.5.6: a per-case marker lists the 6 fiber cases on a visible `excluded (no Fil-C fiber backend)` line; they do not count. Decision 020 says 0 findings; `unchecked > 0` exiting 3 is a stricter choice of filc.sh, not of the decision.
- 0.5.7: a pthread-per-fiber backend under `#if defined(__FILC__)` (one thread per fiber, mutex+condvar hand-off, per-fiber copy of the thread-local state, guard = NULL). Traps: TLS per fiber, destroy of an unfinished fiber, longjmp across threads.

## Neon, leak gate (claims, not tested)
- Do decision 029 (e)+(b): drop the two 152 MB stress rows with `# skip` lines, seed rows from a CI artifact; do not raise rows a fifth time.
- The 8 `runtime/*` leaks may be real and masked on wp1 by stack scanning: run them with `LSAN_OPTIONS=use_stacks=0:use_registers=0` on wp1 first. If they are new in 0.5.6, fix before tagging.
- 0.5.7 order: `Owned<T>`/`Result`/`Owned<dyn>` by value, strings (`Text`), `io.run` buffers.

## Owner picks needed
1. Fil-C: exclude the 6 fiber cases visibly for 0.5.6 (a change to the owner-set gate of decision 020), or hold the release until the backend exists.
2. Leak gate: implement 029 (e)+(b) now, or raise the rows.

## Outcome (2026-12-16)
- Fil-C: the six fiber cases carry `.filc-no-fibers` markers and are listed on an `excluded (no Fil-C fiber backend)` line; other fiber-stub cases are reported as `fibers unchecked` and fail only under `--strict-fibers`. A worker's 136 further markers (uncommitted) were not taken: decision scope is the six cases.
- Leak gate: dev's leak fixes (fb385850b4) cleared the eight `runtime/*` C test-driver leaks. The ratchet was then seeded from CI artifact `lsan-measured` of run 49794357514 (`3b41d3323a`): 16 rows lowered, 5 raised by 14–188 B (host paths, stack scanning), and `runtime/stand-in` added at 248,894 B (the `ide-p2-streams` child, built as `child/stand-in`, leaks its 10,000 read lines as strings until spec 033).
