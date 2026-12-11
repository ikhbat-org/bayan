# Brief (ccc): callback registry runtime in C (callbacks task 6)

Status: open
Release: unscheduled (foundation order: FFI, then path deps, then callbacks)
Sources: docs/design/2026-12-10-stored-callbacks-options.md (§18.1 draft, Tests, Tasks for 023); docs/memory-leaks.md

**Branch:** `feat/callbacks-registry-c`, off `dev`. Push that branch only; do not merge, do not touch `dev` or `main`.

## Goal
Task 6 of "Tasks for 023, in build order" in `docs/design/2026-12-10-stored-callbacks-options.md`: the C side of the
callback registry, with its own runtime C tests. Nothing in the compiler calls it yet. Tasks 7–13, which need the FFI
base, will wire it in later. The owner decided the design's open questions on 2026-12-10, so this task is
implementation, not design.

In scope: §18.1 (draft) rules 6, 10, 12, 13 (the checks, in C), 14, 15 and 20 of that document. Out of scope:
`PostKey`/inbox (rule 16, task 11), `Io.Hosted` (rule 23, task 12), `replace` (rule 21, task 10), anything in `src/`
except regenerated files.

## How
1. Read `AGENTS.md`, `docs/memory-leaks.md` (the registry holds memory for the life of the program), and the design
   doc's §18.1 rules plus its *Tests* section. Read how `runtime/bayan-rt.c` does panics, thread identity, atomics and
   `BYN_DEBUG`, and follow those patterns. Never guess a runtime name: read it.
2. In `runtime/bayan-rt.h` and `runtime/bayan-rt.c`, add a registry under a `byn_cb_` prefix:
   - Slots that never move and are not allocated from `context.allocator`. A slot holds a generation, a state
     (`free`, `live`, `closing`, `tombstone`, `draining`, `retired`), the owner thread, a call depth, and an opaque
     handler pointer with its drop function, allocator and `reserve` location.
   - Operations:
     - `reserve` (panics `callback registry full` when no slot is left);
     - the `closing` and `tombstone` transitions;
     - release (rule 10: generation +1 once per generation; at depth 0, drop and then free; above depth 0, `draining`; releasing a stale key does nothing in every build mode);
     - call enter/exit with the rule 13 checks, in order (registry closed → else value; tombstone → else value and free the slot; panics `callback on a released registration`, `callback on a foreign thread`, `callback re-entered`; the last one applies only to `ref this`, so take a flag);
     - close at exit (rule 20: runs no unregister and no handler; in debug builds, reports each live non-permanent slot as a leak with its `reserve` location, and tombstones separately).
   - Key layout (rule 12): 32-bit index + 32-bit generation on 64-bit targets, 16 + 16 on 32-bit, selectable by a
     macro so a 64-bit host can test the 32-bit layout. The generation starts at 1; a slot that reaches the maximum
     generation becomes `retired` and is never reused.
   - Use the panic texts verbatim. The spec gives no leak-report line format: pick the smallest one that names the
     location, and record it as question **Q1360** in `docs/bayan-questions.md` (Q1360–Q1364 are reserved for this
     branch). This branch has no diagnostic codes.
3. Tests in `runtime/tests/`: `callbacks-registry.c` (every state transition in rule 6, including `closing` and
   `draining`; generation advance; a stale release is a no-op; a `reserve` during draining gets another slot),
   `callbacks-key-32.c` (the 16+16 layout: retirement at the maximum generation; `callback registry full`) and
   `callbacks-close-at-exit.c` (the leak report; no handler runs at exit). Register each in `runtime/tests/run.sh`
   the way `fiber-channel` is (a `check` line with the expected output). Panic cases follow the existing panic
   tests in that file. Run `bash runtime/tests/run.sh`; all must pass.
4. Break-check: change the stale-key guard in release (make the file length change), see `callbacks-registry` fail,
   then `git checkout -- runtime/bayan-rt.c`.
5. Regenerate in this order, one commit each, every commit message naming the cause sha:
   - `bash scripts/selfhost/gen-driver-files.sh --write` (embeds the runtime in `src/driver/runtime.byn`), then build
     the compiler from it: `cc -O1 -o tmp/s0 bootstrap/bayan.c -lm` and `tmp/s0 build --package src -o tmp/s1 src/driver`;
   - `runtime/libc-uses.txt` if new libc calls appear (`bash scripts/ci/libc-inventory-check.sh` says so);
   - `tests/cases/emit/run-c.sha256` via `BAYAN_UPDATE=1 tmp/s1 test tests/cases --only 'emit/run-c'`;
   - bootstrap last: `tmp/s1 build --emit-c --mode safe --package src src/driver > bootstrap/bayan.c`, and check with `bash scripts/ci/bootstrap-check.sh`.

   Then `bash scripts/ci/pre-push.sh` steps that run on Linux, and `tmp/s1 test tests/cases --only 'emit/'`.
6. Commits: source, tests, generated files and bootstrap each in their own commit, with conventional prefixes and no
   AI attribution. Add a progress-log entry to `docs/bayan-progress-log.md`. Push `feat/callbacks-registry-c`.

## Report (last message)
The C API you added (names and signatures), test counts from `runtime/tests/run.sh`, the break-check result, the
leak-report format chosen (Q1360), and anything left open.
