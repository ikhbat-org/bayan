# Per-module C emission and a content-hashed `.o` cache in `bayan build`

Snapshot: 2026-12-19, design before code (release 0.5.8, decision 032 item "per-module C emission and the `.o` cache";
plan `docs/plans/2026-12-16-057-060-lawh-bayancc-filc-roadmap.md` §3 rows 2 and 5; row 3, the fiber-parallel compile, is a
follow-up that this design makes possible). Open questions: Q1410. Review: Neon (not yet reviewed, see *Open questions*).

## Today

- `build.byn` `t5Source` → `emitter.t12Emit` → `cprint.emit` (`src/emitter/cprint/program.byn:8`, `t6Run` :29) writes one
  translation unit in this order: link comments, `#include "bayan-rt.h"`, `static const char byn_file_N[]` (one per source
  file), enum typedefs, types, `cc.statics` (enum names, `const` arrays, channel typedefs) and `byn_symtab`, the error table
  (`byn_errors`, `byn_w_error`, `byn_exit_codes`), mutant/coverage tables, function prototypes, helper prototypes, vtables,
  helper bodies (`static … bynh_*`, deduplicated per program in `cc.helpers`), function bodies (external linkage), `main`.
  Two text passes run on the whole text: `t6SymbolIndexes` (literal indexes known only once every literal is seen) and
  `t6ResolveResets`.
- `cache.byn` `t9BuildCached` (:396) keys the whole C text with `t9Key` (:327: compiler version, mode, `--cpu`, target, cc
  command, cc identity, flags, runtime header and source, C text), looks up `<cache>/programs/<key>/`, and on a miss compiles
  the TU and links it with the cached runtime object `<cache>/runtime/<rkey>/bayan-rt.o` in one cc call (`t9Compile`).
- `programs/` and `runtime/` share one LRU cap (`evict`, :995): `$BAYAN_CACHE_MAX_MB` (2048) and 4000 entries, nothing younger
  than 10 minutes removed; staging under `tmp/` is swept; `CACHEDIR.TAG` in the cache dir (memory-leaks.md rule 3).
- Size of the problem: `bootstrap/bayan.c` is 22.4 MB; about 1.2 MB of it precedes the first helper body (types, statics,
  prototypes), 1,599 static helpers follow. `src/` has 16 modules but two hold most of the code: `semantics` ~64k lines,
  `driver` ~50k, `parser` ~15k, `emitter` + `cprint` ~18k, the rest < 5k each.

## Units

A unit is a module (`c.moduleOrder`), not a file: 16 TUs for `src/`, each parsing the shared header once. A per-file split
(156 TUs for `src/`) would multiply the 1.2 MB header parse 156 times and is left for after the measurement below. Because
`semantics` is ~42% of the code, an edit there still recompiles ~42% of the C: the realistic gain for a one-file edit in
`semantics` is ~2x on the C compile, larger for edits in small modules. The plan's "~10x" needs per-file units or splitting
large modules into chunks of functions; the measurement decides (Q1410 c).

Emitted files, under the build's staging dir and in `--emit-c --split-c` output `c/`:

| File | Holds | Changes when |
|---|---|---|
| `bayan-prog.h` | link comments, `#include "bayan-rt.h"`, `<math.h>`, `<stdlib.h>`, `BYN_CSYM`, enum typedefs, all types, `extern` declarations of `byn_symtab`, `byn_errors`, `byn_exit_codes`, `byn_file_N`, every function prototype (external), every helper prototype (external, `bynh_*`), vtable `extern` declarations | any type, signature, helper set, literal count or source file set changes |
| `prog-helpers.c` | helper bodies and vtables, once, with external linkage (today `static`) | the helper set changes |
| `prog-data.c` | `byn_file_N`, `byn_symtab`, `cc.statics`, the error table, mutant/coverage tables | literals, files, error variants change |
| `m-<module cName>.c` | the bodies of the functions whose owner is that module, `#include "bayan-prog.h"` | that module's bodies change, or a global number they embed (below) |
| `prog-main.c` | `main`, test functions, extern/export wrappers, generic instantiations | almost every build (it is small) |

Helpers become external (`bynh_*` are already program-unique names) so that each helper is compiled once, not once per TU;
keeping them `static` in the header would compile 1,599 bodies 16 times. Vtables likewise. Generic instantiations go to
`prog-main.c`, since the module that instantiates them is not the module that declares them and their set changes with
callers anywhere.

### Global numbering (the hit-rate risk)

A module's C text must depend only on that module's code, or every edit misses every TU. Today three numberings are global:

1. **Literal indexes** (`t6SymbolIndexes`): one new string literal anywhere shifts the index of every later literal. Split
   mode emits each literal as `byn_sym_<hash>` (a SHA-256 prefix of its bytes, declared `extern` in the header, defined in
   `prog-data.c`), so a module's text names its literals by content.
