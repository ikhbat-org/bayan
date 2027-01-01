# Wave 2 Audit — Section 1: Frontend (`src/lexer/`, `src/parser/`)
Status: in progress (fix branch `fix/w2-frontend`)
Release: 0.5.11
Sources: subagent `f6c3732b-971f-4948-81ae-0ee522eeb6f4` (`Gemini Carbon (High)`) against `43005dca6c`

Verdict: **REQUEST CHANGES — 2 HIGH, 8 MED** (Wave 2 Section 1: `src/lexer/`, `src/parser/` at `43005dca6c`, post-`H1`/`M1`).

---

## Findings

1. **`W2-FE-1` [HIGH] `src/parser/stmts.byn:830,864,897,951` (`parseIf`/`parseIfLet`)**
   - **Issue:** No `enterDepth()`/`leaveDepth()` guard across `else if`/`else if let` recursion.
   - **Repro:** `if a {}` + ` else if a {}` × 50,000 (or `if let x = a {}` + ` else if let x = a {}` × 50,000) → stack overflow (and unbounded AST depth for `stmt`/`walkStmt`).
   - **Fix:** Guard `parseIf`/`parseIfLet` with `enterDepth()`/`defer leaveDepth()` or iterate `else if`.

2. **`W2-FE-2` [HIGH] `src/parser/comptime.byn:245,276,305,322,339,346,359` (`parseComptimeArm`, `parseComptimeItems`/`parseComptimeItemBody`)**
   - **Issue:** No `enterDepth()`/`leaveDepth()` guard on statement `else if` recursion or nested item-level `comptime if` blocks.
   - **Repro:** `comptime if Target.os is .linux {}` + ` else if Target.os is .macos {}` × 50,000, or `comptime if Target.os is .linux { ` × 50,000 + ` }` × 50,000 → stack overflow.
   - **Fix:** Guard `parseComptimeArm`/`parseComptimeItems` with `enterDepth()`/`defer leaveDepth()` (or iterate `else if`).

3. **`W2-FE-3` [MED] `src/parser/literals.byn:143` (`unescape`)**
   - **Issue:** `indexOf(text[i + 3..text.length], for: '}')` scans to the end of the literal on every malformed `\u{` without `}` (`lexer.byn:1042-1064` keeps them in one token) → O(N²).
   - **Repro:** `let s = "` + `\u{` × 20,000 + `"`.
   - **Fix:** Stop scan at the first non-hex rune or after 8 runes.

4. **`W2-FE-4` [MED] `src/lexer/lexer.byn:137-148` (`reorder`)**
   - **Issue:** O(N²) insertion sort calling binary-search `ccc()` on every inner step over combining marks in one non-ASCII identifier.
   - **Repro:** `a` + `\u{0300}` × 10,000 + `\u{0316}` × 10,000.
   - **Fix:** Cache `(cp, ccc)` per non-starter run and use O(k log k) stable sort.

5. **`W2-FE-5` [MED] `src/parser/stmts.byn:303,431-455` (`isWrittenLater`)**
   - **Issue:** For every keyword-less C#-style local (`T x = e`), scans to the closing `}` of the enclosing block → O(N²).
   - **Repro:** `{ ` + `i64 x = 0\n` × 10,000 + ` }`.
   - **Fix:** Collect written names once per block instead of rescanning from `p.pos`.

6. **`W2-FE-6` [MED] `src/parser/stmts.byn:807-820` (`braceLiteralAllowed`)**
   - **Issue:** Rescans `p.conditionStart..p.pos` on every `{` inside a bare condition (`patterns.byn:133`, `exprs2.byn:67`) → O(N²).
   - **Repro:** `if a == ({ x: 1 })` + ` || a == ({ x: 1 })` × 10,000.
   - **Fix:** Track bracket depth incrementally from `conditionStart` instead of rescanning.

7. **`W2-FE-7` [MED] `src/parser/decls.byn:930,946-962,1098-1112` (`parseStruct`/`namesAny`)**
   - **Issue:** `namesAny` linearly scans all `fields` per identifier in each field `requires` rule (O(F²)), and `parseStruct` sorts `rules` with O(R²) selection sort reallocating `after` each iteration.
   - **Repro:** `struct S { ` + `i64 f0 requires it > 0\n` × 5,000 + ` }` (distinct names) or `requires a\n` × 10,000.
   - **Fix:** Lookup `fields` in a `Map<string, bool>` and sort `rules` with O(R log R) stable sort.

8. **`W2-FE-8` [MED] `src/parser/decls2.byn:746,787-798` (`reportCaseCommas`/`withoutCommas`)**
   - **Issue:** Scans all `commas` inside each iteration over `cases` → O(C²).
   - **Repro:** `enum E { a0, a1, ..., a20000 }`.
   - **Fix:** Pass a single advancing index into `commas`.

9. **`W2-FE-9` [MED] `src/lexer/diagnostics.byn:302-314` (`sourceOrder`)**
   - **Issue:** O(D²) insertion sort when diagnostics arrive out of source order (e.g., `reportStateLines`, `lintBanners`, `lintLineJoins`, `lintPatterns` appended after later errors).
   - **Repro:** 10,000 `state x` lines interleaved with 10,000 syntax errors.
   - **Fix:** Replace with O(D log D) stable sort.

10. **`W2-FE-10` [MED] `src/parser/lints.byn:1152-1183` (`lintBindExits`) & `src/parser/stmts.byn:618-624` (`reportBraceless`)**
    - **Issue:** `lintBindExits` linearly searches/removes `p.bindExits` and rescans tokens through `statements[last].end` per `if` (O(B·N)); `reportBraceless` scans all `p.lexed.diagnostics` per braceless statement with a header fix (O(D²)).
    - **Repro:** N sequential `if x is { } k { f() } else { return }` or N `if (x) s`.
    - **Fix:** Index `bindExits` by span and collect used names once per block; track active fix intervals in sorted order.

---

## Scope & Verification Notes

- **Known post-`H1` note:** `src/parser/exprs.byn:534` still builds the cast fix string at each level (now capped at `512 × N` by `H1`'s `enterDepth`).
- **Checks verified:** Read-only static inspection of all files in `src/lexer/` (except generated `unicode-tables.byn`) and `src/parser/` (except `nodes.byn` body).
- **Verified clean:** `source.byn`, `dump.byn`, `types.byn` (`maxScanDepth`), `patterns.byn`, `exprs2.byn`, `M1` fix in `lints.byn:181-243`, lexer interpolation depth, and recovery loop progress.
