# A result cache for golden cases in `bayan test <cases dir>`

Snapshot: 2026-12-19, design and first implementation (`src/driver/goldencache.byn`; hooks in `goldenTest` of
`src/driver/golden.byn` and `t11Golden` of `src/driver/test.byn`). Model: Go's `go test` result cache. Owner asked for it;
design by Neon, refined against the code here.

## What it does

A golden case that passed is remembered under a key over everything its result depends on. A later run with the same key
reports it `passed <kind>/<case> (cached)` without running it, and the summary counts it among the passes:
`◆ 812 passed (790 cached) · 0 pending · 0 test blocks, 812 golden cases · 41.20s`. With no cached case the summary is
unchanged, so every expected output that prints a summary stays as it is with the cache off. Failures, skips (`.pending`
included), time-outs and passes that rewrote an expected file are never remembered.

## Storage

`<BAYAN_CACHE>/v1/golden-results/<2 hex>/<sha256>.ok` (`cacheData()` of cache.byn), one small file per remembered pass
(`golden-v1 <kind>/<case>`), written through `<key>.ok.<time>.tmp` and a rename, so a reader sees a whole entry or none. When
entries are written, the cache root is tagged with `CACHEDIR.TAG` (`tagCacheDirectory` of cache.byn), and after a run each
bucket it wrote to is trimmed to 80 entries, oldest by write time first, with `t9TrimScripts` (`minAgeNanos` of 10 s; stale
`.tmp` files over an hour old go too): at most about 20,000 entries (docs/memory-leaks.md rule 3). A hit does not
refresh an entry's time, so eviction is first-in first-out; a new compiler makes every old entry dead anyway.

## Key

sha256 of NUL-joined fields. The run's part (`goldenCacheBase`):

- the schema `golden-v1` (bumped when what a key covers changes);
- the host target (`t5HostTarget`), the run's `--mode` and `--cpu`;
- the sha256 of the running driver (`t9ExecutableHash`) and of `$BAYAN_EXE` when that is another file; the cache is off when
  either cannot be read. The runtime and lib/std are embedded in the driver (runtime.byn, stdsource.byn), so this covers
  them as the driver uses them;
- the fingerprint of runtime/bayan-rt.h, runtime/bayan-rt.c and every file under lib/std, read from the current directory
  (names and sha256s), so an edit not yet regenerated into the driver still misses;
- the resolved C compiler command (`t5FindCompiler` / `ccJoin`) and the sha256 of its resolved executable (`t9HashFile`), raw `$BAYAN_CC`, `$PATH`, and `$BAYAN_SNAPSHOT`.

The case's part (`goldenCacheCaseKey`): kind, name, and the name and sha256 of each of its files:

- a flat case `<kind>/<stem>.byn`: every file of the kind directory named `<stem>.*` (input, `.args`, `.stdin`, `.env`,
  `.pending` and every expected file), so a changed or added expected file changes the key;
- a multi-module case `<kind>/<dir>/…/main.byn`: the whole tree of `<kind>/<dir>` (its `package.byn` and `pkgs/` included), at
  most 512 files and 8 levels, else not cached.

Cached kinds are the `.byn` golden kinds: `run`, `diag`, `diag-json`, `lex`, `parse`, `typed`, `manifest`. Exported cases
(`emit-c`, `sem`, the directory `lex`/`parse` ones) depend on tests/cases/programs and EXPORT.tsv rows and are not cached;
nor are `style`, `new`, `out`, `cli`, `emit`, `quality` and `typed-dump`.

## Bypass

The cache is not read or written under `--no-cache`, `--coverage`, `--mutate`, `BAYAN_UPDATE=1`, a non-empty `CI`,
`BAYAN_COVERAGE_CASES` or `BAYAN_SNAPSHOT`, `BAYAN_RESULT_CACHE=off` (the mutation result cache's switch) or
`BAYAN_GOLDEN_CACHE=off`. Every test block runs with `BAYAN_GOLDEN_CACHE=off` (test.byn's test child) and so does every
driver the golden harness starts (`goldenEnv`), so a test block or golden case that runs `bayan test <cases>` on a fixture
reports the same text on every run. `goldenTest` itself also enforces the bypass (`goldenCacheWanted`) regardless of what the
caller passed, and called from a test block takes no cache (its `cache` parameter defaults to null).

## Flow

`goldenTest` lists the cases as before, then `goldenCacheStart` computes each case's key and looks its entry up. The cases
with no entry run as before (workers or serially, prebuild included); `goldenCacheMerge` puts the remembered passes back in
case order before the report lines are printed, and `goldenCacheStore` remembers the new passes.

## Limits

- `run/` cases that may depend on files, environment, processes or stdin/args outside their own case directory are excluded from
  the cache by a conservative text scan of their `.byn` files (`Fs.`, `Env.`, `Process.`, `Path.current`, `Io.stdin`, `Io.args`,
  `Io.readFile`, `Io.readText`, `Io.listDir`, `Io.run`, `Io.start`), any sibling `.env`, `.args`, or `.stdin` file, as well as any
  case with a `.nocache` marker file beside it.
- Other environment variables a case reads (without mentioning `Env.` in a `run/` case) are not in the key.
- `bayan test --rerun-failed` is out of scope.