2. **`byn_file_N`**: numbered by first use. Split mode names it `byn_file_<hash of path>`.
3. **Error variant codes** (`c.errorVariants[v].code`, written as integers in bodies): a new variant renumbers later ones.
   Split mode writes `BYN_ERR_<module>__<variant>` and defines the values in `bayan-prog.h`. The header then changes with the
   error set, which already recompiles everything; acceptable for phase 1, measured.

Any other number that leaks across modules (temp counters, lambda and closure numbering, vtable indexes) is found by a test:
build `src/` split, change one function body in `lexer`, emit again, and require every `m-*.c` other than `m-lexer.c`
byte-identical. That test is the acceptance gate for the split itself.

The header still changes on every new type, signature or helper. Because every TU includes it, the per-TU key includes the
header's hash, so such an edit misses all units. Phase 1 accepts this and measures how often it happens on real `src/`
history (replay the last 100 `src/` commits, count header changes). Phase 2, if needed: per-module headers holding only the
declarations a module references (the emitter knows its references).

## Cache key and entries

- **Program key** (unchanged meaning): `t9Key` over the split texts joined with `\0<name>\0` separators, plus `split` in the
  mode field so a split and a whole build never share an entry. A full hit skips every compile exactly as today.
- **Object key**: SHA-256 of `version` (compiler) `\0` mode `\0` `--cpu` `\0` target `\0` cc command `\0` cc identity
  (`t9CompilerIdentity`) `\0` flags `\0` `BYN_RUNTIME_VERSION` and the hash of `runtimeHeader` `\0` hash of `bayan-prog.h` `\0`
  the unit's C text. The runtime source is not in the object key (objects only see the header); the program key keeps it.
- **Location**: `<cache>/objects/<okey>/unit.o` with `unit.o.sha256`, written in staging and renamed in, read through
  `t9LookupEntry` (integrity check, damaged entry removed), as `runtime/` does.
- **Bounds** (rule 3): `objects/` joins the shared LRU of `programs/` and `runtime/` under `$BAYAN_CACHE_MAX_MB`, so total
  bytes stay at one cap; the entry cap becomes 4000 programs + runtime and a separate 20,000 objects (a split `src/` build
  adds ~20; 20,000 holds ~1000 builds, the order of the program cap), nothing younger than 10 minutes evicted (a concurrent
  link still needs its objects), staging swept as today. A `bound:` test in `src/driver/bounds.byn` fills `objects/` past
  both caps and checks eviction. `bayan cache stats` / `clean` count `objects/`.
- **Link**: on a program miss, each unit is looked up, misses compiled with `-c` into staging, stored, then one cc call links
  the objects and `bayan-rt.o` into `programs/<key>/`. Row 3 later runs the misses in a `scope` with a `Channel<ModuleJob>`.
- An object vanishing between lookup and link (another build evicted it) is a miss: the existing 037-fix-0 retry loop
  (`t9Attempts`) covers it.

## Correctness risks

- **Static helpers**: made external in split mode; their names are already unique per program, and per program is the only
  scope that matters because objects never mix programs unless the key matches the same header. Two objects from different
  builds with the same header hash have identical helper prototypes, so they link consistently.
- **One definition rule**: generic instantiations and helpers are defined once (`prog-main.c`, `prog-helpers.c`), never in a
  module TU. A unit that would need a private `static` (e.g. a per-function literal array) keeps it `static` in its own TU.
- **`#line`**: unchanged; directives name source paths, so the text (and key) already differs per path, and moving a tree
  misses the cache, as today. Debug objects (`-g`) embed the compile directory: compile with the working directory set to a
  fixed per-cache dir, or pass `-fdebug-prefix-map=<staging>=.`, so a cached object's bytes do not depend on the staging name.
- **Inlining loss**: today cc sees the whole program and inlines across modules at `-O2`. Split mode loses that across units
  (and for helpers, which are now in their own TU, which matters more: `bynh_at_list_*` and friends are hot). Options, to be
  measured: keep small hot helpers `static inline` in the header (cost: parsed per TU), or `-flto` (moves codegen into the
  link, which removes most of the incremental gain), or split only in `debug` mode (`-O0`, nothing to lose).
- **Ownership checks / coverage / schemata**: `--coverage`, `--schemata-files` and mutant builds fall back to the whole TU
  (their counters and selectors are global tables); `--split-c` is ignored with a verbose note.
- **Windows**: object suffix stays `.o` (zig cc and clang accept it); paths under `<cache>/objects/<64 hex>/` stay well below
  MAX_PATH; the rename into the cache uses `replaceFile`'s retry loop for files held by antivirus; command lines grow with 20
  objects, far below the 32 KB limit, but per-file units would need a response file (`@args`).
