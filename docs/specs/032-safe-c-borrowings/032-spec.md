# 032 — What Bayān takes from Safe C

Status: in progress (R1, R2, R10, R12 landed in 0.5.10 Wave 2.4; R3–R8 deferred to 0.6.0; open questions answered 2026-12-14)
Release: 0.5.10 (R1 as BYN8901 per spec 038, R2, R10, R12); 0.6.0+ (R3–R8)
Sources: `docs/design/2026-12-13-safe-c-study.md` (audit worker read of `safe-c-project/safe-c` at df7690606, with the
Neon corrections at its end); Neon's independent read (neon-think1, 2026-12-13, `tmp/research/safe-c-neon/answer.md`,
not tracked); Safe C docs `safe-c-docs/{rules,overview,trust-model,results,types,exemptions}.md`,
`safe-c-lean/README.md`; `docs/bayan-spec.md` §4.4, §9.3–9.4, §13, §17, §18, Appendix A; `docs/memory-leaks.md`;
`tests/hardening/must-reject/index.md`; `scripts/hardening/`.

## Context

Safe C is a clang fork that checks C for memory safety per file (`-fsafe-c`), with Juliet and Magma results, a Lean model
per rule and 20 blind red-team rounds. It competes with Bayān for "safe systems code that ends up as C". Two independent
reads (an audit worker, then Neon) agree on most of what is worth taking. They disagree on Juliet and on the mechanism of
necessity tests, and Neon corrected two facts in the first read (see *Decisions*).

None of this changes the language's safety rules. It adds checks of the compiler's own output, test evidence, a stricter
`unsafe`, and an opt-in FFI contract vocabulary. Nothing here conflicts with Appendix A: no `ensures`, `because` stays on
every bypass, drops stay automatic, integer overflow keeps trapping in every mode.

## Requirements

Ranked by value per effort (both reads agree on the top three).

- **R1 — A needless `unsafe` is reported (S).** An `unsafe because "…" { … }` block that contains no operation needing
  `unsafe` (the BYN8007 set: an `extern c` call, an extern constant read, `bitcast<T>`, a span's `.pointer`) gets a new
  diagnostic BYN8008 with a fix that removes the block and keeps its body. Level per OQ1. Safe C rejects an `__unsafe`
  function whose body would pass (rules.md:11-27): an escape hatch that outlives its need hides the next real one from
  `bayan audit`.
- **R2 — Exemption policy (S, docs only).** `docs/bayan-contributing.md` gains Safe C's rule (trust-model.md:31-52): no
  new checker rule or checker exemption is added because a program needs it; the program is rewritten, or the request
  becomes a spec question with a counterexample. Bug fixes to existing rules are not affected.
- **R3 — Drop reachability check in the compiler (M).** An internal pass over the lowered code, on in test and debug
  builds: every owning local and every owning temporary reaches exactly one drop or one move on every path out of its
  scope (early return, `catch`, `break`, `continue`, `switch` arms, loop conditions). A violation is an internal
  compiler error naming the value and the path, never a user diagnostic: Bayān's leaks are lowering gaps (`StrBuf`
  Q1380, `Owned<T>`, `Result` payloads, unbound `switch` move parts; `docs/memory-leaks.md`), not user mistakes. Safe C
  states the same property as reachability (safe-c-lean COVERAGE:37-41). Target: the LSan ratchet
  (`scripts/hardening/lsan-ratchet.tsv`) falls to zero rows, and each fixed category gets a `run/` case.
