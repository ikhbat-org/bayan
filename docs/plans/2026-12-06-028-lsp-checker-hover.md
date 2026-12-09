# Plan 028: bayan-lsp hover from the checker (A1-lite)
Release: unscheduled

Status: draft, revised 2026-12-06 after Neon's review; no code changed
Sources: owner decision 2026-12-06; Neon `tmp/iflet/hover-a-neon.out`, review `tmp/iflet/hover-asks-neon.out`; gate log
`tmp/iflet/hover-strict3.gate`

## Context
Hover must show the compiler's type at the cursor, narrowed types included. Today the server has no compiler link
(`editors/language-server/src/app/main.byn:1-4`); hover goes through `symbolAt` (`server.byn:324`). The textual narrowing
(`isNarrowed`, `optionalTake`) exists only on `chore/worker-hover-narrow` (554ff5a194), the compiler's path narrowing only on
`feat/if-let-narrowing` (f0954604c8); neither is in `dev`. **This plan needs `feat/if-let-narrowing` landed first.**

What the code gives (`dev` unless marked `@iflet`):
- **Entry.** `checkCommand` (`src/driver/commands.byn:211`) → `t5Compile` (`build.byn:229`) → `t2Create`
  (`src/semantics/compile.byn:253-317`): `loadModule` (`:451`), `declare` (`:837`), `bindAll` (`generics.byn:120`).
- **In-memory text.** `t2Create` takes a `replaced` map read at `compile.byn:798`, but it is private: the public `create`
  (`:189-204`) passes none and `withFile` (`:208`) needs an earlier `Ctx`.
- **Roots.** The entry module is always loaded at `packageRoot` (`:294`); the assertions at `:673-674` hold by construction
  (Neon's "asserts, so siblings are needed" is half right: nothing fails, but a file checked without its directory's
  siblings and without `entryDir` (`:477-481`) is a different module than the one its importers see). `Workspace` has no
  `package.byn` discovery (`workspace.byn:505-545`). `.test.byn` files load only with `includeTests` (`:389-400`).
- **Panics the server could reach.** `t11ReadAllBytes` (`:2450`, called for imported files at `:801`); `t11DirectoryName`
  (`:2468`, only via `fromPath:135`); the instantiation panic (`generics.byn:256-263`); 78 `panic(` sites in non-test
  `src/semantics`. The server has no panic guard.
- **One file against signatures.** Not supported: `bindAll` binds every function of every module (`generics.byn:185-194`)
  and runs whole-program passes (`:218-239`); `declare` is phased over all modules (`compile.byn:849-900`).
  `inferErrorSets` does not change expression types (`errorSetsOf`, `generics.byn:1524-1528`).
- **Global state.** None: no top-level `var` in `src/{semantics,parser,lexer}`.
- **Freeing.** `General` never frees (`docs/memory-leaks.md:78`); work is freed by an `Arena` (`region.byn:248-249`);
  macOS keeps freed chunks charged to the process (same row).
- **Error recovery.** Type errors continue with `errorType` (`types.byn:223`). One syntax error in any loaded file stops
  before `declare` (`compile.byn:301-302`); broken files skip import resolution (`:583`).
- **Narrowing.** `dev`: `let` locals and plain/`in` parameters (`binder2.byn:697-854`). `@iflet`: `NonNullPath`;
  `narrowRead` wraps a read in a `.narrow` `BConversion` of the same span (`binder2.byn:826`); `endPath` (`:890`);
  `ref this`/`move this` calls end the receiver's path (`calls.byn:853-861`); `take` (`calls.byn:280-293`).
- **Per-node data.** `exprType` (`bound.byn:1900`; method groups give `errorType`, `:1948`), `nodeSpan` (`:1956`),
  resolved callee `BCall.function` (`:946-952`), locals with span and type (`typed.byn:44-52`). Spans are UTF-8 bytes
  (`src/lexer/source.byn:4`); the server holds UTF-16 (`server.byn:692`, `:715`, `:731`).
- **Packaging.** Imports resolve under one root (`compile.byn:682`, `:702`); `deps` has no resolver (`manifest.byn:523`).
  **Correction:** `src/semantics` does not need package `bayan`; it only declares `Rt.Internal` (`builtins.byn:624-673`),
  and `bench/baseline.sh:137-157` builds it as `local/bench-selfhost`. What blocks linking is the single root and the
  server's own `lexer` module name.
