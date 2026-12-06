# Plan 005 (2026-12-06): bayan-lsp hover from the checker (A1-lite)

Status: draft for owner review; no code changed
Sources: owner decision 2026-12-06; Neon `tmp/iflet/hover-a-neon.out`; gate log `tmp/iflet/hover-strict3.gate`

## Context
Hover must show the compiler's type at the cursor, narrowed types included. Today the server has no compiler link (`editors/language-server/src/app/main.byn:1-4`, `server.byn:1-4`); hover goes through
`symbolAt` (`server.byn:324`). The textual narrowing (`isNarrowed`, `optionalTake`, `server.byn:372-475`) exists only on
`chore/worker-hover-narrow` (b26d182b08), and the compiler's path narrowing only on `feat/if-let-narrowing` (a5b208239f);
neither is in `dev` (54cc48c4c4, this plan's base). The gate found three places where that text scan disagrees with the
compiler. **This plan needs `feat/if-let-narrowing` landed first.**

What the code gives today (`dev` unless marked `@iflet`):
- **Entry.** `bayan check` → `checkCommand` (`src/driver/commands.byn:211`) → `t5Compile` (`src/driver/build.byn:229`) →
  `semantics.create`/`fromPath`/`t26Compile` → `t2Create` (`src/semantics/compile.byn:253-317`): `loadModule` (parse, imports
  recursively, `:451`, `:679`), `declare` (`:837`), `bindAll` (`generics.byn:120`).
- **In-memory text.** Supported: `withFile` and the `replaced` map (`compile.byn:208`, `:777-780`); no temp files.
- **One file against signatures.** Not supported. `bindAll` binds every function of every module (`generics.byn:185-194`),
  then whole-program passes (`inferErrorSets`, effects, regions, ownership, `:218-239`). `declare` runs in phases over all
  modules (`compile.byn:849-900`) and `t11OrderModules` renumbers ids (`:612`), so `Ctx` cannot keep imported modules and
  re-declare one.
- **Global state.** None found: no top-level `var` in `src/{semantics,parser,lexer}`; lexicon and std live in `Ctx`
  (`compile.byn:288-305`).
- **Freeing.** `General` never frees (`docs/memory-leaks.md:78`, Q31). Work is freed by running it under
  `using let arena = Arena()` / `provide allocator: arena` (`region.byn:248-249`, `build.byn:634`). The server already runs
  each message in an arena (`server.byn:42-44`). macOS keeps freed chunks charged to the process (`memory-leaks.md:78`).
- **Error recovery.** Type errors: binding continues with `errorType` (`types.byn:223`, `:315`). Syntax errors: any one in any
  loaded file stops before `declare` (`compile.byn:301-302`), so a broken file yields no types at all.
- **Narrowing.** `dev`: `let` locals and plain/`in` parameters only (`binder2.byn:697-854`). `@iflet`: paths
  (`NonNullPath`, `ctx.byn`), `narrowRead` wraps a read in a `.narrow` `BConversion` with the read's span
  (`binder2.byn:826`); `endPath` (`:890`); a `ref this`/`move this` call ends its receiver's path (`calls.byn:853-861`);
  `take` on a narrowed path returns the payload (`calls.byn:280-293`); `ref`/`out` arguments (`calls.byn:1689`);
  assignments (`endAssigned`).
- **Types and spans exist per node:** `exprType` (`bound.byn:1900`), `nodeSpan` (`:1956`), `typeDisplay` (`types.byn:815`).
  Spans are UTF-8 bytes (`src/lexer/source.byn:4`); the server works in UTF-16 units (`server.byn:717`).
- **Packaging.** Imports resolve only under the package root (`compile.byn:679-702`); `deps` is a manifest key with no
  resolver (`manifest.byn:523`). `src/semantics` uses `Rt.Internal`, which type-checks only in package `bayan`
  (`build.byn:910`, spec 029 N1). The server is built `--package editors/language-server/src` (`scripts/dist.sh:113`,
  `editor-gate.sh:26`, `memory-gate.sh:46`, `release.yml:79`) and has its own `lexer` module, which collides with `src/lexer`.
- **No timer or thread.** The server loop is a blocking stdin read (`server.byn:39-44`, `transport.byn:54`); `didChange`
  analyses synchronously (`server.byn:703-745`).

## Approach
A1-lite: the server links `semantics`; per edited file a checker entry declares the file's module closure, binds only
that file's functions inside an arena, and copies out a flat span→type table that hover reads.

Rejected:
- **A1-full** (whole-package check in-process): 9.9 s / 532 MB on `src/` against an 81 MB bound.
- **A2** (spawn `bayan check`/`types` per hover, or a resident child): same cost outside the server's RSS, 9.9 s latency, and
  `typedDump` lists declared local types only (`typed.byn:1-5`), not narrowed reads.

## Changes by area
1. **Span table API** (`src/semantics`, new `hover.byn`): `public List<ExprType> exprTypes(ref Ctx c, for FileId file)`,
   `ExprType { start, end: u32; type: string }`, sorted by start. One entry per typed value expression of the file;
   implicit conversions are skipped except `.narrow`, which **replaces** its operand's entry (same span,
   `binder2.byn:826@iflet`); Neon's "earliest emission wins ties" would pick the un-narrowed operand.
   `errorType` entries are omitted. Lookup: smallest span containing the offset.
2. **Single-file check entry** (`compile.byn`, `generics.byn`): `CompilationOptions.onlyFile: string?`. With it, `bindAll`
   binds constants, field defaults and functions of that file only, plus the instantiation work they queue
   (`generics.byn:196`), and skips `:218-239` (ownership, regions, effects, lints). Size M. Check first: whether any type
   shown depends on `inferErrorSets` (`:218`) of other files; if so those sites are omitted from the table.
