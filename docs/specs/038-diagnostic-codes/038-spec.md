# 038 — Diagnostic codes that can be read

Status: approved (owner 2026-12-23: renumber once, in 0.5.9; keep `BYN`; naming lints to `59xx`; the last-digit rule)
Release: 0.5.9 (the last change before the freeze)
Sources: owner 2026-12-23; `docs/revisions/0017-addendum-a2-diagnostic-codes.md`; `docs/design/2026-12-04-diagnostic-code-taxonomy.md`; independent reviews by Neon and Fable, 2026-12-23
Created: 2026-12-23

## Goal

Someone used to Bayān sees a code and has an educated guess at its meaning, as with HTTP status codes. The numbers change
once, in 0.5.9, and never again: a number is never reused and never given another meaning.

## How a code reads

`2041` = **2** what a thing is → **0** looking up a name → **4** modules → **1** no such module.

1. **Thousands: the kind of mistake.**

   | Area | Meaning |
   |---|---|
   | 0xxx | Your project: manifest, dependencies, entry point, tests, targets |
   | 1xxx | The text does not parse |
   | 2xxx | What a thing is: a name or a type does not fit |
   | 3xxx | What happens to a value: set, changed, moved, borrowed |
   | 4xxx | Which way control goes, and failure |
   | 5xxx | A name breaks Bayān's grammar |
   | 6xxx | What a function may do, and work that runs at once |
   | 7xxx | A state or a contract is broken |
   | 8xxx | The boundary: outside data, secrets, bypasses, C |
   | 9xxx | Not your code: the compiler, the target, this version's limits |

2. **Hundreds: the topic.** Two mean the same in areas 0–8: `x8xx` is an old or foreign spelling that has one Bayān
   spelling, and `x9xx` is a lint. So `19xx` is a style lint, `59xx` a naming lint. Area 9 has neither.
3. **Tens: the group**, one construct or rule. Each has a title in the table below.
4. **Ones: the error.** In `x0xx`–`x7xx` three digits are reserved:
   `0` is the general error of the group, `1` "no such X", `2` "X twice, or in conflict". `3`–`9` are a running number.
   So `2001`, `2011`, `2021` and `2041` are an unknown name, type, member and module. A group without such an error leaves
   the digit empty. The reverse does not hold where a group has a second such error: it takes a running number.

   A full meaning for every last digit was tested and rejected: Fable fitted 91 of 204 codes (45%), Neon 24 of 60
   (40%). Borrow and ownership errors fit almost never. Forcing the rest would make the digit lie.

**When two places fit, the construct wins:** a borrow held across `yield` is under generators (`47xx`), not borrows (`33xx`).

## The numbers

`038-map.tsv` has every code: 479 old → new, and 13 retired ones, which get no new number. Checked 2026-12-23: every
non-retired code in `docs/DIAGNOSTICS.md` is mapped once, no new number is used twice, and none reuses a retired number.

### Hundreds and tens

Each group shows (slots used; free running slots).

