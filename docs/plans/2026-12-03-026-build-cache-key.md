# Plan 026: a build-cache key before the front end

Status: draft
Release: unscheduled (after spec 020; before spec 029)
Sources: owner 2026-12-02 pick (k) (`tmp/asks/2026-12-02-owner-asks.md` item 1); `src/driver/cache.byn` `scriptKey`, `lookupScript`, `compilerBuild`; `src/driver/build.byn` `runProgram`, `t5Compile`, `t5ModuleFiles`

## Goal

`bayan run` and `bayan build` skip the front end (lex, parse, check, lower, emit C) when nothing it would read has changed. Owner's rule: the key covers the hashes of every transitive import including std, the flags, the target and the compiler binary's identity; any miss falls through to the front end, which then runs exactly as today.

## Today

- `runProgram` (`build.byn:557`) already keys single-file scripts before the front end: `scriptKey` hashes `version`, `compilerBuild()`, mode, `targetHost()`, the script's bytes and its full path. `lookupScript` follows a pointer file in `t9Scripts()` to a program key and its executable.
- A script that imports a module of its own is never remembered (`ownModules`), and `bayan build` and project runs have no pre-front-end key at all: the program cache (`t9Build`) keys the emitted C, so the front end runs every time.
- `compilerBuild()` (`cache.byn:1215`) is a stub returning `CompilerVersion` only (Q1112, Q1148: no builtin gives the running executable's path). Two dev compilers with one version share keys. That is a soundness gap for the existing script key and blocks this plan.

## Design: a recorded input manifest (two-level key)

The front end decides what it reads only by reading (imports name modules; a module is a directory listing), so the full key cannot be computed before parsing. The standard answer (ccache's manifest mode, Go's action IDs) is two levels:

1. **Outer key**, computed before the front end from what is known up front: `version`, the compiler identity, mode, target, the command's flags that change the output (`--package`, `includeTests`, the entry path, its full path and package root), and the entry file's bytes or the project manifest's bytes.
2. **Manifest**, stored under the outer key after a successful front end: one row per input the front end consulted, each with its observed state:
   - `file <path> <sha256>` for every source file read (entry, own modules, dependency modules, `package.byn`, lockfile);
   - `dir <path> <sha256 of the sorted name list>` for every directory listed (`t5ModuleFiles` and the resolver's listings);
   - `absent <path>` for every probe that found nothing (an import searched in a place that did not exist; a file there later must miss, as 020's absence-keyed rows do);
   - std needs no rows: it is embedded in the compiler, so the compiler identity covers it.
   Plus the program key the build produced.
3. **Lookup**: read the manifest, re-check each row (hash the file, list the dir, stat the absent path). All rows hold → use the recorded program key, `lookup` its executable, skip the front end. Any row differs, a row cannot be read, or the manifest is damaged → miss, run the front end, overwrite the manifest. No partial reuse.

Rejected: hashing the whole package tree up front (misses dependency modules outside it and over-invalidates on unrelated files); keying on mtimes (020's lessons: clones and copies reset them).

## Steps

1. **Compiler identity (closes Q1148, unblocks Q1112).** A runtime builtin for the running executable's path (`/proc/self/exe` on Linux, `_NSGetExecutablePath` on macOS, `GetModuleFileNameW` on Windows), and `compilerBuild()` returns `version` plus the sha256 of that file's bytes, computed once per process. A missing path falls back to a value that never matches (no cache use), not to the version alone. Runtime C tests per OS; `bootstrap/` regenerated. A `run/` or driver test: two compiler binaries with one version and different bytes give different script keys.
2. **Resolver audit.** List every filesystem probe the front end makes from the entry to the last import (`t5Compile`, `semantics.t26Compile`, module resolution, `package.byn` and lockfile reads, dependency roots), with file:line, in the plan's appendix. The manifest must record each one; a probe left out is a stale-hit bug. Done when a test build of a project with a dependency and a nested module records every probe the audit lists.
3. **Recorder.** The probes found in step 2 go through one driver-side recorder (a `List` of rows on `DCtx`, active only while a key is wanted). No change in what the front end reads or decides.
4. **Manifest store.** `t9Scripts()` becomes the manifest directory (one file per outer key, written to a temp file and renamed, as `t9Remember` does today; bounded like the program cache per `docs/memory-leaks.md`). The script pointer format is replaced; an old pointer is a miss.
5. **Callers.** `runProgram` (scripts and projects, own modules included: `ownModules` goes away) and `buildCommand`. `--emit-c`, `--json` diagnostics runs, `check` and `test` keep running the front end (they need its output, not the executable). A hit prints the same output a full build prints for a clean build (no diagnostics; warnings are a miss-only concern: a build with warnings is not remembered, so a hit never hides one).
6. **Tests.**
   - Unit: each row kind detects its change (file edited, file added to a module dir, absent path created, dir entry removed).
   - Driver: a project with an own module and a dependency: second run is a hit (front end skipped, shown by a probe counter or `BAYAN_TRACE`-style timing line already in the driver), and each of these is a miss: edit a module, add a file to a module dir, create a file where an import probed, change mode, change target, replace the compiler binary.
   - Golden `run/` cases stay byte-identical; the 020 result-cache tests are untouched.
7. **Measure.** Wall time of a warm `bayan run` on a 1-file script and on the self-build (T11 harness when it exists, else `/usr/bin/time`), before and after.

## Risks

- **Stale hit** from a missed probe is the one failure that matters: a wrong binary with no error. Mitigations: step 2's audit is a gate; a nightly or test-suite canary builds the golden `run/` corpus twice (cold, then warm with the manifest), and every warm result must equal the cold one.
- Compiler hashing costs one read of the executable per process (a few MB); measured in step 7.
- Concurrent writers of one manifest: temp file plus rename; last writer wins, both valid.

## Coverage

Owner (k): transitive imports → manifest `file`/`dir`/`absent` rows (steps 2–3); std → compiler identity (step 1); flags and target → outer key; compiler binary identity → step 1; any miss falls through → lookup rule.
