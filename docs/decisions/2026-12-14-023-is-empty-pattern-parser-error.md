# 023 — How the parser rejects `X is { } k` (#123 step 3)

Status: open; agent pick applied meanwhile, 2026-12-14.
Release: unscheduled (0.5.6)
Sources: owner decision 2026-12-13 to remove the form (#123); Neon (neon-think2) answer, 2026-12-14; `src/driver/fix.byn:131` (`bayan fix` refuses a file with a blocking parse error).

## Context

Steps 1–2 of #123 added the BYN1080 `optionals.bind` lint with machine fixes and rewrote about 690 sites. Step 3 makes the form an error. The catch Neon found and the code confirms: `bayan fix` skips any file with a blocking parse error (`fixModule`, `fix.byn:131`), so a plain parser error would stop the automatic migration for users upgrading to 0.5.6. Several of BYN1080's fixes need types (`?? exit`, `is not null`, the `optionalValue` gate), which the parser does not have.

## Questions and picks

| # | Question | Neon | Agent (applied) |
|---|---|---|---|
| 1 | Code | New parser error code, outside the lint range 1072–1080 | Same: next free BYN1xxx error code |
| 2 | Machine fix | None on the error; fixes come after semantics on the recovered tree | BYN1080 stays as the fix provider. The new error is left out of `fixBlocking`, as input-form codes already are, so `bayan fix` still parses, runs semantics and applies BYN1080's typed fixes |
| 3 | Recovery | Parse as before | Same: parse as before; the error is reported and semantics still runs |
| 4 | Tests | Convert `recover-t29` and the core `diag/` cases to the new error; delete lint-only tests | Same; `fix-byn1080.test.byn` stays because the fix still works |
| 5 | `optionals.bind` setting | Accepted and ignored in 0.5.6, removed in 0.5.7 | Same, with a `work/todo.md` line for the removal |
| 6 | Spec | Revision doc, Appendix A row, migration note in whats-new | Same |

## What the owner can change

- (a) Applied: an error that `bayan fix` can still repair, so 0.5.6 upgrades migrate automatically.
- (b) Neon's strict form: the error has no fix of its own, and a file containing the form is migrated with `bayan fix` from 0.5.5. Simpler parser, but users must run the old fixer first.

Switching from (a) to (b) is one line in `fixBlocking` plus the docs.
