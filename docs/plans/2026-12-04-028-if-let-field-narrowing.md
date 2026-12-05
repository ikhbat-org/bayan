# `if let` and field-path narrowing

Status: approved 2026-12-04 (owner), in progress (W1 merged d3305b853)
Release: unscheduled
Sources: owner decision 2026-12-04 (field-path narrowing and `if let`); `docs/bayan-spec.md` §7.2, Appendix B;
`docs/bayan-not-planned.md`; `tmp/iflet/scan.sh` on the 027 branch

## Context
Owner decision 2026-12-04: `if (guest.plusOne is { } friend) { … }` is not the language's shape. Spec line 326 already
binds a call's non-null result with `?? return`, but the compiler source (ported before that ruling) still holds 531
`is { } x` lines (scan `tmp/iflet/scan.sh` on the 027 branch: 224 call or index, 188 field path, 100 plain local).
The owner chose two additions, each with its own job (spec §0 line 25: no synonyms):

- **Field-path narrowing:** `if guest.plusOne is not null { table.seat(guest.plusOne) }` narrows the path. Sound in
  Bayān because data is structs only (spec line 46): no aliasing, so only code in the function can change the path.
- **`if let`:** `if let guest = guests.find(name) { … } else { … }` binds a call result for the hit branch, where both
  branches go on (a miss that leaves stays `?? return`). Moves out of Appendix B / `docs/bayan-not-planned.md`.

C#-style `is T y` is not added (restates the type, reads as a type test, third spelling).

## Rules (spec §7.2 text, written by W1)
1. **Narrowing targets:** after `is not null` (and on the false side of `is null`, the `?? return/break/continue`
   forms and guard statements, as for locals today) narrowing applies to a `let` or `var` local, a parameter, and a
   field path `root.f1.….fn` whose root is one of those. Index (`xs[i]`) and call results are never narrowed.
2. **Ending a narrowing:** in program order within the narrowed region, the narrowing of path `p` ends at:
   an assignment to `p` or to any prefix of `p`; passing `p` or a prefix as `ref` or `move`; a method call whose
   receiver is `p` or a prefix and which takes its receiver by `ref` or `move`; a lambda or `spawn` that captures `p`
   or a prefix; and, inside a loop whose body does any of these, the loop's back edge. A use after the end has type
   `T?` again; the existing type error gets a note naming the line and the statement that ended the narrowing.
   Writes to a longer path (`p.g = …`) do not end the narrowing of `p`.
3. **`if let`:** `if let name = expr { … }` with optional `else if` / `else`. `expr` must be `T?` (new BYN code, the
   `while let` BYN2234 pattern); `name` is `T`, scoped to the first block only. One binding; no `unless let`; `try`
   allowed inside `expr`; a condition holding a brace needs parentheses as in §7.2. Not combined with `&&`/`||`
   (conservative; a later revision can add it).
4. **`is { } x` in an `if`/`while` condition:** a lint (BYN1080 widened, default warning) with a `bayan fix` rewrite:
   plain local or field path → `is not null` (uses of `x` renamed to the path); call result whose miss leaves →
   `?? return/break/continue`; other call results → `if let`. `is { } x` stays legal as a pattern in `switch`.

## Writers (each its own key and worktree off `feat/if-let-narrowing`; Claude `codegen`)
- **W1 field narrowing** — `docs/bayan-spec.md` §7.2 (rules 1, 2 and the `if let` bullet from rule 3 replacing
  "`if let` is deferred"), Appendix B and `docs/bayan-not-planned.md` (`if let` out of the deferred row);
  `src/semantics/binder2.byn` narrowing (`narrowedBegin`/`narrowedEnd`, ~l.697–760) and the facts in
  `src/semantics/ctx.byn` (`narrowed` map keyed by local today; extend the key to a path); invalidation per rule 2;
  `diag/` cases: path narrowed, ended by assignment / `ref` call / mutating method / lambda / loop back edge (each with
  the note), longer-path write keeps it, index not narrowed, `var` local; `run/` case with a narrowed path.
- **W2 `if let`** — parser (`src/parser/stmts.byn` next to `whileLetStmt` l.108, `nodes.byn`, `dump.byn`,
  `spans.byn`), binder (`binder2.byn` next to `bindWhileLet` l.1068; the new code in `codes.byn`), emitter lowering (as
  `while let`, one shot), formatter if it prints statements by kind; `diag/` cases: not optional, name out of scope in
  `else`, after the `if`; `run/` cases: hit and miss, `else if`, `try` in the value; parse dump case.
- **W3 lint and fix** (after W1 and W2 land on the branch) — `src/parser/lints.byn` BYN1080 (`_bindExits` path)
  widened per rule 4; `bayan fix` typed-fix path; `diag/` cases per rewrite kind; LSP hover shows the narrowed type of
  a path if hover shows types today.
- **W4 docs** — book chapter on optionals and the reference page (find with semble), `whats-new`, spec Appendix A
  entry "2026-12-04 owner: field-path narrowing and `if let`" (rides the next release commit for the site).
- **Site rewrite** (after 027 lands on `dev`, so the 027 branches do not conflict): `bayan fix` over `src/`, `lib/`,
  `tools/`, `editors/`, its own commit per area, then bootstrap regen.

## Verification
- Selectors per writer (`diag/<new>`, `run/<new>`, `parse/`), `test --package src src/semantics`, `src/parser`.
- Break test per rule: drop each invalidation → its diag case fails; drop the `if let` scope rule → the `else` case fails.
- Full suite on wp1, Windows goldens on wlt1, `laws-check.js --run`, `structure-audit.js`, review 0 HIGH / 0 MEDIUM,
  merge `--no-ff` into `dev` through `.worktrees/dev-land`, bootstrap regen in its own commit.
