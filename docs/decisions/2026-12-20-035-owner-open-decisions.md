# Decision 035: the eight open owner decisions of 12-19

Status: decided (owner, 2026-12-20)
Release: 0.5.8
Sources: the owner's answer of 2026-12-20 to the list of eight open decisions (12-19, 23:10);
`docs/design/2026-12-19-plain-function-params-escape.md`; `docs/design/2026-12-19-process-cleanup-and-signals.md`;
questions Q1398, Q1404, Q1405 and Q1410 in `docs/bayan-questions.md`.

The owner's answer, in one line: "1 B, 2–3 keep, 4 a (no alias), 5 as recommended, 6 later, 7a no, 7b yes narrowly,
7c no, 8 drop".

| # | Question | Decision | When |
|---|---|---|---|
| 1 | May a function keep a plain function parameter? | **B.** A plain function parameter is for the call only: a function that stores one, returns it or captures it in a stored value is refused where it does so. To keep a function, take `dyn`. | 0.5.9 (a new diagnostic and the migration of call sites in Bayān, Lawh and Midad) |
| 2 | Q1404: where `Process.cleanup` runs on a signal | Keep: in the signal handler, signal-safe work only, exit code 128 + signal. | in force |
| 3 | Q1405: Ctrl-C while the program runs a child | Keep: the signal goes to the program only; the program decides what happens to the child. | in force |
| 4 | Q1398: what `Time` means | **(a), with no alias.** A moment is `Instant` (`Instant.now()`); `Time` is a time of day beside `Date` and `DateTime`. The old moment `Time` is not kept as a deprecated alias: code that used it fails to compile and moves to `Instant`. | 0.5.9 (Lawh and Midad are told on the coordination board first) |
| 5 | Q1410: the per-module C cache (`--split-c`) | As proposed: one C file per module, shared helpers in one `prog-helpers.c`, opt-in (`--split-c` or `BAYAN_SPLIT_C`) in every mode, objects with their own 20,000-entry cache cap; the default for `debug` builds once a split-built compiler's runtime speed is checked. | 0.5.8 (opt-in, landed); the `debug` default after the speed check |
| 6 | Ship a compiler built with Fil-C | Later, when fibers work under Fil-C. The `filc` job keeps checking every release. | later |
| 7a | String literals converting to a library type | No. | — |
| 7b | `@discardable` results | Yes, narrowly: for builder-style methods that return a handle like `this`; a plain result still needs `let _ =`. | 0.5.9 (spec text first) |
| 7c | `ref` return types | No. Lawh returns an index or takes a `ref` callback. | — |
| 8 | wp1's Git Bash preflight in `cuts` | Dropped: `ship.sh cut` runs `preflight.sh --host bt01`; wp1 stays a manual check (`scripts/hosts/run.sh --host wp1 check`). | 0.5.8 (this change) |

## Consequences

- Q1398, Q1404, Q1405 and Q1410 are answered by this record.
- Items 1, 4 and 7b change the language or the library and need spec text before code; each gets its own work item for
  0.5.9. Item 4 breaks code that names the moment `Time`; Lawh and Midad hear of it on the coordination board before it
  lands.
