# 034 — Tasks
Spec: ./034-spec.md
Status: phases A and B done except B1 (owner, Q1409); phase C measured, see `./034-toolchain.md`
Release: 0.5.8
Phases: A in 0.5.8 (decision 032, `docs/decisions/2026-12-18-032-release-057-scope-and-owner-picks.md`; roadmap row 5b); B–D unscheduled
Sources: `./034-spec.md`; the driver's C compiler code as of 0.5.8-dev: `src/driver/doctor.byn` `t5FindCompiler`
(`BAYAN_CC`, else `cc.byn` `ccFindCompiler`: `zig cc`, else `cc`, `clang`, `gcc` on `PATH`), `src/driver/cc.byn`
`ccRefusal` (no compiler, relative `BAYAN_CC`, unknown target, cross build without zig), `ccFlags` (target and mode
flags), `targetNames`/`targetTriple` (the target table), `src/driver/build.byn` `t5ParseBuildOptions` (`--target`,
`--mode` spelling and errors).

Test kinds: `cli/` = a golden case under `tests/cases/cli/BayanCcTests/` (args, env, expected stdout, stderr, exit code);
`unit` = a `test` block in `src/driver/`; `diag/` = a diagnostic golden case; `host` = a run on wp1/wlt1/CI target hosts.

## Phase A (0.5.8): `bayan cc` over the toolchain the driver already has

Scope: a command that runs exactly the C compiler `bayan build` would run for a target, with the flags it would give,
so users stop calling `zig cc` (or `cc`) by hand. Nothing is bundled; nothing new is discovered. Covers R1 (pass-through),
R2, R3, R7 and the `bayan cc x.c --target nope` acceptance criterion; L-a holds by construction (one function chooses the
compiler, one the flags).

- [x] A1 `bayan cc [--target <name>] [--mode debug|safe|fast] [--] <compiler args>…` in `src/driver/cc.byn`
  (`ccCommand`), dispatched from `src/driver/main.byn` — covers: R1, R3 — done when: the compiler is `t5FindCompiler()`
  (the same call `bayan build` makes), the arguments are `compiler[1..]`, the target flags, the mode flags when `--mode`
  is given, then every other argument in order; `--target`/`--mode` (also `--target=<x>`, `--mode=<m>`) are taken anywhere before `--`, everything after
  `--` goes to the compiler unchanged; the compiler's stdout, stderr and exit code are passed through (a signal exits
  128 + the signal, as `bayan run`). Tests: `cli/` (fake `BAYAN_CC` that prints the flags it got; a real `-c` compile).
