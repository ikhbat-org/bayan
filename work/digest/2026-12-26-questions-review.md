# 2026-12-26 Open questions: Neon, Fable and me

## What changed
- All of `docs/bayan-questions.md` was reviewed independently by Neon (two halves) and Fable; 174 rows.
- Agreed items are being recorded in `docs/decisions/` and closed; four agreed fixes are being built for 0.5.9: Q1287, Q1420, Q1435, Q1439 (narrow).
- I changed my advice on Q1439: refuse the two race shapes now, because a later refusal breaks code. Question 1 of the task-views digest is replaced by question 2 below.
- Q1435 is breaking: closing a handle field of a `let` becomes an error.

## Verified
- Q1287 on `dev`: `i64 broken() { stop() catch {} }` compiles and returns garbage. A real bug.
- Q1420 rest on `dev`: a read of `this` after it was handed away is accepted.
- Most "already done" rows rest on the reviewers' evidence; each is being re-checked before its entry closes.

## Open
- Q1400, Q1401 (rest), Q1413 (rest) stay open leaks or defects for 0.6.

## Next
- Land the fixes and the closed entries, then renumbering and full runs.

## Questions

**1. Q60: should program arguments and file contents be `Untrusted` one day?** Stdin already is.

```bayan
let name = args[1]                  // plain today
Io.run("git", ["log", name])        // would stop compiling if arguments were marked
```
Fable: decide now, a later change breaks nearly every tool. Neon: defer.
- [x] Never mark them; lint the sinks in 0.6 (recommended)
- [ ] Lint in 0.6, error in a named later release
- [ ] Leave undecided
Note:

**2. Q1439: how much of the task race to refuse in 0.5.9?**
```bayan
scope(workers: .compute) {
    spawn fill(xs.mutableSpan())
    print($"{xs[0]}")                    // being refused
    spawn fill(xs.mutableSpan())         // being refused
    spawn fill(xs.mutableSpan()[0..3])   // overlaps the next line
    spawn fill(xs.mutableSpan()[2..4])   // narrow rule still accepts
}
```
Neon: refuse every shared writable view and add `split(at:)`. Fable: the two plain shapes now, the rest in 0.6.
- [x] Narrow now, `split(at:)` in 0.6 (recommended)
- [ ] All of it in 0.5.9
Note:

**3. Q1161: how should `Period` map to Postgres (nothing built; you accepted two columns)?**
```sql
rent_every_months integer, rent_every_days integer   -- accepted
rent_every interval                                  -- '1 mon 3 days'; adds to timestamps in SQL
```
Fable: `interval`. Neon: two columns.
- [x] `interval`, rejecting a non-zero time part on read (recommended)
- [ ] Keep two integer columns
Note:

**4. Q1430: two different `uppercased`.**
```bayan
print("café".uppercased())        // CAFé (ASCII)
print(Text.uppercased("café"))    // CAFÉ
```
Fable: lint the ASCII one on non-literal text. Neon: keep as is.
- [x] Add the lint in 0.6 (recommended)
- [ ] Keep as is
Note:

**5. Q550: naming lints check ASCII only.**
```bayan
i64 Änderung = 1    // not flagged; `Change = 1` is
```
Neon: use Unicode case tables. Fable: keep ASCII.
- [x] Keep ASCII until someone writes such names (recommended)
- [ ] Unicode tables
Note:

**6. Q1437: `move` into a parameter that only borrows.**
```bayan
i64 count(List<i64> xs) => xs.length
let n = count(move g)    // valid; `g` is freed after this statement
```
Both keep it. Fable: lint, off by default. Neon: style warning.
- [x] Lint, off by default (recommended)
- [ ] Warning
Note:

**7. Smaller ones.**
- Q66, the `-DBYN_DEBUG` checker misses storage inside optionals and lists. Fable: document it. Neon: extend it.
- Q1381, three conservative guards on locks and atomics. Both keep them; Neon would also lift two in 0.6.
- [x] Document Q66, keep the guards until an app needs more (recommended)
- [x] Do Neon's work in 0.6
Note: What are we extending to and how much work is it? I'd like to see it. 

**Owner-accepted rows a reviewer would change:** Q1387, keep `if let` (Neon: it reverses decision 025; still your sign-off in the roadmap digest); Q60 and Q1161 above. Fable also notes that `\d` accepts digits `i64.parse` refuses (Q1391): record it, add an ASCII flag in 0.6.

Done: 2026-12-26, questions 1–6 go into the decision doc (Q1161 replaces the accepted two columns with `interval`). Question 7: Q66 documented and the guards kept for now; Neon's extensions are queued for 0.6 and being sized so you can see them first.
