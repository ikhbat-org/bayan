# 0.5.7–0.6.0 Roadmap Plan: Lawh UI Needs, `bayan cc`, Fil-C Everywhere & Self-Hosted Speedups

Status: in progress; the 0.5.7 column moved to 0.5.8 except what decision 032 (docs/decisions/2026-12-18-032-release-057-scope-and-owner-picks.md) lists
Release: unscheduled
Sources: `docs/specs/034-bayan-cc/034-spec.md`, `docs/specs/036-leak-free-by-construction/036-spec.md`, `docs/specs/033-owned-text/033-spec.md`, `docs/specs/020-test-result-cache/020-spec.md`, `docs/specs/027-concurrency/027-spec.md`, `/Users/sy/Developer/ikhbat.org/coordination.md`, Lawh `work/milestones.md` & `work/todo.md`

---

## 1. Lawh UI Framework ↔ Bayān Dependency & Release Matrix

Audited against Lawh (`extrode.com/lawh`: `work/milestones.md`, `work/todo.md`, `docs/architecture/001-platform-boundary.md`, `docs/specs/013-responsive-ui/013-spec.md`) and `/Users/sy/Developer/ikhbat.org/coordination.md`.

| ID | Bayān Capability Needed by Lawh | Why Lawh / Midad Needs It | Target Release |
|---|---|---|---|
| **L1** | **FFI callbacks + handle registry (`§18.1`) + `p.value` deref in `unsafe`** | AppKit `drawRect:` live-resize redraw (currently holds old frame during edge drag), `insertText:` IME, native delegates (Lawh P8) | **`0.5.7`** |
| **L2** | **`bayan cc` (Spec 034)** — C & Objective-C driver + bundled LLVM/clang + per-target sysroots | Compile Lawh's AppKit `.m`, Win32 `.c`, and Linux glue with Bayān's target names & mode flags; zero external `zig` install for users | **`0.5.7`** (CLI + ObjC/C) → **`0.5.8`** (bundled sysroots, drop `zig`) |
| **L3** | **`comptime if Target.os` (Spec 031)** | Single `kit.platform` module compiling on macOS, Windows, and Linux without splitting OS backends into separate entry-only modules | **`0.5.7`** |
| **L4** | **C function-pointer type (Q1379)** | Windows UIA (UI Automation) COM vtable calls for Lawh Milestone 5 | **`0.5.7`** |
| **L5** | **Leak-free by construction (Spec 036 + Spec 033 `Text`)** | Eliminate `CancelSource`-in-struct-to-`spawn` leak (48 B), error-union/temp-arg leaks in loop conditions & `if let`, `Utf8.tryDecode` & field string reassignments | **`0.5.6`** (runtime/map/cancel/channel) → **`0.5.7`** (Spec 036 P1) → **`0.6.0`** (Spec 033 `Text` + `unique Arena`) |
| **L6** | **Spec 027 Phase 2: compute cancellation, run-loop bridge, `uses blocks` & watchdog** | (a) `.compute` pool jobs see `CancelToken` (Lawh 013 B4: cancelled `.replace` jobs currently run to completion); (b) fiber event loop coexists with AppKit `NSRunLoop` / Win32 message loop; (c) blocking-call marker & watchdog so UI thread never stalls | **`0.5.8`** |
| **L7** | **Markup lowering / declarative UI syntax** | Lawh Milestone 3 (declarative views & remaining standard controls) | **`0.6.0`** |
| **L8** | **UI ergonomics & stdlib completeness** | `Set<T>` (replaces `u32` bitmasks in `kit.ui.node`), `assertPanics` in `bayan test`, module-level `Atomic<u32>`, tuple destructuring (`let (a, b) = f()`), borrowed `ReadOnlySpan<u8>` fields in view structs (`graphemes(text)`) | **`0.5.8`** (`Set<T>`, `assertPanics`, `Atomic`) → **`0.6.0`** (borrowed view structs, destructuring) |
| **L9** | **Fil-C + LSan in every CI and release build** | Guarantee every Lawh/Midad release builds on a verified memory-safe, zero-leak Bayān compiler & runtime | **`0.5.7`** (wired in `ci.yml` + `release.yml`) |