| Hundred | Meaning | Codes | Free tens | Tens groups |
|---|---|---|---|---|
| 01xx | `package.byn` | 6 | 9 | 010 manifest fields (6; 2) |
| 02xx | entry point | 5 | 9 | 020 entry point (5; 3) |
| 03xx | tests | 10 | 7 | 030 `@cases` (4; 3); 031 generated tests: `@pairwise`, `property`, `fuzz` (3; 4); 032 test blocks, `assert`, `Test.skip` (3; 4) |
| 04xx | dependencies | 19 | 5 | 040 finding a dependency (6; 3); 041 import prefix (4; 4); 042 dependency capabilities (2; 5); 043 pinned `rev` (5; 4); 044 `package.local.byn` (2; 6) |
| 05xx | targets and `comptime if` | 6 | 9 | 050 `comptime if` and `Target` (6; 1) |
| 08xx | old spelling | 1 | 9 | 080 manifest forms (1; 8) |
| 09xx | lints | 2 | 9 | 090 target lints (2; 7) |
| 10xx | source text and tokens | 17 | 5 | 100 characters and encoding, 1000 Expected (5; 3); 101 strings (5; 2); 102 runes (3; 4); 103 numbers (2; 5); 104 identifiers and keywords (2; 5) |
| 11xx | declarations | 8 | 8 | 110 members and clauses, 1100 ExpectedMember (6; 2); 111 type syntax, 1110 ExpectedType (2; 6) |
| 12xx | statements | 15 | 6 | 120 statement shape (6; 1); 121 `unless` (6; 1); 122 postfix conditions (2; 5); 123 `if let` (1; 6) |
| 13xx | expressions | 2 | 9 | 130 expressions, 1300 ExpectedExpression (2; 6) |
| 14xx | patterns | 4 | 8 | 140 patterns (2; 5); 141 `except` (2; 5) |
| 15xx | attributes | 2 | 9 | 150 attributes (2; 6) |
| 18xx | old or foreign spelling | 22 | 5 | 180 layout (4; 5); 181 statements (5; 4); 182 declarations (6; 3); 183 types (3; 6); 184 expressions (4; 5) |
| 19xx | style lints | 11 | 5 | 190 layout (2; 7); 191 blocks (3; 6); 192 conditions (3; 6); 193 expressions (2; 7); 194 imports (1; 8) |
| 20xx | lookup, scope, modules | 23 | 4 | 200 names, 2001 UndefinedName (5; 4); 201 types (3; 6); 202 members, `this`, visibility (6; 2); 203 cycles (5; 2); 204 modules (2; 6); 205 `std` imports (2; 6) |
| 21xx | free | 0 | 10 | none |
| 22xx | structs and construction | 8 | 8 | 220 struct literals and construction (7; 1); 221 `derive` (1; 6) |
| 23xx | types and conversions | 28 | 3 | 230 mismatch, 2300 TypeMismatch (5; 3); 231 constants (5; 2); 232 optionals (5; 2); 233 unit declarations (4; 5); 234 unit use (5; 2); 235 distinct types (1; 6); 236 inference and holes (3; 4) |
| 24xx | operators, indexing, collections | 19 | 6 | 240 operators (3; 5); 241 indexing and ranges (6; 1); 242 collections (6; 1); 243 maps and keys (4; 3) |
| 25xx | calls and function values | 15 | 7 | 250 arguments (7; 2); 251 function values and lambdas (6; 1); 252 overloads (2; 5) |
| 26xx | unions and enums | 17 | 6 | 260 union variants (7; 2); 261 union values (3; 5); 262 variants by name (2; 7); 263 enums (5; 4) |
| 27xx | generics and interfaces | 19 | 6 | 270 type arguments (6; 1); 271 conformance (6; 2); 272 constraints (4; 4); 273 `dyn` (3; 4) |
| 28xx | old or foreign spelling | 6 | 9 | 280 names and operators (6; 3) |
| 29xx | lints | 5 | 7 | 291 shadowing (3; 6); 292 redundant checks (1; 8); 293 signatures (1; 8). 290 is left empty to stay clear of old 2900–2909 |
| 30xx | initialization | 3 | 9 | 300 initialization (3; 4) |
| 31xx | mutability and `ref this` | 8 | 8 | 310 assignment, 3100 ImmutableAssignment (4; 4); 311 `ref this` (4; 3) |
| 32xx | ownership, moves, `unique` | 11 | 7 | 320 moves (4; 3); 321 `switch move` (3; 4); 322 copies and `unique` (4; 3) |
| 33xx | borrows and captures | 14 | 7 | 330 borrows that escape (5; 2); 331 captures (5; 2); 332 change while borrowed (4; 3) |
| 34xx | unused values | 1 | 9 | 340 unused values (1; 6) |
| 39xx | lints | 3 | 9 | 390 value lints (3; 6) |
| 40xx | returns and jumps | 8 | 8 | 400 returns (4; 3); 401 jumps and labels (4; 4) |
| 41xx | `switch` | 5 | 9 | 410 `switch`, 4100 NonExhaustive (5; 4) |
| 42xx | `fails` and error sets | 5 | 9 | 420 `fails` and error sets (5; 3) |
| 43xx | `try` | 4 | 9 | 430 `try`, 4300 UnhandledFailure (4; 4) |
| 44xx | `catch` | 1 | 9 | 440 `catch` (1; 6) |
| 45xx | `defer` | 3 | 9 | 450 `defer` (3; 4) |
| 46xx | panic handler | 4 | 9 | 460 panic handler (4; 3) |
| 47xx | generators and `yield` | 10 | 8 | 470 generator functions (6; 1); 471 `yield` and `Seq` (4; 3) |
| 48xx | old spelling | 5 | 9 | 480 failure forms (5; 4) |
| 49xx | lints | 4 | 9 | 490 flow lints (4; 5) |
| 50xx | derived forms and reserved words | 5 | 8 | 500 derived forms (2; 5); 501 words a name may not use (3; 4) |
| 51xx | particles | 5 | 9 | 510 particles (5; 4) |
| 52xx | casing | 3 | 9 | 520 casing (3; 4) |
| 59xx | naming lints | 9 | 6 | 590 verbs and nouns (5; 4); 591 number agreement (2; 7); 592 dictionary (1; 8); 593 particle choice (1; 8) |
| 60xx | effects | 6 | 9 | 600 effects (6; 2) |
| 61xx | `provide` | 1 | 9 | 610 `provide` (1; 7) |
| 62xx | tasks and scopes | 7 | 8 | 620 `spawn` and scopes (4; 3); 621 borrows across tasks (3; 4) |
| 63xx | `Io` choice | 2 | 9 | 630 `Io` choice (2; 6) |
| 64xx | threads and locks | 8 | 8 | 640 sending and sharing between threads (4; 3); 641 locks, atomics, suspension (4; 3) |
| 68xx | old spelling | 5 | 9 | 680 effect and concurrency forms (5; 4) |
| 70xx | states and transitions | 12 | 8 | 700 states (6; 2); 701 transitions (6; 1) |
| 71xx | `requires` | 6 | 9 | 710 `requires` (6; 1) |
| 72xx | `expects` | 1 | 9 | 720 `expects` (1; 6) |
| 78xx | old spelling | 5 | 8 | 780 typestate forms (3; 6); 781 contract forms (2; 7) |
| 79xx | lints | 1 | 9 | 790 contract lints (1; 8) |
| 80xx | `because`, `trust`, `unsafe` | 3 | 9 | 800 `because`, `trust`, `unsafe` (3; 4) |
| 81xx | untrusted data | 4 | 9 | 810 untrusted data (4; 3) |
| 82xx | secrets | 1 | 9 | 820 secrets (1; 6) |
| 83xx | `sql` | 1 | 9 | 830 `sql` (1; 6) |
| 84xx | the C boundary | 17 | 5 | 840 C types (3; 4); 841 `bitcast` (2; 5); 842 `@cName` and `@cLayout` (4; 4); 843 C callbacks (5; 2); 844 `@exportC` (3; 4) |
| 88xx | old spelling | 1 | 9 | 880 trust forms (1; 8) |
| 90xx | internal errors | 2 | 9 | 900 internal errors (2; 5) |
| 91xx | target limits | 3 | 9 | 910 target limits (3; 4) |
| 92xx | not supported yet | 10 | 7 | 920 not supported yet, 9200 Unsupported (7; 1); 921 generator limits of v1 (3; 4); 922 concurrency limits of this phase (0; 7) |
| 95xx | runtime traps (reserved) | 0 | 10 | none |

