# Plan 026: a build-cache key before the front end

Status: done (landed in 0.4.4; single-pass hash LOW tracked in spec 039)
Release: 0.4.4
Sources: owner 2026-12-02 pick (k) (`tmp/asks/2026-12-02-owner-asks.md` item 1); `src/driver/cache.byn` `scriptKey`, `lookupScript`, `compilerBuild`, `t9Key`; `src/driver/build.byn` `runProgram`, `buildCommand`, `t5Compile`; `src/semantics/compile.byn` `resolveImport`; review worker 2026-12-03 (3 HIGH, 4 MEDIUM, 4 LOW, all applied below)

## Goal

`bayan run` and `bayan build` skip the front end (lex, parse, check, lower, emit C) when nothing it would read has changed. Owner's rule: the key covers the hashes of every transitive import including std, the flags, the target and the compiler binary's identity; any miss falls through to the front end, which then runs exactly as today.

## Today

- `runProgram` (`build.byn:557`) keys single-file scripts before the front end: `scriptKey` hashes `version`, `compilerBuild()`, mode, `targetHost()`, the script's bytes and its full path. `lookupScript` follows a pointer file in `t9Scripts()` to a program key and its executable, and checks the C compiler stamp stored on the pointer's second line (`cache.byn:1151-1155`).
- A script that imports a module of its own is never remembered (`ownModules`); `bayan build` and project runs have no pre-front-end key, so the front end runs every time.
- `compilerBuild()` (`cache.byn:1215`) is a stub returning `CompilerVersion` only (Q1112, Q1148: no builtin gives the running executable's path). Two dev compilers with one version share keys today.
- A script with warnings is remembered today (`build.byn:625-627` ignores `reported`), so a hit already hides its warnings.

## Inputs the front end reads (review 2026-12-03)

- Source: every import resolves under `c.packageRoot` (`compile.byn:183`, `:618`, `:638`); there are no dependencies yet (`calls4.byn:29`) and no lockfile reader in `src/`. Std is embedded (`compile.byn:705-712`, `stdsource.byn`).
- Absent probes: `package.byn` beside a directory path (`build.byn:221`, `:252`; `cli.byn:175`) and in the cwd when no path is given; per-entry `t1FileExists` / directory checks in module listings (`build.byn:195`, `compile.byn:335`).
- Environment: `src/semantics` reads none. The driver reads `CI`, `BAYAN_THEME`, `BAYAN_TERMINAL` (presentation only) and the cache-location variables (store choice only). `PATH` picks the C compiler (`cc.byn:94`), whose identity is in `t9Key` (`cache.byn:308-327`).
- Target: `--target`, else the compiler's own `Target.os` (`compile.byn:94`); no per-target files.

## Design

Two shapes, because the two callers differ in what bounds their inputs.

**Projects (`package.byn`; `build` and `run`): one key, no manifest.** Key = `version`, compiler identity (step 1), C compiler stamp (`t9CompilerStamp`, as `t9Key` uses), mode, target, every output-changing flag, the `package.byn` bytes, and a recursive hash of (relative name, kind, bytes) over the source root. Kind is file, directory or other, so a name that changes kind changes the key. Over-invalidates only on non-`.byn` files under the source root.

**Scripts (`run file.byn`): outer key plus a manifest.** The script's package root is its directory, which may be large, so a tree hash over-invalidates badly. Outer key = the project key's fields with the script's bytes and full path in place of `package.byn` and the tree. After a successful front end the manifest is built from `c.files` and `c.modules` (no recorder threaded through `semantics`), from the bytes the front end read (the `SourceText` buffers, not a second read):
- one `file` row per source file with its sha256;
- one `dir` row per module directory listed, hashing the sorted (name, kind) pairs;
- one `absent` row per absent probe listed above that applies (the `package.byn` beside the script).
Fields are length-prefixed, so a path with spaces or newlines is never misparsed; a row that does not parse is a miss. The manifest also stores the program key and the output name.

**Lookup.** Projects: the key names the stored program key directly. Scripts: read the manifest, re-check each row (hash the file, list the dir with kinds, stat the absent path); all hold → hit. Any row differs or cannot be read, the manifest is damaged, or the program key's executable is gone → miss, run the front end, overwrite. No partial reuse.

**Never keyed (always run the front end):** `--emit-c`, `--json`, `--coverage`, `--schemata-files`, `--counters` (`build.byn:285-315`, `:448-449`, `:490-494`), and `check`, `test`. Their output is more than the executable.

**What gets remembered:** only a build whose `reported` list is empty (no warnings, no manifest diagnostics from `t26ReportManifest`, `cli.byn:181`). A hit then never hides a message. This changes today's script behaviour (warnings were remembered); the change is deliberate.

**Race (entry edited between key and compile).** The key's bytes and the compiled bytes must be the same bytes: the driver reads each input once, keys from that buffer and hands the same buffer to the front end (`build.byn:563` then `:582` reads twice today). For the project tree hash, the hash is taken after the compile from the `SourceText` buffers of the files the front end read, plus listings for the rest; if any file under the root changed between the two, the key is not stored.

## Steps

1. **Compiler identity (closes Q1148, unblocks Q1112).** A runtime builtin for the running executable's path (`/proc/self/exe` on Linux, `_NSGetExecutablePath` on macOS, `GetModuleFileNameW` on Windows; name settled in the writer's spec section, gated like the other driver-only builtins if spec 029's `Rt.Internal` family exists by then). `compilerBuild()` returns `version` plus the sha256 of that file, computed once per process. No path → a value that never matches (no cache use). macOS hashes whatever file is at the path now, so a compiler replaced while running keys under the new bytes; accepted (narrow window, Linux unaffected). Runtime C tests per OS; `bootstrap/` regenerated; a test that two binaries with one version and different bytes give different keys.
   Built: `compilerBuild(through: ref d)` (src/driver/cache.byn) is `version`, `+` and the sha256 of `Rt.Internal.executablePath()`, memoised in `DCtx.build`; no path or an unreadable file gives `version+unknown-<t9Unique>`; `runProgram` passes it to `scriptKey`; tests `script-key: the compiler build …` and `script-key: two executables …`; `bootstrap/bayan.c` regenerated.
2. **Key and manifest code** in `src/driver/cache.byn`: the project key, the script manifest writer and checker, length-prefixed rows. Stored in `t9Scripts()` (one file per key, temp file plus rename as `t9Remember` does, bounded like the program cache per `docs/memory-leaks.md`). The old pointer format is a miss.
   Built: src/driver/cache.byn `t9KeyHead`, `projectKey` (head, full root, sha256 of the `package.byn` bytes, `t9TreeHash` of `<root>/src`) and `t9ScriptOuterKey`; manifests (`t9Manifest`, `t9ParseManifest`, length-prefixed `t9Row` rows of kind `file`, `dir` or `absent`) stored by `remember` through a temp file and a rename and read by `recall`, which re-checks every row and the program before a hit. Nothing is stored for an unknown compiler build. The tree walk lists a hidden directory but does not enter it, never follows a link, and stops with one log line past 20000 files, 256 MiB, 5000 directories or 32 levels. Old pointer files are a miss and stay until evicted. A script's C compiler command and stamp are a `cc` manifest row, not part of its key, checked only when a compiler is found now (`Toolchain.cs:585-588`): a remembered script runs with no C compiler, and one script keeps one entry, so a build with another compiler replaces it. The project tree hash is read before the compile and re-read after it (`t5ProjectHolds`), storing nothing when it changed; hashing from the front end's buffers is open (`work/todo.md`). `scripts/` is capped at 4000 manifests; one younger than 10 minutes is kept, and a temp file older than 1 hour is swept.
3. **Callers.** `runProgram` (scripts with own modules too: `ownModules` goes away; projects) and `buildCommand`. A `build` hit copies the cached executable to the stored output name or `-o` (`replaceFile`, `cache.byn:405-406`), as a full build does; it does not rewrite `out/<mode>/<target>/c/` (that tree is the C of the last front-end run), and `--verbose` prints that the front end was skipped instead of phase times.
   Built: `runProgram` keys a project by its tree and a `#!` script by its bytes (read once, handed to the front end through `t5Compile`'s `script`); `buildCommand` keys projects only; both remember a build only when `reported` is empty, and never key `--emit-c`, `--diagnostics json`, `--coverage`, `--schemata-files`, `--counters`, `check` or `test`. `--package` builds and `build` of a script are never keyed. A `build --verbose` hit prints `from cache` on every phase line. A `run` hit does not touch the manifest. The default `out/` path is stored as the output, and a project hit without `-o` needs `out/<mode>/<target>/c/main.c` beside it, else it misses.
4. **Tests.**
   - Unit: each row kind detects its change (file edited; file added to a module dir; a `.byn` name turned from directory to file; absent `package.byn` created; a path with a space and a newline).
   - Driver: a project and a script with an own module: the second run is a hit (front end skipped, shown by the `--verbose` line); each of these misses: edit a module, add a file, change mode, change target, a different C compiler first on `PATH`, a different compiler binary, `--coverage`, a build with a warning (not remembered).
   - Canary: the golden `run/` corpus built cold, then warm; every warm executable's output equals the cold one.
   - Existing goldens byte-identical; 020 result-cache tests untouched.
   Built: unit tests `build-key: …` (src/driver/cache.byn) for each row kind and the tree hash; driver tests `build-key: a project …` and `build-key: a script …` (src/driver/bounds.byn). The C compilers are two `cc` links first on `PATH`, and the other compiler binary is the driver with one byte appended. `run` has no `--verbose`, so a script hit is shown by its manifest left unwritten, and its warning case by the warning printed on both runs. `run` takes neither `--target` nor `--coverage`, so those misses are tested on the project only. The canary is not built yet.
5. **Measure.** Warm `bayan run` of a 1-file script and of a project, and the self-build, before and after (T11 harness if built, else `/usr/bin/time`).

## Risks

- A stale hit is the one failure that matters (a wrong binary, no error). Covered by: inputs listed from the code (section above), the kind in every listing, length-prefixed rows, single-read buffers, the cold/warm canary.
- Dependencies or a lockfile, when they arrive, are new inputs: that change must extend the key (a note goes in `work/todo.md` against the package-tooling item).
- Hashing the compiler costs one read of the executable per process (a few MB); measured in step 5.
- Concurrent writers of one key: temp file plus rename; last writer wins, both valid.

## Coverage

Owner (k): transitive imports → tree hash (projects) and manifest rows (scripts); std → compiler identity (step 1); flags and target → key fields and the never-keyed list; compiler binary identity → step 1 plus the C compiler stamp; any miss falls through → lookup rule.