---

## 2. Spec 034 (`bayan cc`): Replacing `zig cc` with a Self-Contained Multiplatform Bayān Toolchain

Goal: a user downloads **one Bayān package** and can compile & cross-compile Bayān, C, and Objective-C for macOS, Linux, and Windows with **zero external `zig` or C compiler installs**.

### Phase A (`0.5.7` — Unified Driver in Bayān)
1. Implement `bayan cc <args>` in `src/driver/cc.byn` sharing the exact target table, mode flags (`debug`/`safe`/`fast`), and discovery order with `bayan build` (Spec 034 R1–R4, R6–R8).
2. Accept `.c`, `.m` (Objective-C), `.s`/`.S`, `.o`, `.a` inputs and `--target <bayan-target>` (`macos-arm64`, `macos-x64`, `linux-x64`, `linux-arm64`, `win-x64`, `win-arm64`, `wasm32-wasi`).
3. Teach `bayan doctor` to report the resolved C compiler, version, and source path (R4).

### Phase B (`0.5.8` — Bundled LLVM/Clang + Bayān-Built Sysroots, Drop `zig`)
1. Package minimal `clang` + `lld` per host OS alongside `bayan`.
2. Build and version Bayān's own cross-target link inputs (following Zig's approach, written in Bayān build tooling):
   - **Linux:** `musl` headers + CRT + `libc.a` per arch (`x86_64`, `aarch64`)
   - **Windows:** `mingw-w64` headers + `.def` → `.lib` import libraries (`x86_64`, `aarch64`)
   - **macOS:** `.tbd` link stubs for system frameworks (`AppKit`, `CoreText`, `CoreGraphics`, `QuartzCore`, `Foundation`)
3. Package licenses alongside the toolchain (R9) and remove `zig` from `scripts/ci/install-zig.sh` and user requirements once all cross-build parity tests pass (L-b).

---

## 3. Self-Hosted Performance Plan (Cache 020 + Fibers 027)

Audit of `src/driver/` on 2026-12-16 showed **0 uses of Spec 027 fibers** (`spawn`/`scope`/`Channel`) in `build.byn`, `test.byn`, `golden.byn`, or `mutate.byn`, and **no per-module C object cache** in `bayan build`.

| Optimization | Target Release | Expected Speedup |
|---|---|---|
| **1. `scripts/dev.sh build` Stage-0 reuse** (shipped in `0.5.6`) | **`0.5.6`** (done) | `src/` edit rebuild: `115.1s → 29.5s` (**3.9x**); clean tree: **`0.51s`** (**227x**) |
| **2. Per-module C emission + content-hashed `.o` cache** (Spec 020 extension in `bayan build`) | **`0.5.7`** | Incremental `src/` rebuild: `29.5s → ~2–4s` (**~10x**) |
| **3. Spec 027 fiber pool for parallel `.c → .o` compilation** (`scope` + `Channel<ModuleJob>`) | **`0.5.7`** | Cold/multi-module C compile: **4–8x** across CPU cores |
| **4. Spec 027 fiber-scheduled `bayan test`, `golden`, and `mutate`** (replaces sequential/forked loops) | **`0.5.7`** | Test & mutation suites: **3–6x** faster |
| **5. Stage-0 `-O1` in CI/dev** (measured `58.8s` vs `66.2s`, identical `emit-c` speed) | **`0.5.7`** | `-7.4s` every cold bootstrap |
| **6. Enable Spec 020 result cache on PR/branch CI** | **`0.5.7`** | Skip unchanged golden shards in CI |

---

## 4. Fil-C + LSan in Every Build

- **`.github/workflows/ci.yml`:** `filc-linux-x64` job runs on every push/PR/dispatch, reuses `compiler-linux-x64`, caches Fil-C via `actions/cache@v5` keyed on `scripts/hardening/versions.env`, and runs `scripts/hardening/filc.sh`.
- **`.github/workflows/release.yml`:** `filc` job gates `release` alongside `memory-gate` and `leak-check` (`sanitize.sh --lsan`), ensuring no release can ship with a Fil-C finding or leak regression.