## Decisions (owner, 2026-12-23)

1. **The letters stay `BYN`.** 113 new numbers are also old numbers with another meaning, but nobody outside this project
   uses Bayān, so only our own records are affected. R2 covers looking up an old number.
2. **Naming lints move from `51xx` to `59xx`,** so that `x9xx` is a lint everywhere (revision 0038).
3. **The last digit** carries the rule above, not a full meaning.
4. **The scheme is closed.** The groups in `scripts/docs/data/diagnostic-groups.tsv` have 558 free numbers beside the 479 in use. A new error takes one
   of them; a new group needs a revision. The free hundreds (`21xx`, `95xx`) stay free.

## Requirements

- **R1** `038-map.tsv` is the only source of the change. One pass rewrites each match by table lookup; codes are never
  replaced one after another.
- **R2** `bayan explain` of a number that had another meaning before 0.5.9 prints today's page, then one line: "Before 0.5.9,
  BYN2202 was TypeMismatch, now BYN2300." A number that exists only in the old numbering prints that line alone. The old
  numbers in `@allow(…)` in this repo are rewritten like any other mention.
- **R3** History keeps its old numbers: `docs/revisions`, `plans`, `handoffs`, `audits`, `decisions`, `design`, `export`,
  `CHANGELOG.md`, past fragments. Source, tests, tools, site, spec, grammar, style and `docs/diagnostics/` are rewritten.
- **R4** Generated files are regenerated, not replaced: `bootstrap/bayan.c`, `docs/DIAGNOSTICS.md`, `tests/cases/FREEZE.tsv`,
  `tests/cases/emit/run-c.sha256`, and every sorted listing.
- **R5** Only numbers change. Proof: with every code replaced by a placeholder, the trees before and after are identical
  outside a short explicit list; and the old compiler's JSON output over the `diag` cases, mapped, equals the new one's.