- **No timer or thread** (`server.byn:39-44`, `transport.byn:54`; spec 029 `029-spec.md:24-25` forbids new public
  parallel API before 027). `Io.run` runs a child to completion (`bounds.byn:85`).
- **The 81 MB figure** is a release-note row (`docs/bayan-roadmap.md:54`), not a gate; no test asserts it.

## Approach
A1-lite: the server links `semantics`; per edited file a checker entry declares the file's module closure, binds only
that file inside an arena, and copies out a flat table that hover reads.

Stated alternative, **A2-lite** (Neon): the server stays unlinked and runs the shipped sibling `bayan`
(`scripts/release/package.sh:88-92`) with a new subcommand doing `onlyFile` + `exprTypes`. Gains: process exit returns
memory on macOS, a checker panic cannot kill the server, no packaging move. Costs: `.process` capability
(`package.byn:6` has `.fs` only); a cold start per check (std re-parsed); unsaved buffers must reach the child (stdin of
`Io.run` unverified, else temp files); a table wire format; `Io.run` blocks the loop, and a long-lived child with pipes
is not available through it, so "recycled" means one process per check. T0 decides (Open question 1).

Rejected: **A1-full** (9.9 s / 532 MB on `src/`). **A2 as whole-package `check`/`types`** (same cost per call;
`typedDump` has declared local types only, `typed.byn:1-5`).

## Changes by area
1. **Root and module discovery** (server, M). For an open file: walk up to the nearest `package.byn`; root is
   `<pkg>/src` for a project (`compile.byn:157`), the manifest's own directory when it sits in the root (`src/package.byn`,
   `build.byn:217-218`), else the file's directory (script mode, `:132-149`). Entry files are every `.byn` of the file's
   directory, text from open buffers else disk, `entryDir` set, `includeTests` when the file is `.test.byn`. Files under a
   project's `tests/` (`:163-176`) are out of scope in v1 and fall back.
2. **Semantics entry** (`compile.byn`, S). `public Ctx createWith(entryFiles, packageRoot, options, replaced,
   replacedPaths, entryDir)` over `t2Create`. The server never calls `fromPath`, so `t11DirectoryName` is unreachable.
3. **Panics to errors** (M). With `options.onlyFile` set: an unreadable imported file (`:801`) reports the unknown-module
   diagnostic instead of panicking (CLI behaviour, Q571, unchanged); the instantiation panic (`generics.byn:256-263`)
   is skipped and its errors dropped. The other internal panics stay; under A1-lite one kills the server (Risks).
4. **`onlyFile`** (`CompilationOptions`, `generics.byn`, M). `t2CopyOptions` (`compile.byn:237-250`) copies it.
   `checkConformances` (`:121`) and `bindEnumArguments` (`:147-153`) run for all modules; constants, field defaults and
   functions bind for that file only, plus queued instantiation work (`:196`); `:218-239` is skipped.
5. **Table API** (new `src/semantics/hover.byn`, M). `exprTypes(ref Ctx c, for FileId file)` returns entries
   `{ start, end, type, detail }` sorted by start:
   - typed value expressions; implicit conversions skipped except `.narrow`, which replaces its operand's entry;
   - declarations: one entry at the name span of every non-temp local of the file's functions (inferred `let`, parameters,
     `for` variables, pattern and `catch` bindings; T4 confirms each is a `c.locals` row);
   - calls: an entry at the method-name token whose `detail` is the signature of `BCall.function` (or the builtin
     member) and whose type is the call's, so method hover no longer uses `typeOfReceiver` (`workspace.byn:1261`).
   `errorType` entries are omitted. Lookup: smallest span containing the offset.
6. **Signature cache.** 3a (S): none; each check re-declares the closure. 3b (L): a kept post-`declare` `Ctx` with
   mark/truncate over its ~60 tables (`ctx.byn:500-692`), retaining imported ASTs. Neon: 3b is fragile and keeps RSS
   high; prefer A2-lite when 3a misses the budget.