- **R4 — A "why this rule exists" corpus (S/M).** Every checker rule in §9.3–9.4 and §13 gets at least one minimal
  program in `tests/hardening/must-reject/` that the rule rejects, with one line naming the memory error the program
  would reach without it (use after free, double free, race). Proved once per rule on a throwaway audit branch that
  disables the rule and runs the program under ASan/TSan; the branch is not merged and the compiler ships no flag that
  turns a rule off (Neon: a kill switch is flag surface; Safe C's driver must block weakening flags). The index check
  (`scripts/hardening/must-reject-index.sh`) gains the rule name per line. This is the test form of Safe C's Lean
  `need_*` counterexamples (safe-c-lean/README.md:97-104).
- **R5 — Fuzzing reports all four outcomes (M).** A mode of the program fuzzer (`tools/fuzz/region-gen.byn`, or a new
  generator per OQ3) builds each generated program and runs it under ASan/LSan, then counts: accepted and clean,
  rejected and buggy, rejected and clean (false rejections, the ergonomic cost), accepted and buggy (must be 0). The
  numbers go into the R7 table. Safe C reports 3,169 / 13,215 / 3,616 / 0 over 20,000 programs (overview.md:199-214).
- **R6 — Real-bug reductions (M).** 20–30 small Bayān programs, each the shape of a real CVE (Magma-style: the
  library's data flow, reduced), scored compile-time rejection / runtime trap / miss. Replaces a Juliet port (see
  *Not taken*).
- **R7 — A protection and limits page (S).** One page, `site/content/` plus `docs/`, per problem class (null, bounds,
  use after free, double free, leaks, races, integer overflow, uninitialized reads, FFI): compile time / runtime trap /
  not covered, each row citing its law or test. Then a limits table with numbers (R5, R6, LSan rows, trusted-line ratio
  from `bayan audit`) and what is not covered (deadlocks, §13.10). Generated from test outputs where a number comes from
  a run. No "as safe as X" wording anywhere (Safe C's README claim beside races still found is the warning).
- **R8 — Blind red-team rounds (S per round).** Attackers get the spec and the docs only, never `src/`, and write
  programs meant to compile and then break memory safety. Each hit becomes a permanent `must-reject` or `run/` case.
  Attackers come from a different model family than the compiler's writers (Safe C flags same-model attack as a
  weakness, core-subset.md:164-165). Report holes per round, as Safe C does (34, 32, 33, 19, then 1, 1, 3, 1).
- **R9 — Moved to its own spec (2026-12-14); kept here as its input.** Opt-in `extern c` contracts (M). A small, unconditional vocabulary per extern function: `returns owned by
  <free fn>`, `out owned`, `borrows arg <n>`, `valid until next call`, `static`. Default with no contract: frees
  nothing, keeps nothing, a returned pointer borrows from the first pointer argument (Safe C types.md:72-83). An owned
  result is wrapped in a `struct unique` with that dispose, so callers need no `unsafe`. Contracts are believed only in
  files marked as audited contract files (Safe C found a hole when unmarked headers were believed, types.md:93-99), and
  `bayan audit` lists them. No conditional ("owned on success") forms.
- **R10 — Non-null traps survive the C compiler (S).** A test that compiles the emitted C at `-O2` with clang and gcc
  and shows that a NULL reaching a `T*` still traps (Safe C's Lean finding: an optimizer that drops the check brings
  the hole back, safe-c-lean/README.md:117-119).
- **R11 — Cut (2026-12-14, see *Decisions* and *Not taken*).**
- **R12 — Audit of existing checker exemptions (S).** Each exemption the checker has today (§9.4 rule 9 carve-outs and
  the rest) is disabled in turn on a throwaway branch, the corpus is run, and the exemption is labelled keep, shrink or
  remove with the programs that needed it. The branch is not merged; removals and shrinks become their own changes. R2
  stops new exemptions; this reviews the old ones (study shortlist #4).

## Not taken

| Safe C item | Why not | What would change it |
|---|---|---|
| Juliet port (study rank 2) | Juliet is C undefined behaviour built on `malloc`, `ALLOCA`, `strcpy`; in Bayān most bad cases do not compile by construction, or need C written in `unsafe`, so a port measures the porting. Safe C could not build 3,192 of 11,522 cases. | A procurement or certification ask that names Juliet |
| Lean models now | Models are separate, drift from the compiler, and §9.4 still changes | §9.4 frozen for 1.0: one small model of rules 1–10, outside the language |
| Shipped per-rule kill switches | Flag surface; R4 uses a throwaway branch instead | none |
| "A borrow is never stored", no pointers in unions | Bayān already stores borrows (§9.4 rule 8) and has safe sum types | none |
| Wrapping signed overflow | Bayān traps in every mode (§17) | none |
| `_Drop` annotations | Safe C dropped them; Bayān's drops are automatic | none |
| Conditional ownership contracts | Safe C dropped "owned on success" as too indirect | none |
| Annotated exported headers (was R11) | Bayān generates its headers, so CoreLink's cross-file disagreement cannot happen; serves clang/Safe C callers that do not exist yet | A C caller that consumes `_Nullable`/`__counted_by` asks for it |

## Diagnostics needed

- BYN8008 — needless `unsafe` (R1); `diag/` cases: an empty block, a block with only safe calls, a block whose only
  unsafe operation sits in a nested lambda (decide in the plan whether that counts), a block that needs it (no report).

## Law candidates

- **Drops are exact (R3):** for every program the checker accepts, every owning value reaches exactly one drop or
  move on every path. Proof: the R3 pass on the whole corpus plus a generator of owning values in each position from
  `docs/memory-leaks.md`, run under LSan expecting zero leaks and under ASan expecting no double free.
- **No accepted bug (R5):** for every generated program the compiler accepts, the run is clean under ASan/LSan.
- **Every rule has a reason (R4):** every checker rule listed in the spec has at least one `must-reject` entry.

## Open questions

None open; OQ1–OQ4 were answered on 2026-12-14 (see *Decisions*).

- **OQ1** — R1 level: (a) warning now, error after one release; (b) error now (Neon); (c) warning only. **Answered (a).**
- **OQ2** — Slot: (a) after 0.5.6, R1/R2/R7/R10 first (all S); (b) R3 first, because it is the path to a zero LSan
  ratchet; (c) wait until after 1.0 feature work. **Answered: (a) without R7** (order below).
- **OQ3** — R5 generator: extend `tools/fuzz/region-gen.byn` (a), or a new generator for ownership shapes (b).
  **Answered (a), with selectable profiles.**
- **OQ4** — R8 attackers: which model family and budget per round (Gemini via Neon is free; another paid family costs
  per round). **Answered below.**

## Decisions

- 2026-12-13, owner: write this spec now, schedule it later.
- 2026-12-14, owner, after a Neon review of OQ1–OQ4 (neon-think1, `tmp/memsafe/owner-asks/answer-032.md`, not tracked):
  - OQ1 (a): BYN8008 is a warning for one release, then an error. Neon picked (b); kept at (a) because Lawh and Midad
    are real downstream code with platform-specific `unsafe` (AppKit), the case Neon named as calling for (a).
  - OQ2: after 0.5.6, in this order: R2, R1, R10, then R3. R7 waits until R3, R5 and R6 give it real numbers.
  - OQ3 (a): extend `tools/fuzz/region-gen.byn` with selectable profiles (ownership alone, regions alone, both), so the
    false-rejection rate can be read per rule set and borrow+move interactions are still generated.
  - OQ4: the compiler is written by Claude, so Gemini via Neon is the routine attacker (free, each round); a second paid
    family joins at release gates only, capped at $20–50 per round, and is dropped if its first round finds nothing the
    free attacker missed.
  - R11 (annotated exported headers) is cut: Bayān writes its own headers, so CoreLink's cross-file disagreement cannot
    happen, and the readers it serves (clang, Safe C callers) do not exist yet.
  - R9 (`extern c` contracts) moves to its own spec: it is an FFI language feature with a new trusted base, not a
    hardening check.
  - Added R12 — one-time audit of existing checker exemptions (S): each existing exemption (§9.4 rule 9 carve-outs and
    the rest) is disabled in turn on a throwaway branch against the corpus and labelled keep, shrink or remove. R2 only
    stops new ones.
- 2026-12-13, Neon vs the first read: Juliet out (R6 instead), necessity tests without a shipped flag (R4), leak check
  as an internal pass not a user rule (R3). Two facts in the first read were wrong and are corrected in the study:
  Safe C forbids pointers in unions even when tagged (rules.md:59, `tagged-pointers`), and its lock checker tracks
  which locks are held (`_Requires`/`_Acquires`/`_Releases`), not lock order (rules.md:103).