- **R6** `scripts/ci/diagnostic-codes.test.sh` checks the scheme from `scripts/docs/data/diagnostic-groups.tsv`: the tens group is declared; ones digit 1
  or 2 only for its meaning; a warning or note only in `x9xx`; no retired number used. Until the renumbering,
  `scripts/ci/diagnostic-map.test.sh` checks the same rules on the map, and a new code needs its row there. `scripts/agents/alloc-id.sh diag`
  gives the lowest free number of a named group instead of the highest plus one.
- **R7** The old → new table is posted on the shared board before the change lands, and is a page on the site.
- **R8** The scheme is documented in every place below, in the same change that makes it true. The text is
  `038-reader-text.md`.

   | Place | What it gets |
   |---|---|
   | `site/content/ref-diagnostics.page` | "Reading a code", full version; the range table and all sections re-sorted by new code, with a heading per hundred and group title |
   | `site/content/book-01-start.page` | the short version, where the book explains its first error |
   | a new site page, old and new codes | the table from the map, linked from the index and from `whats-new.page` |
   | `site/content/errors.page`, `faq.page`, `glossary.page`, `ref-cli.page` (`explain`) | one line and a link |
   | `site/content/ref-naming.page`, `ref-design.page`, `ref-declarations.page` | naming errors `50xx`–`52xx`, naming lints `59xx` |
   | every other site page, `site/CONTENTS.md` and the captured compiler output in it | new numbers |
   | `docs/bayan-spec.md` §21.1, §5.2, §5.4, Appendix A | the scheme; the naming ranges |
   | `docs/bayan-grammar.md` (checker sections), `docs/bayan-style.md` | the naming ranges |
   | `docs/DIAGNOSTICS.md`, by `gen-diagnostics.sh` | the scheme at the top; tables grouped by hundred and group title |
   | `docs/diagnostics/BYN####.md` and `bayan explain` | renamed pages; the group's title under each heading |
   | `docs/bayan-contributing.md` | how to number a new error: kind, topic, group, `alloc-id.sh diag` |
   | `AGENTS.md`, `docs/lessons/for-ai.md` | the ten areas in one line in place of today's ranges |
   | `README.md`, `editors/` docs and recorded sessions | new numbers |
   | `changelog.d/summary.md` for 0.5.9 | under "Before you upgrade" |

## Tasks

- [x] T1 Owner answers the choices (2026-12-23); revision 0038 drafted.
- [x] T2 Build decision L9 (revision 0028): BYN5001 becomes a lint. The map puts it among the lints (`5905`).
- [x] T3a Groups table and map check (`scripts/ci/diagnostic-map.test.sh`), reader text.
- [x] T3b The new `alloc-id.sh diag` (R6), with tests.
- [x] T4 Replace code tables built from arithmetic with explicit ones (`src/lexer/diagnostics.byn:28-29`, `scripts/docs/gen-diagnostics.sh:48`).
- [x] T5 The rewriting tool, a Bayān program in `tools/`, with a dry run and the R5 proof.
- [x] T6 By hand: ranges such as "BYN1072–BYN1080", names such as `doc2787`, code lists in scripts and tests.
- [x] T7 `explain` for old numbers (R2).
- [x] T7b The old C# comparison data. `csharp-facts.tsv` and the `tests/parity` files are rewritten like the rest; `run-c.sha256` is
  regenerated. The weekly ddc job still builds the C# compiler, which knows only the old numbers: it runs `renumber-codes.sh --undo`
  on its checkout before `reexport-check.sh`.
- [x] T7c The documentation of R8, prepared as edits the renumbering change applies. T6 and T7c are kept outside the tree until
  T8, in `tmp/kept-038/` of the main checkout: `hand.patch` over the output of `renumber-codes.sh --write`, then `ranges.py --write` for
  ranges added since, then `finish.py` for the site index, the table of old codes and the group lines.
- [ ] T8 Last change before the 0.5.9 freeze: update the map with codes added since, post the table (R7), run, regenerate (R4), prove (R5), full suites on wp1 and in CI. `golden-commit-check.sh` refuses expected files and source in one commit, so they are two commits, landed together.

## Cost

About 31,500 tracked files mention a code, 19,000 of them under `tests/cases/lex`. Open branches conflict with it, so
`feat/bayan-cc-bundled` and other work merge first or run the tool on their own branch. Dalil, Lawh and Midad mention codes
(62, 334 and 53 times on 2026-12-23) but have no `@allow(BYN…)`, so their sources need no change to compile.