7. **Syntax errors** (v1, S): a file that does not parse keeps its last-good table; see Open question 4.
8. **LSP integration** (`server.byn`, `workspace.byn`, M). Per open document a `HoverTable { version, entries }` in its
   own arena. `didChange` marks it dirty and records the lowest edited offset; the check runs lazily at the next hover.
   If the check fails, **only entries ending strictly before the lowest edited offset are served**; everything at or
   after falls back to `symbolAt` with the declared type (an edit can change narrowing below it). No entry → `symbolAt`.
   Byte↔UTF-16 conversion at the boundary. Delete `isNarrowed`/`optionalTake` once the sessions pass.
9. **Build/packaging** (A1-lite only, M). Minimum: one root holding `semantics`, `parser`, `lexer` and the server, with
   the server's `lexer` no longer named `lexer`. Move `editors/language-server/src/*` to `src/lsp/*` (`import lsp.server`,
   `lsp.lexer`), built `--package src src/lsp/app`. Coupled files: `scripts/dist.sh:113`, `release.yml:79`,
   `editor-gate.sh:26-29` and `editor-gate.test.sh:54-56`, `memory-gate.sh:46` with `docs/memory-leaks.md:112` (parity
   enforced by `memory-gate.test.sh:19-25`, `:74`), `record.sh`'s build line, and `scripts/test.sh:145-149`, which scans
   `src/*/*.byn` and would miss `src/lsp/*/*.test.byn`. Under A2-lite this whole item is replaced by the new subcommand.

## Memory and latency budget
| Item | Budget | Measured by |
|---|---|---|
| Server live memory | 81 MB (historical figure; this plan adds the first assertion) | `residentKb` (`bounds.byn:72-85`): macOS `vmmap --summary` footprint minus empty/fragmented zones, Linux `ps -o rss`; not `/usr/bin/time -l`, which keeps freed chunks |
| One check, server package | ≤ 38 MB / 0.23 s | T0: `c.parseTime`, `c.checkTime` (`compile.byn:300`, `:315`), `residentKb` |
| One check, a `src/semantics` file | unknown; closure 66k lines | T0, Linux and macOS |
| Retained table | ≤ 32 bytes per entry, type and detail strings interned | new `bounds` block on a 4 MiB file |
| First hover after an edit | < 500 ms (owner 2026-12-06) | T0 session timing; over budget → measure first, then reevaluate the design with the owner |

### T0 results (2026-12-09, macOS, dev a3ddaf2851 stage1)
`onlyFile` was emulated in a scratch copy (`tmp/hover-t0/copy`): bind only the named file's functions, keep the
instantiation loop, skip the whole-program passes (`generics.byn` inferErrorSets … summarizeRegions), run the
per-function analyses for that file only. Timings are from `fromProject` in-process, 3 runs each (spread ≤ 3 ms);
memory is `residentKb` before and after one check.

| Check | Parse | Declare | Bind | Total | Memory per check |
|---|---|---|---|---|---|
| Full `src/semantics` (81 files) | 88 ms | 21 ms | 3665 ms | 3.8 s | +255 MB |
| onlyFile `semantics/region2.byn` | 87 ms | 20 ms | 64 ms | 174 ms | +127 MB |
| onlyFile `semantics/express2.byn` | 87 ms | 21 ms | 60 ms | 172 ms | +131 MB |
| onlyFile `parser/parser.byn` | 24 ms | 5 ms | 12 ms | 42 ms | +43 MB |
| onlyFile server `server/server.byn` | 9 ms | 2 ms | 26 ms | 39 ms | +20 MB |
| Child `bayan check` server package | | | | 0.14 s | 39 MB footprint |
| Child `bayan check --package src src/semantics` | | | | 3.66 s | 334 MB footprint |

- Memory is not returned between checks in-process: twelve onlyFile checks took the process from 269 MB to 986 MB.
  A1-lite would need the arena (plan item 7) before it is bounded at all.
- **Applying owner decision 1:** `src/semantics` meets the latency bar (172 ms < 200 ms) but not the memory bar
  (+130 MB > 81 MB), so the rule picks **A2-lite** (child per check). Q3 (linking) then needs neither (a) nor (b).