- **Default path**: with the flag off, `t5Source`, `t9Key` and `t9BuildCached` run exactly as today, so `emit-c/` and `emit/`
  expected output does not change. A golden test checks one `emit-c` case byte-identical with the flag off.

## Phase 1 as built (2026-12-19)

- Emitter: `emit(..., split: true)` (`cprint/program.byn` `t6SplitUnits`) returns the units joined, each after a
  `/*@bayan-unit:<name>*/` line: `bayan-prog.h`, `prog-data.c`, `prog-helpers.c`, `m-<module cName>.c` (in the order of
  their first body), `prog-main.c` (tests, generic instances, `@exportC` wrappers, `main`). `cc.statics` is split by text
  (finding 2): `typedef`/`extern … __asm__` go to the header, `static const` data to `prog-data.c` with an `extern`
  declaration; `byn_symtab_len` (finding 3); `byn_errors`, `byn_exit_codes`, `byn_w_error` external (finding 5); helpers and
  vtables external in `prog-helpers.c`, `static inline` helpers and extern wrappers stay in the header (finding 5);
  `#line generated` names the unit (finding 6). Mutant and coverage builds stay one unit.
- Not built yet: content-named literals, `byn_file_<hash>` and `BYN_ERR_*` (literal indexes stay integers, so finding 4
  does not arise yet); a new literal or file anywhere still misses every unit that uses a later index. `--emit-c --split-c`
  prints the joined text instead of writing `c/`. `bayan cache stats`/`clean` do not count `objects/` yet; no `bound:` test.
- Driver: `--split-c` (build, run) or `BAYAN_SPLIT_C=1`; each unit compiles as `unit.c` → `unit.o` in its own staging dir
  with `-ffile-prefix-map=<work>=.` into `<cache>/objects/<okey>/` (key as above); the zig trim covers `unit.c`/`unit.o`
  (finding 1); `objects/` is evicted with its own 20,000-entry cap and the bytes programs and runtime objects leave under
  `$BAYAN_CACHE_MAX_MB`; a failed link with a vanished object or runtime object looks every unit up again (finding 8).
  `-v` prints `objects: N compiled, M reused`. Test: cli `ASplitBuildRecompilesOneUnit-split{,-2,-3}`.

### Measured (bayan-test01, 12 cores, one run each, serial compiles, `safe`)

`build --mode safe --package src src/driver` with this commit's stage 1, empty cache per mode (`scripts/bench/split-c-measure.sh`):

| | cold | edit in `lexer` body | then edit in `semantics` body | binary |
|---|---|---|---|---|
| whole TU | 84.7 s | 77.0 s | 74.5 s | 39.2 MB |
| `--split-c` (13 units) | 71.6 s | 13.0 s (1 of 13 compiled) | 35.9 s (1 of 13 compiled) | 27.9 MB |

Times include parse, check and emit (~10 s). The split-built compiler emits the same C as the whole-built one for
`run/arc-share-drop.byn`. Runtime speed of the split-built compiler (plan item 5) is not measured yet; the smaller binary
suggests less inlining, which item 5 has to price before any default change.

### Per-unit headers (phase 2, built 2027-01-02)

Each `<unit>.c` includes its own `<unit>.h`, and the object key hashes that header instead of `bayan-prog.h`, which now
holds only the link comments. `splitHeader` (`split.byn`) takes from the program's declarations those the unit's text
reaches, in an order that does not depend on the program, so a module that two programs share has one object. Every header
holds `struct byn_err`: its size depends on the payloads of the whole program, so a program that changes its layout misses.
`BYN_ERR_*` are `extern const uint32_t`, defined in `prog-data.c`; the error-code `switch`es are `if` chains in split mode.
`byn_errors`, `byn_exit_codes` and `bayan-rt.h` are unchanged.

### Follow-ups (phase 2, before any default change)

1. Content-named literals (`byn_sym_<hash>`), `byn_file_<hash>` and `BYN_ERR_*` codes, with finding 4's if/else chain for a
   `Symbol` `switch`; then the "one body changed, other units byte-identical" acceptance test over `src/`.
2. `bayan cache stats` / `clean` counting `objects/`, and a `bound:` test for `objects/` eviction.
3. Runtime speed of the split-built compiler (plan item 5) against the whole-built one; `--emit-c --split-c` writing `c/`.

## Performance measurement plan

On wp1 and mb1, `bayan build --package src` with the stage-0 compiler, cache cleared, three runs each, median:

1. Cold build: whole vs split (split pays 16 header parses and a link; expected a little slower serial, faster with row 3).
2. Warm, nothing changed: both hit `programs/` (sanity).
3. One body edited in `lexer`, `parser`, `semantics`, `driver`: whole vs split C-compile time.
4. One new type in `semantics` (header change): split must not be slower than whole by more than 10%.
5. Runtime cost of the split-built compiler: `emit-c` over `tests/cases/emit-c` and `bayan build --package src` time with the
   split-built stage-1 vs the whole-built one; binary size. A slowdown over 3% in `safe` keeps split to `debug` mode or to
   dev builds only.