3. **Signature cache**: not buildable on today's `Ctx` (see Context). Two steps:
   - 3a (S): no cache; each check re-parses and re-declares the closure, text from the workspace's buffers via `replaced`.
     Ship if T0 shows it inside budget for the server's own package and typical projects.
   - 3b (L, only if T0 demands it): a post-`declare` `Ctx` of the imported modules kept in a long-lived arena, with a
     mark/truncate over the `Ctx` tables (precedent `t42Undo`, `region.byn:268`) and `declare` split per module. The cache
     must keep imported ASTs (generic templates bind from them), so its size is the open risk.
4. **Syntax errors** (S for v1): no change to `compile.byn:302`; a file that does not parse keeps its last-good table. Neon's
   partial table for broken files needs binding broken trees (M, separate decision).
5. **LSP integration** (`server.byn`, `workspace.byn`): per open document `HoverTable { version, entries }` in its own
   arena, reset on replace. `didChange` marks the document dirty; the check runs lazily at the next hover of that document,
   or after `didChange` when it fits the latency budget (there is no timer; see Open questions). Hover: table valid for the
   current version → innermost entry; table stale → entries outside the edited range, shifted by the edit delta, else
   fallback; no entry → `symbolAt` as today with the declared type. Byte↔UTF-16 offset conversion at the boundary. Delete
   `isNarrowed`/`optionalTake` once the sessions pass. Method hover keeps `symbolAt`'s signature and takes the return type
   from the call's entry.
6. **Build/packaging** (M): the server must be compiled as package `bayan`. Move `editors/language-server/src/*` to
   `src/lsp/*` (`import lsp.server`; its `lexer` becomes `lsp.lexer`), build with `--package src src/lsp/app`; update
   `dist.sh:113`, `editor-gate.sh:26`, `memory-gate.sh:46`, `release.yml:79`, `record.sh`'s build line, structure audit.
   Sessions stay in `editors/language-server/sessions/`. No reflection is involved.

## Memory and latency budget
| Item | Budget | Measured by |
|---|---|---|
| Server peak RSS | 81 MB (`docs/bayan-roadmap.md:54`) | `/usr/bin/time -l` over a recorded session with hovers; new `bounds` block |
| One check, server package | ≤ 38 MB / 0.23 s (today's whole `check`) | T0 spike: `c.parseTime`, `c.checkTime` (`compile.byn:300`, `:315`), max RSS |
| One check, a `src/semantics` file | unknown; closure is 66k lines (semantics 49k, parser 13k, lexer 4k) | T0 spike, Linux and macOS |
| Retained table | ≤ 24 bytes + type text per expression; type strings interned per table | `bounds` block on a 4 MiB file (`maxFileBytes`) |
| Hover reply | < 50 ms with a valid table | session timing in T0 |

Above a closure cap the checker hover is off for that file and `symbolAt` answers (owner question 1).

## Tests
- Unit (`src/semantics/hover.test.byn`): table for narrowed local, narrowed field path, `take`, ended narrowing, error
  expression omitted, `.narrow` replaces operand; `onlyFile` gives the same types as a full check on the same file.
- Sessions (recorded with `record.sh`, rows in `INDEX.tsv`, L044 replays them): `hover-checker-conditional-return`
  (`return 0 if c` → `T?`), `hover-checker-bare-field-ref-this` (`clear()` on bare field → `T?`),
  `hover-checker-and-condition` (`if true && xs is not null` → `T`); plus stale-table and syntax-error fallback sessions;
  `hover-take-narrowing-shapes` re-recorded, each changed line checked against `bayan types`.
- Memory gate: new `bounds` blocks (table size; RSS after 200 edit+hover rounds stays flat), run by `memory-gate.sh:46`.
- Break tests: drop the `.narrow` replacement → and-condition session fails; skip `endPath` on `ref this` → bare-field
  session fails; remove the arena around the check → RSS block fails.

## Risks
- 81 MB may not hold for large closures; macOS never returns arena chunks, so the peak of one check is permanent.
- Building bayan-lsp now compiles the whole front end (build time, binary size).
- `onlyFile` and the full check can drift; the unit equality test is the guard.
- The source move touches release scripts on three platforms.

## Open questions for the owner
1. Is "checker hover off above a closure cap, declared type shown" acceptable, or must 3b land first?
2. Debounce without a timer: lazy check at hover, or add a stdin-ready primitive to std?
3. Move the server under `src/lsp/`, or implement `deps` resolution instead (larger)?
4. Broken file: last-good table only (v1), or partial binding of broken trees?
5. Plan number: `005` is already `2026-11-05-005-parking-lot.md`; the latest plan is 027. Keep 005?

## Task list
| # | Task | Size |
|---|---|---|
| T0 | Spike: parse+declare cost of closures (server package, `src/semantics`), decide 3a vs 3b | S |
| T1 | Land `feat/if-let-narrowing` (precondition, not this plan's work) | n/a |
| T2 | Packaging move and script updates; sessions still pass (L044) | M |
| T3 | `onlyFile` entry + equality test | M |
| T4 | `exprTypes` table + unit tests | M |
| T5 | LSP: table store, lazy check, stale shift, fallback, offset conversion | M |
| T6 | Three mismatch sessions + fallback sessions; remove text narrowing | S |
| T7 | `bounds` blocks, memory gate, break tests | S |
| T8 | 3b signature cache (only if T0 requires) | L |
