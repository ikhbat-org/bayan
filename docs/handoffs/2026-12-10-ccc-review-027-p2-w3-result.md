# Result: independent review of 027-p2-w3 (T202–T205)
Status: done
Release: unscheduled (phase 2, merges after 0.5.0 ships)
Sources: docs/handoffs/2026-12-10-ccc-review-027-p2-w3.md (brief); docs/handoffs/2026-12-08-ccc-027-p2-w3-docs.md;
commits 7729a9ed9a..71b5b17846; docs/specs/027-concurrency/027-plan.md (*Phase 2 — Approved*); 027-tasks.md

The wave is documents only, so the two lenses were read against the plan, the spec's own rules and the compiler at
this commit (`bootstrap/bayan.c` built into `tmp/bayan`, `bayan 0.4.4-dev`). No runtime C or compiler source changed,
so data races, signal safety and resource leaks apply only to what the text promises; the memory-catalog rows match
plan P1, P6, P7, P8 and P18. `docs/lessons/for-ai.md` does not exist on this branch.

## Findings

| Severity | file:line | finding | failure scenario | evidence (ran / read) | fixed in |
|---|---|---|---|---|---|
| MEDIUM | `docs/bayan-spec.md:1903` (§13.10), `docs/revisions/0029-concurrency-phase-2.md:27`, `:88` | A use of a guard after `unlock()` was cited as BYN3006 (`MovedWhileBorrowed`); a use after a consuming `move this` call is BYN2781 (`UseAfterMove`), which design §6 also calls "an ordinary use-after-move error" | T285 records `mutex-guard-used-after-unlock` against the wrong code, or bends the checker to emit BYN3006 for a plain use after move | ran: a `struct unique Guard` with `void unlock(move this)`, then `map.unlock()` and `map.value` → `error BYN2781: \`map\` is used after it was moved` | 11ff779ae |
| MEDIUM | `docs/bayan-spec.md:1862` (§13.9 example) | `spawn diffLines(move left, move right)` omits the label of `right`; §10 makes every required parameter after the object take its particle or its own name, written at the call (BYN5005) | the example fails with BYN5005 instead of compiling as the text says; T236's `run/compute-untrusted-arg` copies it (handoff P2W3-3) | ran: `void pair(string left, to string right)` called `pair("a", "b")` → BYN5005; read: §10 line 1569 (rev 0028) for name labels. The 0.4.4-dev compiler predates name labels and reports BYN5004/BYN5006 on both declarations, so the example cannot be compiled whole yet | 11ff779ae (now `right: move right`) |
| MEDIUM | `docs/bayan-spec.md:1903`, `:1905` (§13.10), revision decisions 8, 9 | `Mutex<T>` and `AsyncMutex<T>` were not stated `unique`; plan Data / interfaces declares `public struct unique Mutex<T>` and `unique AsyncMutex<T>`; the spec states it for guards, `Arc<T>` and `Atomic<T>` only | an implementer following the spec makes a mutex copyable: two handles to one heap block, a double drop or two independent locks | read: plan lines 1030, 1033 | 11ff779ae |
| LOW | `docs/bayan-spec.md:1835` | "which phase 2 retires with BYN3221" reads as a replacement | wording | read | `work/todo.md` |
| LOW | `docs/bayan-concurrency.md:244` | guard rule still points to "spec §13.4" (now `shield`) | stale pointer | read | `work/todo.md` |
| LOW | `docs/bayan-progress-log.md:19` | entry says P2W3-1 to P2W3-6; the handoff has P2W3-7 | wording | read | `work/todo.md` |
| LOW | `docs/memory-leaks.md:95` | compute-pool row bounds live arenas by the scope's `limit:`; a scope without `limit:` has none | the row overstates the bound | read | `work/todo.md` (T296) |
| LOW | `docs/bayan-spec.md:58` | §1 `Async` row says one worker per core in phase 2; `bayan run` and scripts keep one I/O worker | summary imprecise | read: §13.1 | `work/todo.md` |
| LOW | `docs/revisions/0029-concurrency-phase-2.md:88` | Codes "Reused" drops BYN2770, which the plan lists beside BYN1016 | incomplete code list | read: plan line 1087 | `work/todo.md` |
| LOW | `docs/bayan-spec.md:699` | §4.2 names no code for a module-storage initializer that is not constant | gap | read: plan P17 | `work/todo.md` (T263) |

Also fixed, not a finding of the reviewed range: the brief itself lacked the record-doc `Status:`, `Release:` and
`Sources:` lines, so `bash scripts/docs/check.sh` failed on it (fc186f0d8).

Checked and held: T202–T205 against their done-when lines (T204's `map.value.size` written as `length`, P2W3-6, which
Appendix A's "Size is `length`" requires); P2W3-1 to P2W3-7, each the conservative option or forced by the spec; the
task numbers the memory rows cite (T213, T215, T238, T258, T259, T267, T293, T296); the codes the text reuses (BYN1016,
BYN8001, BYN2015, BYN6011, BYN3002, BYN3003, BYN2024) against `docs/DIAGNOSTICS.md`; the draft messages of BYN6017,
BYN6020 and BYN6023 against the plan's table; definite assignment of `var lines` out of a `scope` (§13.2); `join()`
without `try` for a child that cannot fail.

## Tests run

- `bash scripts/docs/check.sh`: before the fixes, fails on the brief's missing header lines only (`Release:`, `Sources:`, then `Status:`); after: passes, 137 prose
  warnings, unchanged.
- Probes in `tmp/probe/` with `tmp/bayan check`: use after `unlock(move this)` → BYN2781 (1 error); call without a
  declared particle → BYN5005 (1 error), with it → 0 errors.
- No golden, `bayan`, runtime or parity part ran: nothing under `src/`, `runtime/` or `tests/` changed.

## Break-checks

None automated: the three fixes are spec prose, and no test reads it (`scripts/docs/check.sh` passes with and without
them). The probes above are the evidence; they fail against the old text (BYN3006 expected, BYN2781 reported; a call
without its label reports BYN5005).

## Open points for the owner

1. The plan (`027-plan.md:1088`, `:1097`) and T285 (`027-tasks.md:911`) still name BYN3006 for
   `mutex-guard-used-after-unlock`; the spec now says BYN2781. BYN3006 would fit a different case, `unlock()` while a
   borrow of `.value` is alive; whether T285 adds it is your call.
2. The plan's Approach example (`027-plan.md:696`) has both P2W3-3's plain parameters and the missing `right:` label;
   T236's `run/compute-untrusted-arg` should follow §13.9 as fixed.
3. The 0.4.4-dev compiler still reports BYN5004/BYN5006 for a parameter labelled by its own name (rev 0028, Q1312), so
   no example with two required parameters compiles until that lands.
4. Revision number 0029 collides with `feat/030-generators` (P2W3-1); unchanged.
