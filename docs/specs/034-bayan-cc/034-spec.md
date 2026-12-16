# 034 — `bayan cc`: Bayān's C driver

Status: draft (owner 2026-12-14: `bayan cc` replaces `zig cc` for users; sabk stays a debug backend)
Release: unscheduled (proposed 0.5.7, after 0.5.6; roadmap row 5b)
Sources: owner 2026-12-14 (after Neon ask `neon-cc-1214`, neon-think2, `tmp/memsafe/neon-cc.out`, not tracked);
`docs/specs/024-sabk-native-backend/024-spec.md` (Decisions, 2026-12-14); `docs/bayan-roadmap.md` row 5b;
`docs/bayan-spec.md` §18 (FFI, `@link`); the driver's C compiler discovery and target table.
Created: 2026-12-14

## Problem
A Bayān project that carries C or Objective-C glue (Lawh's AppKit layer, small FFI shims) needs a C
compiler that the user installs and drives by hand, with flags and target triples that differ from
Bayān's own target names. Building for another operating system needs zig installed separately and
its `zig cc -target` spelling. The compiler already finds a C compiler and knows each target's triple
and flags for its own builds, but users cannot reach that through a command, and a fresh machine
with only Bayān installed cannot build or cross-build at all.

## Goals
- One command, `bayan cc`, compiles C and Objective-C for any Bayān target, spelled with Bayān's
  target names.
- A machine with only a Bayān release installed can build and cross-build Bayān programs and C glue.
- The command's interface stays stable when what runs behind it changes (bundled zig today; an own
  linker or link stubs later, spec 024).

## Non-goals
- A Bayān-written C or Objective-C front end, preprocessor or optimiser.
- Replacing LLVM optimisation for release builds.
- C++ support beyond what the wrapped compiler gives for free.
- A build system for third-party C libraries (only compile and link of given sources).

## User stories
- As a Lawh developer, I compile my Objective-C glue with `bayan cc` and the same target names I give
  `bayan build`.
- As a user on macOS, I build a Linux or Windows binary of my program without installing anything
  beyond Bayān.
- As a user, `bayan doctor` tells me which C compiler `bayan cc` uses and why.

## Requirements
- R1 `bayan cc <args>` compiles and links C and Objective-C sources, passing through the arguments
  the wrapped compiler accepts.
- R2 `--target <name>` takes every Bayān target name and builds for it; an unknown name is an error
  listing the known names.
- R3 The compiler used is the one `bayan build` uses for the same target, in the same discovery order,
  so the two never disagree.
- R4 `bayan doctor` reports the compiler `bayan cc` would use, its version, and where it was found.
- R5 A Bayān release carries clang/LLVM (compiler and linker) plus what each target needs to link
  (libc and system import libraries), used when no other compiler is configured; a fresh install
  builds `run/` programs for every target with nothing else installed. zig is not bundled and,
  once R5 holds, is no longer a dependency of Bayān (owner 2026-12-14). Bayān does the per-target
  work zig does today itself: it builds and ships its own musl, mingw-w64 and macOS link stubs from
  their upstream sources, following zig's approach (owner 2026-12-14: "copy Zig's work in Bayan",
  chosen for the long run over depending on zig's packaging).
- R6 When no usable compiler exists for a target, `bayan cc` and `bayan build` fail with one named
  diagnostic saying what is missing and how to get it.
- R7 Bayān's debug, safe and fast modes are accepted by `bayan cc` and give the same C flags
  `bayan build` uses for that mode.
- R8 Every new diagnostic has a `diag/` case; command behaviour has CLI tests; cross builds are
  checked by running the result on each target host in CI.
- R9 The spec's §18 and the reference pages describe `bayan cc`; the bundled toolchain's licences
  ship with the release.

## Acceptance criteria
- Given a clean macOS arm64 machine with only the Bayān release, when `bayan build --target
  linux-x64` runs on a `run/` program, then the binary runs on Linux with the expected output.
- Given `bayan cc glue.m --target macos-arm64 -c`, then an object file is produced that `bayan build`
  links into a working program.
- Given `bayan cc x.c --target nope`, then the error lists the known target names.

## Law candidates
- L-a Same compiler: for every target, `bayan cc` and `bayan build` choose the same compiler and the
  same mode flags.
- L-b Cross-build parity: for every `run/` case and every target CI can run, a cross-built binary
  gives the stdout and exit code a native build gives.

## Open questions
- (owner, after measurement) Download size: the bundled toolchain grows each release tarball; the
  plan measures it per OS and brings both numbers before choosing bundle-in-tarball against a
  first-use download with a checksum (owner 2026-12-14: measure, then decide).
- (plan) Per-target link inputs: decided that Bayān produces them itself, as zig does (R5). Open for
  the plan: the build steps per input (musl per arch, mingw-w64 import libraries, macOS `.tbd` stubs),
  how they are updated, and whether macOS targets can be cross-built from other hosts within Apple's
  SDK terms or stay host-only.
- (plan) Licences of clang/LLVM and each libc or import-library source, and what the release must carry.
- (plan) Whether `bayan cc` also accepts `.byn` inputs or stays C-only.
- (plan) Precedence between `BAYAN_CC`, a user's system compiler and the bundled toolchain.
