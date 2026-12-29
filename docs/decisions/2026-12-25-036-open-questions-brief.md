# Decision 036: the open-questions brief of 12-24

Status: decided under the owner's delegation of 2026-12-24; the owner may reverse or change any row
Release: 0.5.9
Sources: `docs/design/2026-12-24-open-questions-brief.md` (the rows, by number); Neon's review of them, 2026-12-25

The owner's answer: "Send [the brief] to Neon with full context and act on the items you both agree, save the others
for me to approve." Neon and the agent agreed on all 59 rows as recommended, so none is held back.

**One row changes an earlier owner choice:** row 2 (Q1387) keeps `if let` and adds `not null let x`; the owner's
record of 2026-12-15 (decision 025) said otherwise. Reverse it here if that was not intended.

| Rows | State |
|---|---|
| 1 (Q1320, new BYN3008), 2 (Q1387), 3 (Q1314, new BYN1094), 4 (Q60, standard input only), 5 (Q1391), 6 (Q1332), 7 (Q1315, new BYN2836) | built for 0.5.9 |
| 19 (Q1392, macOS hidden flag), 48 (Q1330), the spec sentences of rows 10 and 12 | built for 0.5.9 |
| 9, 11, 13–17 | accepted as already built |
| 8, 21, 31–41, 45, 46, 49, 55, 58, 59 | answer is "no", "keep" or "as built": nothing to build |
| 18, 20, 22–30, 42–44, 47, 50–54, 56, 57, and the later half of row 4 | agreed, not built: queued in `work/todo.md` |

**Owner, 2026-12-26 (decision 037):** row 43 (Q1161) is replaced: `Period` maps to Postgres `interval`, rejecting a
non-zero time part on read, not two columns. The later half of row 4 (Q60) is replaced: arguments and file contents are
never marked `Untrusted`; lint the sinks in 0.6.

Corrections to the brief: Q1273 and Q1084 were already built; of Q1390 only append mode is missing.

The questions' entries stay in `docs/bayan-questions.md` until the owner has read this, then move here. Not to be
closed with the brief's "can be closed" list: Q1380, the first Q1396, Q1420, Q1407, Q1289, Q1316, Q1399.
