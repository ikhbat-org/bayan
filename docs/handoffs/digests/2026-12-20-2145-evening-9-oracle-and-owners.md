# Digest 9: the rest of 12-20 (leak plan task 5 done, the LLM-oracle handoff landed)

Status: open (owner digest, 2026-12-20; dev at 43d734b4dc, entries 94 and 95 landing)
Release: 0.5.8
Sources: the landing queue entries, commits and docs named below; `tmp/oracle/final-report.md` (local)

## Landed on dev (in order)

| Entry | What | Commit |
|---|---|---|
| 78 | Locals of blocks nested in a `scope` body are released at their block's exit (task 5) | 3c33f913c0 |
| 79 | Landing gate: ASan + LSan over `run/leak-shape-*` and every new or changed `run/` case (task 7) | c0619b68be |
| 81 | `Owned<T>` boxes (non-`dyn`) are released (task 5) | 725cf00cda |
| 83 | LLM-oracle Phase A: spec and style rows | 7595c9d75a |
| 84 + 85 | A map entry in a lock's content assigned over releases its old value; B3: `related` roles and `mismatch` in `--diagnostics json` | db1668a71a |
| 86 | B1: the `?.` rules in spec §3.6 (not in 0.5) and "The agent loop" in `docs/tooling.md` | landed |
| 87 | `switch move` releases the parts an arm does not bind, also under `and`, getters and error patterns (task 5) | 4cd8c9b4b0 |
| 88 | `for` over a user iterator releases its spilled iterable (task 5) | 7b3b884871 |
| 90 | B2 part 1: the `???` typed hole, BYN2249 | 97c9833fdc |
| 92 | D1/A7: `List.select`; `map` on a `List` is BYN2230 with a fix-it to `select`; `select` is no longer reserved | ad679e0b81 |
| 93 | Error values and `Result` payloads with a single owner are released (task 5) | 43d734b4dc |
| 94 | B2 part 2: the `hole` object in `--diagnostics json`, `bayan check --allow-holes` | landing |
| 95 | Three test blocks that had fallen behind dev | landing |

## Leak plan (`docs/plans/2026-12-18-058-leak-free-plan.md`)

Tasks 1, 2, 3, 5, 6 and 7 are done. Task 5 went hole by hole through Neon, each with ASan and LSan clean on bayan-test01
before landing. What task 5 leaves for 0.6, by name: a `StrBuf` viewed or passed (Q1380), a `Result` or error value
copied, passed or stored in a field, and `switch move` parts under `not`, `or` or a builtin step. Next: task 4,
default-drop temporaries.

## Found on the way

- `$"…"` text built inside a `select` lambda leaks its buffer: `string` is a view (Q1400, spec 033, 0.6). The `where` or
  `select` result used as another call's receiver leaked too; fixed before 92 landed.
- The landing gate never ran the Bayān test blocks, so three of them fell behind dev and `diag-json/unicode-columns`
  kept a stale expected file. Fixed in 94 and 95; a branch adds the test blocks to every full landing.

## LLM-oracle handoff

Report: `tmp/oracle/final-report.md`. New code BYN2249 (typed hole); `????` reuses BYN0002. D1–D4 are implemented as
written and marked assumed. Skipped: rows A11–A13 (already in the spec), the BYN6002 call-chain steps, and the
secondary BYN3004 sites.

## Open for you

- `tmp/owner-open-decisions.md` (unchanged) and the two P5 points in revision 0037.
- 0.5.8 is still blocked on its scope (`bayan cc` phase A, the per-module C cache, the fiber test runner).
