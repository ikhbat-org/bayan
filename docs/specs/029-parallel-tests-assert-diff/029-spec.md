# 029 — Parallel test blocks and a diff on a failed `==`
Status: draft
Release: unscheduled (after spec 020 and the build-cache key task; before spec 027)
Sources: owner decisions 2026-12-02 (asks 2 and 3, with Neon's and an independent Opus review's conditions); `work/tasklist.md` T6; `docs/bayan-spec.md` §20
Created: 2026-12-02

## Problem
`bayan test` builds one test binary and then runs each `test` block as its own child process, one after another. A
run of 113 blocks took 188 s, using one core at a time. `bayan test --jobs` is refused for test
blocks today, while golden-case runs already accept it.

When `assert a == b` fails on two long strings, lists, maps or structs, the power-assert tree prints both values in
full, one above the other. Finding the one changed line or field by eye is slow and error-prone:

```
✗ receipt text                                  receipt.byn:12
  assert render(order) == expected
         │             │  │
         │             │  "Aisha\n2 × dates  4.00\n1 × laban 1.50\nTotal 5.50\n"
         │             false
         "Aisha\n2 × dates  4.00\n1 × laban 1.25\nTotal 5.25\n"
```

Bayān 0.x has no threads or tasks in the runtime (spec 027 brings them). Any parallelism before 027 must come from
separate processes, and must not add public API that 027's `spawn` makes redundant.

## Goals
- A test run uses the machine's cores: 113 blocks on 8 cores finish in well under half the serial time.
- A parallel run prints the same report as a serial run of the same blocks with the same outcomes.
- A failed `==` on structured or long values shows which lines, elements or fields differ, in at most 40 lines.

## Non-goals
- Parallel test blocks on Windows before spec 027 (it has no `sh`; runs stay serial there).
- A new std API for starting children without waiting.
- Expected/actual semantics for `==`; a fluent assertion API (spec §20: none).
- A `--diff-lines` flag or any configurable diff size.
- Diffs for `!=`, `<`, `fails` or other assertion forms.

## User stories
- As a Bayān developer, I want `bayan test` to use all my cores, so the edit-test loop stays short.
- As a CI maintainer, I want a parallel run's report to match a serial one, so goldens and logs stay stable.
- As a test author, I want a failed `==` on two receipts to point at the changed line, so I see the bug at once.
- As a test author whose blocks write files, I want my own scratch directory, so parallel blocks never collide.

## Requirements

### Parallel test blocks
- R1 `bayan test --jobs N` runs up to N test blocks at once on hosts with `sh`. Each worker process takes the next
  unrun block from a shared counter when it finishes one; blocks are not pre-split into fixed slices.
- R2 Without `--jobs`, N is the number of CPUs, capped at 8. `--jobs 1` runs serially.
- R3 On Windows, runs are serial. A warning is printed only when `--jobs` greater than 1 was given explicitly; the
  default prints nothing.
- R4 The report lists results in source order: a block's result is printed only after every earlier block's result.
  The report is identical to a serial run with the same outcomes (timings aside).
- R5 A live progress line naming the running blocks is written to stderr only when stderr is a terminal.
- R6 Interrupting the run (SIGINT) stops every worker and every test child it started; no test process outlives
  `bayan test`.
- R7 `Test.tempDir()` returns a directory unique to the running block, `tmp/test-<runid>-<n>/`, created empty; two
  blocks in the same or in concurrent runs never get the same directory.
- R8 A block marked `@serial because "…"` never runs at the same time as any other block. Serial blocks run alone,
  after the parallel blocks, in source order. `@serial` takes its `because` reason the way other attributes do.
- R9 The std library's own test blocks that write files use `Test.tempDir()` or `@serial`, so the std suite passes
  under the default `--jobs`.
- R10 Per-block timeouts, pending and skipped blocks, `--only`, `--json` output and exit codes behave as in a serial run.

### Diff on a failed `==`
- R11 When `assert a == b` fails, both sides have the same type, the type is a string, list, map or struct, and
  either side is multi-line or wider than 80 columns when printed, a diff is printed under the power-assert tree. The
  80-column threshold is fixed, never the terminal width.
- R12 The diff header labels the sides by their source text: `- left: <source>` and `+ right: <source>`. A source
  text too long for one line is shortened to bare `left` / `right`.
- R13 Strings diff by line. Lists diff one element per line, maps one entry per line with keys sorted, structs one
  field per line. A single changed field or element shows as one `-`/`+` pair.
- R14 Invisible differences are shown: `\r`, tabs and trailing spaces are printed escaped in diff lines.
- R15 Within a changed single-line string, a caret marks the first differing column, counted in display columns.
  On a line containing right-to-left text, the caret is replaced by `first difference at column N`.
- R16 At most 40 diff lines are printed, then `… N more lines`.
- R17 Each side over 128 KiB is diffed on its first and last 64 KiB. When the two sides agree on both ends, the
  diff says the difference lies in the omitted middle. The diff's time and memory are bounded for any input size:
  no quadratic blow-up.
- R18 Values that do not meet R11 keep today's power-assert output unchanged.

## Acceptance criteria
- R1/R2: Given 113 blocks on an 8-core host, when `bayan test` runs with no flags, then it finishes in under half
  the `--jobs 1` time.
- R4: Given a package with failing, passing, pending and timed-out blocks, when it runs with `--jobs 1` and with
  `--jobs 8`, then the two reports are identical once durations are masked.
- R6: Given a run with blocks that sleep, when SIGINT arrives, then within 2 s no `bayan` test child is running.
- R7/R8: Given two blocks writing `a.txt` under `Test.tempDir()` and two `@serial` blocks writing a shared file,
  when run with `--jobs 8` a hundred times, then no run fails.
- R11–R13: Given the receipt example above, the output under the tree is:
  ```
    diff (- left: render(order), + right: expected):
      Aisha
      2 × dates  4.00
    - 1 × laban 1.25
    + 1 × laban 1.50
    - Total 5.25
    + Total 5.50
  ```
- R16/R17: Given two 1 MiB strings that differ on every line, then at most 40 diff lines and one `… N more lines`
  line are printed, and the run's peak memory stays within the test runner's existing bound.

## Law candidates
- For every set of block outcomes, the report of a `--jobs N` run equals the report of a `--jobs 1` run, durations
  masked (R4).
- For every pair of values of any size, the diff prints at most 41 lines (R16, R17).
- For every run, no two concurrently running blocks share a `Test.tempDir()` directory (R7).

## Open questions
- None. The owner settled asks 2 and 3 on 2026-12-02; `/plan` picks how workers share the counter and how a
  block's result reaches the parent.