- Decision 2 holds on macOS: the worst onlyFile check is 174 ms, under 500 ms with room for a child's start.
- Caveat: skipping the whole-program passes may change what the per-function passes report (effects, region
  summaries); T0 measured cost, not diagnostic equality. The equality test in *Tests* still guards that.
- Open: the same numbers on Linux (wp1), and the child's onlyFile time once `check --only-file` exists (T1).
- Found: `bayan check` on the server package fails BYN6004 (`workspace.byn:1539`, `:1547`, `process` not declared).

## Tests
- Unit (`hover.test.byn`): narrowed local, narrowed field path, `take`, ended narrowing, `.narrow` replaces operand,
  each declaration kind, call `detail` on a narrowed and a generic receiver, error expression omitted; `onlyFile` types
  equal a full check's; a generic instantiated from another file does not panic; an unreadable import is a diagnostic.
- Sessions (`record.sh`, `INDEX.tsv`, L044): `hover-checker-conditional-return` (`T?`),
  `hover-checker-bare-field-ref-this` (`T?`), `hover-checker-and-condition` (`T`); stale table (hover before and after the
  edit point); file opened broken; file with no `package.byn`; `.test.byn` file; `hover-take-narrowing-shapes`
  re-recorded and compared with `bayan types`.
- Memory gate: `bounds` blocks for table size and for flat live memory over 200 edit+hover rounds.
- Break tests: drop the `.narrow` replacement; skip `endPath` on `ref this`; serve entries after the edit; remove the
  arena. Each fails a named session or block.

## Risks
- A1-lite: a checker panic ends the server; one large check's peak stays charged on macOS; the build now compiles the
  whole front end.
- `onlyFile` and the full check can drift; the equality test is the guard.
- A2-lite: cold start per check may miss 250 ms.

## Owner decisions (2026-12-06)
1. Large closures: **measure, then pick** (Neon's rule): T0 measures in-process and child; in-process if `src/semantics`
   fits the memory and latency budget, else A2-lite; never a cap that shows the un-narrowed type, never 3b.
2. Debounce: **lazy at hover**, edits buffered in `Transport.input` coalesced first. The wait must stay under 500 ms; if T0
   shows more, stop and reevaluate the approach with the owner before T2.
3. Linking (in-process only): **move the server to `src/lsp/`**.
4. Broken file: **guarded partial binding** (T9 is in scope, with its fuzz task).

## Questions as asked
1. **Large closures.** (a) 3a with a closure cap above which the declared type is shown; (b) 3b signature cache;
   (c) A2-lite child. Neon: 3a uncapped if T0 fits 81 MB and 200 ms on `src/semantics`, else (c); never (a) or (b).
2. **Debounce.** (a) lazy at hover; (b) a std stdin-ready primitive. Neon: (a); (b) is API that spec 027 supersedes.
   Neon's third option, coalescing edits already buffered in `Transport.input` (`transport.byn:16-18`), is compatible.
3. **Linking.** (a) move the server to `src/lsp/`; (b) implement `deps`. Neon: (a) if in-process, but prefers A2-lite,
   which needs neither.
4. **Broken file.** (a) last-good table only; (b) partial binding. Neon: guarded (b): apply `compile.byn:302` per file,
   keep imports past `:583`, skip broken declarations. (a) gives nothing for a file opened broken or with a broken
   sibling. Sized M with a fuzz task; not in v1 unless chosen.

## Task list
| # | Task | Size |
|---|---|---|
| T0 | Spike: `onlyFile` cost on the server package and `src/semantics`, in-process and as a child; decide Q1/Q3 | S |
| T1 | Land `feat/if-let-narrowing` (precondition) | n/a |
| T2 | `createWith` entry; `onlyFile` with kept passes and option copy | M |
| T3 | Panics to errors (unreadable import, instantiation) + tests | M |
| T4 | `exprTypes`: expressions, declarations, call detail | M |
| T5 | Server: root/module discovery, table store, lazy check, before-edit rule, fallback, offset conversion | M |
| T6 | Packaging move and coupled gates (A1-lite), or `bayan` subcommand and `.process` (A2-lite) | M |
| T7 | Sessions; remove text narrowing | S |
| T8 | `bounds` blocks, memory gate, break tests | S |
| T9 | Partial binding of broken files (owner chose Q4b) + fuzz task | M |