- [x] A2 target flags shared with `bayan build` — covers: R2, R3, L-a — done when: `ccTargetFlags` is the one place
  that gives `-target <triple>` (cross) or `-mcpu=baseline` (host, zig), and `ccFlags` (the build) uses it; `--target
  host` and the host's own name give no triple, as in the build. Tests: `unit` (`ccFlags` starts with `ccTargetFlags`),
  `cli/` (a stub `zig` on `PATH`: the cross triple, the host's `-mcpu=baseline`).
- [x] A3 mode flags — covers: R7 — done when: `--mode <m>` adds exactly `ccFlags(m)` after the target flags (`-std=c11
  -fwrapv -ffp-contract=off -w` and `-O0 -g -DBYN_DEBUG` or `-O2 -DBYN_NDEBUG`); with no `--mode` no flag beyond the
  target's is added (Q1408). Tests: `cli/` (fake compiler, `--mode debug`; no mode).
- [x] A4 errors and exit codes — covers: R2, R6 (wording only, no new code) — done when: an unknown `--target` prints
  `bayan build`'s message (`unknown target `nope` (expected host, <all names>)`) and exits 2; an unknown `--mode`
  likewise; a missing value or no compiler arguments print the usage and exit 2; every `ccRefusal` (no compiler,
  relative `BAYAN_CC`, cross build without zig) prints `bayan: <refusal>` and exits 4, as `bayan build`; a compiler
  that cannot be started exits 4. Tests: `cli/` (unknown target, unknown mode, missing value, no arguments, relative `BAYAN_CC`, unstartable compiler, a compiler's non-zero exit).
- [x] A5 help — done when: `bayan help cc`, `bayan cc --help` print the command's help (options, the discovery
  order, exit codes); `bayan --help` stays at its 28-line cap, so `cc` is left out of it like `mutate` and `mcp`. Tests: `cli/` (`cc --help`), `unit` (`help.test.byn` command list).
- [x] A6 docs — covers: R9 (partial) — done when: spec §21.2 (the CLI table) has a `bayan cc` row; changelog
  and progress-log fragments. `site/content/ref-cli.page` follows at the 0.5.8 release; spec §18 text waits for phase B (the command's behaviour there may still change).
- [x] A7 `bayan doctor` names the compiler `bayan cc` uses — covers: R4 — done when: doctor's "C compiler" line says
  it is the compiler of `bayan build` and `bayan cc`. Tests: the `cli/` doctor cases, whose mask
  hides the row's value, so none changed.

## Phase B (after 0.5.8): `bayan cc` complete over the existing toolchain

- [ ] B1 `.byn` inputs (Q1409): decide; until then `bayan cc` is C/Objective-C only and passes a `.byn` file to the
  compiler unchanged. Tests: `cli/`.
- [x] B2 one named diagnostic for "no usable compiler for this target" (R6), shared by `build` and `cc`, replacing
  the `ccRefusal` strings — needs a `BYN` code (`alloc-id.sh diag`), `docs/diagnostics/BYN####.md`, `diag/` and `cli/`
  cases.
- [x] B3 `--cpu baseline|native` on `bayan cc` as on `bayan build`. Tests: `cli/`.
- [x] B4 `ZIG_GLOBAL_CACHE_DIR` under the Bayān cache for `bayan cc` as for the build (`zigCacheEnvFor`), so the two
  share zig's cache and `bayan clean --cache` covers both. Tests: `unit`.
- [ ] B5 Objective-C acceptance: `bayan cc glue.m --target macos-arm64 -c` then `bayan build` links the object
  (needs a way to name extra objects on `bayan build`, spec §18 `@link`): `--link-object <file>` (Q1419). Tests: `cli/` (a stub
  compiler), `unit` (`src/driver/bounds.byn`: `glue.m` on macOS, `glue.c` on Linux, linked, run, edited and linked again).
- [x] B6 spec §18 and reference pages describe `bayan cc` (R9).
- [x] B7 law L-a drafted (`docs/laws/080-cc-and-build-agree.md`, proposed) and proved: for every target and mode, the flags `bayan cc --mode m` passes
  equal the build's. Tests: `unit` over `targetNames()` × modes.

## Phase C: bundled toolchain (R5)

- [x] C1 measure the tarball growth of bundled clang/LLVM + lld per OS (owner, 2026-12-24: first-use download): `./034-toolchain.md`.
- [ ] C2 discovery precedence `BAYAN_CC` → system compiler → bundled (spec open question; phase A keeps the build's
  order unchanged). Proposed in `./034-toolchain.md`; not built.
- [ ] C3 per-target link inputs built by Bayān from upstream: musl per arch, mingw-w64 import libraries, macOS `.tbd`
  stubs (and whether macOS is cross-buildable within Apple's SDK terms). Done: musl and compiler-rt for x64 and arm64
  (`tools/link-inputs/musl.byn`), and Apple's terms (`./034-toolchain.md`). Open: mingw-w64, macOS
  headers and `libSystem.tbd` from Apple's open source (prototyped with zig's copies; waiting for the owner).
- [ ] C4 licences shipped with the release (R9). Listed in `./034-toolchain.md`; the files ship with the toolchain.
- [ ] C5 `bayan build --target linux-x64` on a clean macOS arm64 machine runs on Linux (acceptance 1). Tests: `host`.
  Prototyped by hand (`./034-toolchain.md`), not in `bayan build` yet.

## Phase D: zig no longer a dependency

- [ ] D1 drop `zig cc` from discovery once C holds on every target; `doctor` stops checking zig.
- [ ] D2 cross-build parity L-b in CI: every `run/` case cross-built and run on each target host. Tests: `host`.