6. Hit-rate replay over the last 100 `src/` commits (how many units miss per commit).

## Opt-in for 0.5.8

`bayan build --split-c` and `bayan run --split-c` (not in `usageText` until measured, as `--schemata-files`), and
`BAYAN_SPLIT_C=1` for `scripts/dev.sh build`. Default off. `--emit-c --split-c` writes the unit files to `c/` instead of
`main.c`. The default switches only after the measurements above, by an owner decision.

## Tests

- `cli/` case: build a two-module program with `--split-c -v` twice in one cache; the second run, after touching one
  module's body, reports one unit compiled and the others reused (a verbose `objects: N compiled, M reused` line).
- `run/` case: a split build of a program with helpers, vtables, generics, error variants and literals in several modules
  runs and prints the same output as the whole build.
- Unit test (driver): the "one body changed, other units identical" check above.
- `bound:` test for `objects/` eviction.

## Open questions (for Neon's review)

Neon review was not reachable from this worker; these are Q1410 in `docs/bayan-questions.md`:

a. Module units vs per-file units vs size-capped chunks for phase 1 (this design: modules, then measure).
b. Helpers external in `prog-helpers.c` vs `static inline` in the header (inlining vs parse cost).
c. Whether split mode is limited to `debug` builds until LTO/inlining loss is measured.
d. Separate object entry cap (20,000) vs counting objects in the 4000-entry cap.
e. Whether `--split-c` should also be a `package.byn` setting, or flag/env only.

## Review (Neon, 2026-12-19)

Verdict: **go with changes**. Each finding was checked against the code; the design changes as follows.

1. HIGH, zig cache leak: `zigDriverObject` / `zigTrimManifests` (`src/driver/cache.byn:1103`, :1139) trim only the
   entries of `main.o`/`bayan-rt.o` and `main.c`/`bayan-rt.c`. Change: every unit is compiled as `unit.c` → `unit.o` in its
   own staging dir, so zig's cache sees one file name, and the trim includes `unit.o`/`unit.c`.
2. HIGH, `cc.statics` is mixed: typedefs, `extern … __asm__` declarations and `static const` data (`fiber.byn:243`, :608,
   :639, :794, :837; `channel.byn:120`; `data.byn:82`). Change: statics carry a kind; declarations (typedefs, asm externs) go
   to `bayan-prog.h`, data definitions to `prog-data.c` with an `extern` declaration in the header.
3. HIGH, `sizeof byn_symtab` (`program.byn:406`, :579) is invalid on an incomplete `extern const byn_str byn_symtab[]`.
   Change: `prog-data.c` defines `const uint32_t byn_symtab_len`, the header declares it, split mode uses it.
4. MED, `byn_sym_<hash>` externs are not integer constant expressions. Change: if a `Symbol` `switch` emits `case` labels,
   split mode emits an if/else chain for it (to check in `cprint/expr.byn` when built).
5. MED, `static inline` helpers (`builtin.byn:38`, `common.byn:282`, :356) and `byn_w_error` (`program.byn:53`): dropping
   `static` from `static inline` leaves a C99 inline with no external definition. Change: `static inline` helpers stay
   `static inline` in `bayan-prog.h` (they are tiny); plain `static` helpers and `byn_w_error` become external in
   `prog-helpers.c` / `prog-data.c`.
6. MED, `t6ResolveResets` hardcodes `"main.c"` (`program.byn:464`). Change: it takes the unit's file name.
7. MED, `t9EvictOldest` sorts by insertion, O(N²) (`cache.byn:1268-1277`), too slow at 24,000 entries. Change: a stable
   bottom-up merge sort of the indices (done first, standalone); flat object dirs are sized without the recursive
   `t9TreeSize`.
8. LOW: debug objects use `-ffile-prefix-map=<work>=.`; the 037-fix-0 eviction retry in `t9Compile` (`cache.byn:784`) covers
   every cached `unit.o`, not only `bayan-rt.o`.

Answers to Q1410 (Neon's recommendation; the owner decides):

a. Module units first, then measure.
b. Helpers external in `prog-helpers.c`; hot tiny ones promoted to `static inline` only if the benchmark regresses by more than 3%.
c. `--split-c` is allowed in every mode while opt-in; default-on later only for `debug`, unless `safe` stays within 3%.
d. A separate 20,000-entry cap for `objects/`, sharing `$BAYAN_CACHE_MAX_MB`, once the sort fix (7) is in.
e. Flag and env only (`--split-c`, `BAYAN_SPLIT_C`), no `package.byn` setting.
