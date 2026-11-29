---
id: L028
title: Driver equivalence
status: retired
release: 0.2.0
sources: Q3, Q1223, Q1225, Q1270
kind: property
scope: src/driver/**, csharp/Bayan.Cli/CliApp.cs
proof: scripts/ci/bootstrap-check.sh
check: bash scripts/ci/bootstrap-check.sh >/dev/null && BAYAN_EXE=$PWD/tmp/bootstrap-check/bayan tmp/bootstrap-check/bayan test tests/cases
timeout: 1200
---

## Retired
Retired 2026-11-29 (owner): since 019b removed the C# CLI the statement is "every golden case matches its frozen file", which ci.yml's golden shards check on every push to dev and main (12 per OS) and L043 ties to the C# freeze. Its check ran that whole tree a second time: six laws-nightly shards per nightly and per release, and a 1,200 s local run that timed out on a loaded mb1. L001, L004, L011, L014 and L017 stay out of the laws job (BAYAN_LAWS_LEFT) for the same reason: their folders are inside ci.yml's golden shards.

## Statement

For every lex, parse, typed, diag and run case (the R10 corpus) and every R2 usage case in the freeze manifest, the stage-2 driver prints the frozen expected output byte for byte, with the same time masks (before comparing, every match of the regex `[0-9]+\.[0-9]{2}s` becomes `<t>s`, and every JSON `"durationMs": <number>` value becomes `"durationMs": 0`; nothing else is masked). The comparison runs with stderr not a terminal and `CI` set, as the freeze did. The frozen files are the C# compiler's output at the freeze (L043).

The frozen output is the file or files each case holds: for a lex, parse, typed or diag case one file (`*.tokens`, `*.ast`, `*.types`, `*.diag`); for a run case stdout, and where present stderr and the exit code (`*.stdout`, `*.stderr`, `*.exitcode`). Dropped from the statement in force before 2026-11-20: the comparison of stderr and the exit code for the lex, parse, typed and diag cases, which hold no file for them.

## Counterexample looks like
A corpus case (its argv and input files), and the first differing stream (stdout, stderr or exit code) between stage 2 and `CliApp.Run`, both outputs shown with elapsed seconds masked.

## Proof notes
`BAYAN_LAW_TIER`: unset runs a seeded subset; `full` runs the whole corpus, as L018/L023 do. Approved by the user 2026-11-05 with this wording (012-spec.md, Law candidates). Enactment is the user's edit of `status:` (012 T13).

## Proposed amendment (017 T14)
Draft for the user to re-enact; the front matter and the Statement above stay as enacted until then. The tests already hold the enacted Statement; the proposed one adds written files and the 017 commands. Proposed front matter value: `timeout: 1800` (the front matter stays 1200 until re-enacted; the full tier is measured by the dispatcher on wp1, Q1223).

### Statement (proposed)
For every case of the R10 corpus, the R2 usage corpus, and the 017 corpus (the rows of `SelfhostDriverGoldenTests.Commands`: explain, features, clean, cache, new, init, doctor, audit, format, test, dist, mutate and `--version`/`version`, taken from the C# CLI tests; the `test` and `mutate` theories of the same class; `SelfhostDefaultT1/T2/T5/T9/T12Tests` for their commands), stage 2's stdout, stderr and exit code equal `CliApp.Run`'s, and, in the theories listed below, so do the set of files written under the work directory, their bytes and the owner executable bit of each file. Masks, each with its scope:
- elapsed seconds `[0-9]+\.[0-9]{2}s` become `<t>s` in every stream, as enacted;
- in the streams of the `test` and `mutate` rows, and in `results.json` and `bayan-quality.json` written by them: `"durationMs": <number>` becomes `0` and the other timing keys of `bayan-quality.json` and the `timing:` line of a mutation summary likewise (`SelfhostDriverGoldenTests.MaskTest`); nothing else in any other file;
- in the streams of the `doctor` and `--version`/`version` rows only: the parenthesised commit of a line of exactly the form `bayan VERSION (commit X)` or `bayan VERSION (selfhost)`, with `doctor`'s leading `◆ `, becomes `(<commit>)` (012 Q3);
- in the `dist` rows only: the 64-hex hash at the start of a line of the `SHA256SUMS` file becomes `<sha256>` (a native executable is not reproducible, two C# builds differ), and a written file of a `dist` row that is not UTF-8 text (the executable or archive) is compared by name and mode, not by bytes; in every other command a file that is not UTF-8 text is compared byte for byte, except a file in a `.git/` directory (git's own index, refreshed by git from file times, not Bayan output), compared by name and mode;
- in `CommandAsCSharpCli` only: the row's cache directory in a stream or text file becomes `<cache>`.
The comparison runs with stderr not a terminal.

Which theory compares what:
- `SelfhostDriverGoldenTests.CommandAsCSharpCli` (and the `test` and `mutate` theories of that class through the shared `RunBoth`): streams, exit code and every file written in the work directory; `CommandAsCSharpCli` runs with `CI` set and its own `BAYAN_CACHE`, which is deleted and recreated empty at the same path before the C# run and again before the stage 2 run, so stage 2 never sees the C# run's entries and both runs compile cold; the `test`/`mutate` theories use the harness's shared cache (`BAYAN_CACHE=tmp/cache`), where stage 2 may hit the executable the C# run just stored. That is acceptable there because the cold path is covered by the `dist` and `test` rows of `CommandAsCSharpCli` and by T9's `Same` rows.
- `SelfhostDriverGoldenTests.RunGolden` (`run` rows): streams and exit code, and, through the same `RunBoth` (C# first, the work directory put back, then stage 2), every file the case writes into its work directory (`input.bin`, `copy.bin`, `empty.bin`, `a.txt`, `bad.txt`, `fs-file-exists.tmp`, the `tool` and `sh` files and so on); the shared harness cache. The compiled program goes to the cache, not the work directory.
- `DiagAsCSharpCli`, `DiagJsonGolden`, `LexGolden`, `ParseGolden`, `TypedGolden`, `TypesAndCheckAsCliApp`, `CasesTypeMismatchAsCSharpTest`: streams and exit code only (or the case's golden), the shared harness cache. They compare no written files because none is written where they run: the `check`/`types`/`lex`/`parse` rows leave `tests/cases` unchanged (Q1225).
- `SelfhostDefaultT1/T2/T5/T9/T12Tests`: their own Same/Oracle comparisons (streams and exit code, and the named files each checks), the shared cache. `tests/cases/style` is compared by `SelfhostDefaultT5Tests`; `tests/cases/new` trees are the C# `ScaffoldTests`' golden and are not claimed here (the `new` and `init` rows compare stage 2 with the C# on app, lib and script); `tests/cases/quality` is not claimed.

### Counterexample looks like (proposed)
A corpus case (its argv, cwd and input files) and the first differing stream or file between stage 2 and `CliApp.Run`, both shown masked.

### Proof notes (proposed)
`BAYAN_LAW_TIER` unset = a seeded subset per command (at least one row per command); `full` = every row, as L018/L023 do. The `check:` line stays `dotnet test -v q --filter "Law=L028"`.

### Tier and timeout (proposed, Q1270 (b))
The full tier measured 37 min on wp1. It is a required job of the release workflow (`release.yml` calls `laws-nightly.yml`, which keeps its nightly schedule), and that job allows 180 min. The merge gate stays on the seeded subset, so the front matter's `timeout` is unchanged by this note: `timeout: 1200` for the subset (the `timeout: 1800` above is the draft's value, for the user to enact).

## Proof since 019b
Since spec 019b (2026-11-24) the proof is the `check:` command, which runs with no .NET (spec 019 R18). The C# test `src/tests/SelfhostDriverGoldenTests.cs` this law cited before is at the tag `csharp-final`.
