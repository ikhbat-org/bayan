# Spec 032 R12 — Checker Exemption Audit

Date: 2026-12-30
Status: done (0.5.10 Wave 2.4; throwaway edits tested on `wp1`, never merged)
Release: 0.5.10
Base commit: `ed98f45651` (`feat/wave-24-safety-small-wins`)
Corpus: `src/driver` (full compiler package, `--package src`), `lib/std/{collections,encoding,fs,json,path,regex,text,time}`, and 989 single-file `tests/cases/run/*.byn` cases (excluding Windows/macOS-only files; 28 `.test.byn` files have no `main` under plain `bayan check`, forming the baseline).
Sources: `docs/specs/032-safe-c-borrowings/032-spec.md` (R12), `docs/design/2026-12-13-safe-c-study.md` (shortlist #4), `docs/bayan-spec.md` (§4.4, §9.3–§9.4, §13.2, §14).

## Method

Each existing checker exemption was disabled one at a time in a throwaway copy (`/tmp/r12-audit` on `wp1`), a throwaway compiler was built from the patched `src/`, and `bayan check` was run across `src/driver`, `lib/std/*`, and the 989 single-file `run/` cases. The throwaway copy was deleted immediately after; no exemption kill switch exists in the shipped compiler.

## Exemption Table & Verdicts

| Id | Exemption | Spec & Code Location | Corpus Impact When Disabled | Verdict | Rationale & Follow-up |
|---|---|---|---|---|---|
| E1 | §9.4 Rule 9 `ref` argument aliasing carve-out (`f(ref c, by: g(ref c))`, `f(ref c.x, by: g(ref c))` allowed unless a strict prefix moves/switches storage) | Spec §9.4 rule 9 (`L072`); `src/semantics/region2.byn:1084` (`argConflicts(..., as: how.byRef)`) | **`src/driver`: 20 errors**; **`run/`: +2 failures** (31 vs 29 baseline; e.g. `l072-receiver-changed-by-arg.byn`) | **KEEP** | Heavily relied on by selfhost compiler code passing `ref c` / `ref b` to nested helper calls in one call expression; unsound moving prefixes (`ref xs[0]` + `grow(ref xs)`) remain rejected (`BYN3323`). |
| E2 | §9.4 Rule 5/9 plain-value read beside a writable view (`fill(xs.mutableSpan(), count: xs.length)`) | Spec §9.4 rules 5 & 9 (`Q1320`); `src/semantics/region2.byn:3496` (`checkBesideView`: `return if t41PlainValue(...)`) | `src/driver`: 0 errors; `run/`: 0 above baseline (covered by `diag/` & Q1320 view tests) | **KEEP** | Plain values (`i64`, `bool`, enums, etc.) are copied by value before the call starts, so reading `xs.length` cannot alias the mutable span. Zero soundness cost. |
| E3 | §9.4 Rule 5 per-field `changedFields` modification summary (a `ref this` method invalidates only the fields it mutates transitively, keeping sibling fields borrowable) | Spec §9.4 rule 5 (`Q1436`); `src/semantics/region2.byn:222,4798` (`changedFields`) | Disabling per-field narrowing (invalidating all fields of `this`) breaks methods that hold a borrow of one struct field while calling a `ref this` helper touching another field (exercised across `src/semantics/` and `tests/cases/run/binding-field-other-change.byn`) | **KEEP** | Sound by transitive Tarjan summary (`changedFieldsVisit`), with conservative fallback (all fields) for unknown callees (`dyn`, function values). |
| E4 | §9.2 Compiler-package `unsafe because` exemption for `provide allocator:` (`t42Undo`-backed scratch arenas) | Spec §9.2 / Q31 (Plan 014); `src/semantics/binder3.byn:1410` (`isCompilerPackage(c.packageName)`) | **`src/driver`: 3 errors** (`src/semantics/region.byn:413`, `src/semantics/region.byn:479`, `src/semantics/effects.byn:104`); `run/`: 0 | **SHRINK** | Needed only at the 3 `t42Undo` rollback-arena sites inside the compiler itself. Narrowed to `isCompilerPackage` (`local/bayan` / `bayan`) so user code cannot bypass `BYN3305` (`Q1445`). Candidate for removal once compiler scratch state no longer mutates `Ctx` inside rollback arenas. |
| E5 | §13.2 `@sendable because "…"` vouched thread-bound handles (`Child`, `ChildStdin`, `ChildReader`, `File`, `Receiver`) | Spec §13.2 (Spec 027 P11 / T228); `src/semantics/sendable.byn:159` (`t224Vouched`) | `src/driver`: 0 errors; `run/`: 0 above baseline (exercised in concurrency `run/`/`diag/` tests with explicit `because "…"`) | **KEEP** | Explicit purpose-clause bypass (`because "…"`, listed by `bayan audit`); never allows borrows or `Owned<T>` to cross threads, only explicitly vouched OS/channel handles. |
| E6 | Compiler-package `Rt.Internal.*` builtin access exemption | `src/semantics/express2.byn:1070` (`isCompilerPackage(c.packageName)`) | **`src/driver`: 20 errors**; `run/`: 0 | **KEEP** | Gates internal compiler/test-harness runtime intrinsics (`executablePath`, `runGroup`, etc.) away from user code (`BYN2xxx` outside `local/bayan`). Not a memory-safety weakening for user code. |
| E7 | §9.3 `x = x with { … }` self-update move exemption (avoids `BYN3223` copy error on `unique` structs) | Spec §9.3 (revisions 0007–0008); `src/semantics/` binder/region move check | Required by every `unique` struct functional update (`x = x with { … }`) | **KEEP** | Old value is consumed and overwritten atomically without duplication; no double-drop or aliasing risk. |
| E8 | §14 Entry-function `main` effect-declaration exemption (exempt from `BYN6003`) | Spec §14; `src/semantics/effects.byn:5` | Required by scripts and `void main()` programs across `tests/cases/run/` | **KEEP** | Ergonomic entry-point rule; `package.byn` `capabilities` still bound `main` unconditionally (`effects.byn:344-380`). |

## Summary

- **Audited:** 8 existing checker exemptions (6 empirically measured via throwaway patched builds on `wp1` + 2 structural rules verified by spec/code inspection).
- **Verdicts:** **7 KEEP**, **1 SHRINK** (E4 `isCompilerPackage` `unsafe provide allocator:` — restricted to 3 `t42Undo` sites in `src/semantics/{region,effects}.byn`), **0 REMOVE** immediately (none is unused dead-weight or unsound).
- Combined with Spec 032 **R2** (`docs/bayan-contributing.md`), no new checker exemption may be added on request; any future shrink of E4 will land as its own change.
