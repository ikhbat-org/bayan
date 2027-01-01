# Bayān roadmap

Version: 0.6.0-dev (matches `bayan --version`)

State of `dev` at 64c6761b3c, 2027-01-02. This file is kept live: it is updated whenever a minor-release order or state changes, and checked at every release (`docs/RELEASING.md`; `scripts/release/cut.sh` refuses a roadmap dated before the previous release).

Release history is in [CHANGELOG.md](../CHANGELOG.md). What Bayān will not do is in [bayan-not-planned.md](bayan-not-planned.md). Optional improvements with no commitment are in [bayan-nice-to-have.md](bayan-nice-to-have.md).

## Roadmap at a glance (`0.1.0` → `1.0.0`)

Each minor release focuses on **one major theme** and is broken down into focused compartments (patch releases `X.Y.0`–`X.Y.9`) in its own roadmap file under `docs/roadmap/`.

| Series | Theme | Status | Latest / Target | Roadmap file |
|---|---|---|---|---|
| **0.1.x** | Bootstrap compiler in C# (`M0 — Skeleton` to `M12 — CLI completeness and machine-readable output`) | Shipped | `v0.1.0` (2026-11-02) | [0.1–0.5 history](roadmap/0.1-to-0.5-history.md#01x-the-c-compiler) |
| **0.2.x** | Self-hosted compiler compiles itself (`bootstrap/bayan.c`) | Shipped | `v0.2.0` (2026-11-06) | [0.1–0.5 history](roadmap/0.1-to-0.5-history.md#02x-bayān-compiles-itself) |
| **0.3.x** | Self-hosted default, `std` in binary, style guide (`bayan format` / `bayan fix`) | Shipped | `v0.3.2` (2026-11-16) | [0.1–0.5 history](roadmap/0.1-to-0.5-history.md#03x-self-hosted-default-and-style-guide) |
| **0.4.x** | .NET exit (`csharp-final`), Bayān LSP, audit hardening, units & `Duration`, test-result cache | Shipped | `v0.4.4` (2026-12-05) | [0.1–0.5 history](roadmap/0.1-to-0.5-history.md#04x-the-net-exit-and-hardening) |
| **0.5.x** | Concurrency, generators, `dec`, memory safeguards, `bayan cc` (A–B), `--split-c`, AI tooling Phase 0–1, CI/build speedups | Shipped | `v0.5.11` (2027-01-01) | [0.1–0.5 history](roadmap/0.1-to-0.5-history.md#05x-concurrency-memory-safeguards-and-toolchain-foundations) |
| **0.6.x** | **Memory, Owned Strings (`Text`) & Language Completeness** | Next | `0.6.0`–`0.6.9` | [0.6 roadmap](roadmap/0.6.md) |
| **0.7.x** | **Batteries-Included `std` (Complete Standard Library)** | Planned | `0.7.0`–`0.7.9` | [0.7 roadmap](roadmap/0.7.md) |
| **0.8.x** | **Batteries-Included `kit` (Web Apps, Databases, Protocols & Formats)** | Planned | `0.8.0`–`0.8.9` | [0.8 roadmap](roadmap/0.8.md) |
| **0.9.x** | **Fast Toolchain, Native Debug Backend (`sabk`) & `bayan cc`** | Planned | `0.9.0`–`0.9.8` | [0.9 roadmap](roadmap/0.9.md) |
| **0.10.x** | **Safe C Interop, Packages & Supply Chain** | Planned | `0.10.0`–`0.10.7` | [0.10 roadmap](roadmap/0.10.md) |
| **0.11.x** | **IDE, Diagnostics, Verification & Release Hardening** | Planned | `0.11.0`–`0.11.8` | [0.11 roadmap](roadmap/0.11.md) |
| **1.0.0** | **1.0 Stabilization, Spec Freeze & Ecosystem Readiness** | Planned | `1.0.0-rc.1`–`1.0.0` | [1.0 roadmap](roadmap/1.0.md) |

## Active focus (`0.6.0` → `0.6.1`)

`0.6.0` delivers the **Owned `Text` & borrowed `string` foundation** (Spec 033: `Text` type, deterministic scope-exit/reassignment/move frees, implicit `Text`→`string` borrow bounded by owner region, `BYN2308`/`BYN3308`, read parity, LSan clean with 0 bytes leaked across 52 leak-shape cases).

Next compartments in [docs/roadmap/0.6.md](roadmap/0.6.md):
1. **`0.6.1`**: Computed `Map<string, _>` keys & `StrBuf` frees (`Q1400`, `Q1380`).
2. **`0.6.2`**: Leak-free by construction (Spec 036).
3. **`0.6.3`–`0.6.9`**: Module-local extensions, Safe C borrowings `R3`–`R8`, Concurrency Phase 2 tail, Spec 023 catch-up, Round-4 decisions, `std.text`/`std.regex`, `std.time`.

## Post-1.0 (not scheduled before `1.0.0`)

- **Prose translation** (`docs/bayan-spec.md` §22: `bayan format --prose`, `--from-prose`, `bayan-prose`) — explicitly post-1.0 (owner decision 2026-12-04, L13).
- **Evidence-triggered parking lot** — items in [docs/plans/2026-11-05-005-parking-lot.md](plans/2026-11-05-005-parking-lot.md) wait for their concrete triggers; see also [docs/bayan-not-planned.md](bayan-not-planned.md).
- **`wasm64` (`memory64`) & WASI Preview 2**: Extend the existing `wasm32` target with Component Model / DOM host bindings and 64-bit pointer/size ABI in `runtime/bayan-rt.c`.
- **Shell / scripting mode**: Bash-like Bayān (`#!/usr/bin/env bayan run`, `sabk` warm cache, `std.process` pipelines, `std.fs` globs, `std.cli`).
- **Native mobile (iOS & Android)**: `bayan build --target ios-arm64|android-arm64`, `.xcframework`/`.aar` packaging, and thin Obj-C/JNI shims (building on the macOS `lawh` pattern).
- **Freestanding, embedded & OS kernels**: `--freestanding` mode (`core`-only, pluggable allocator, no OS/fiber runtime), `volatile` MMIO, inline `asm`, `@section`, packed structs/bitfields, and freestanding triples (`x86_64`/`aarch64`/`riscv64`/`thumbv7em`).
- **Web UI / JS emitter**: Bayān → ES modules emitter (plus optional `.d.ts`) as the base for a Svelte-like compile-time reactive UI framework.
- **Direct native debug backend**: Optional fast `-O0` / IR backend (e.g. QBE, Cranelift, or a small native backend) for sub-second debug builds without a C compiler, keeping C11/Clang `-O2` for release builds.

## How to work from this roadmap

1. Work on **one minor-release file** at a time (`docs/roadmap/0.6.md`, then `0.7.md`, etc.).
2. Complete compartments in order (`X.Y.0`, `X.Y.1`, …) so each patch release is small, verifiable, and shippable on its own.
3. Keep `docs/bayan-roadmap.md` updated with the current `Version:`, `State of \`dev\` at <sha>, <YYYY-MM-DD>.`, and active focus line before cutting any release.
