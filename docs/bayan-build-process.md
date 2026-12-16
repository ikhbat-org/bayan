# How Bayān is built, tested and released

Status: current, written 2026-12-16 (from the scripts and workflows named in each section; re-check them before relying on a detail).
Release: unscheduled
Sources: `scripts/bootstrap-build.sh`, `scripts/selfhost/land.sh`, `scripts/ci/{ddc,bootstrap-fresh,fixpoint-check,pre-push}.sh`, `.github/workflows/{ci,release,ddc}.yml`, `docs/RELEASING.md`, `docs/bayan-self-hosting.md`, `scripts/hardening/filc.sh`.

This page is the map. `docs/RELEASING.md` is the checklist for a release; this page shows how the pieces fit and where each script sits.

## 1. The compiler builds itself in stages

Bayān is written in Bayān. A C compiler is the only outside tool: the compiler's own generated C is checked in as `bootstrap/bayan.c`, so a fresh machine needs no .NET and no older Bayān.

```mermaid
flowchart LR
    subgraph checked_in["Checked in (bootstrap/)"]
        BC["bayan.c<br/>generated C of src/driver"]
        RT["bayan-rt.c / .h<br/>C runtime"]
    end
    CC["C compiler<br/>$CC, cc, or the pinned zig cc"]
    S0["stage 0<br/>bayan-stage0"]
    S1["stage 1<br/>bayan-stage1"]
    S2["stage 2<br/>ships as bayan"]
    SRC["src/driver/**<br/>.byn sources"]

    BC --> CC
    RT --> CC
    CC -->|"cc -std=c11 -O2 ..."| S0
    S0 -->|"build --mode safe --package src"| S1
    SRC --> S1
    S1 -->|"build --package src"| S2
    SRC --> S2
    S2 -.->|"emit-c: must equal<br/>bootstrap/bayan.c"| BC
```

| Stage | Built by | Script |
|---|---|---|
| 0 | the C compiler, from `bootstrap/bayan.c` + `bootstrap/bayan-rt.c` | `scripts/bootstrap-build.sh` |
| 1 | stage 0 compiling `src/driver` | `scripts/bootstrap-build.sh` (second half) |
| 2 | stage 1 compiling `src/driver` again (release workflow) | `.github/workflows/release.yml`, `scripts/ci/fixpoint-check.sh` |

`scripts/bootstrap-build.sh [--out DIR] [--cache]` is the whole local build. It prints the stage-1 path. Facts that matter:

- C compiler order: `$CC`, then `cc` (not on Windows), then `zig cc`. `zig cc` gets `-mcpu=baseline`, so a compiler other machines run is not tuned to the build machine (Q1322).
- A `zig` on `PATH` must be the version in `.zig-version`, else exit 2. `BOOTSTRAP_ZIG_ANY=1` skips the check.
- `--cache` keeps stage 1 under `tmp/stage1-cache/<key>`; the key is the git tree of `src`, `bootstrap`, `lib`, `runtime` plus the C compiler identity. A dirty tree bypasses the cache.
- Exit 1 names the failed stage and its log (`stage0.log`, `stage1.log`); exit 2 is a usage or setup error.
- Programs the compiler builds go through the same C compiler (`src/driver/cc.byn` takes zig before `cc` unless `BAYAN_CC` is set).

Everyday use: `bash scripts/bootstrap-build.sh --cache`, then run `tmp/bootstrap-build/bayan-stage1 test tests/cases` (or `scripts/test.sh`).

## 2. Keeping `bootstrap/bayan.c` honest

`bootstrap/bayan.c` is generated, never edited. After any change under `src/` or `runtime/` (tests and `*.test.byn` excepted) it is regenerated: stage 1 emits the safe-mode C of `src/driver`, and the runtime files are copied beside it.

```mermaid
flowchart TD
    A["change in src/ or runtime/"] --> B["bootstrap-build.sh<br/>stage 1 from the current bootstrap"]
    B --> C["stage1 build --emit-c --mode safe<br/>--package src src/driver"]
    C --> D["bootstrap/bayan.c<br/>+ bayan-rt.c/.h copied"]
    D --> E["commit: chore(bootstrap): regenerate bayan.c"]
    E --> F{"merge to dev"}
    F --> G["pre-merge hook / bootstrap-fresh.sh:<br/>last compiler change older than<br/>last bootstrap commit?"]
    G -->|no| X["refused: regenerate first"]
    G -->|yes| H["fixpoint-check.sh:<br/>stage 1 C == stage 2 C,<br/>no absolute path, no timestamp"]
    H --> I["ddc.sh: frozen C# compiler builds<br/>the frozen tree; its C == bayan.c"]
```

| Check | Script | Catches |
|---|---|---|
| Fresh | `scripts/ci/bootstrap-fresh.sh <base> <sha>` | a compiler change committed after the last `bootstrap/` commit (order of commits only; seconds) |
| The C matches | `scripts/ci/bootstrap-check.sh` | `bootstrap/bayan.c` differs from what stage 1 emits |
| Fixpoint | `scripts/ci/fixpoint-check.sh` | stage 1 and stage 2 emit different C, or the C holds a path or timestamp |
| Diverse double-compiling (DDC) | `scripts/ci/ddc.sh [REF]`, `.github/workflows/ddc.yml` | a hidden self-reproducing change: the frozen C# compiler (tag `csharp-final`) builds the frozen tree and must emit the same `bayan.c` |

## 3. From an edit to dev

```mermaid
flowchart LR
    E["edit on a work branch<br/>(feat|fix|chore|docs|test/...)"] --> T["tests on the branch<br/>bayan test --only ..."]
    T --> CM["commit<br/>source and expected files in<br/>separate commits (spec 019 R14)"]
    CM --> PC["pre-commit:<br/>golden-commit-check, FREEZE rows"]
    PC --> M["merge --no-ff into dev<br/>pre-merge.sh: docs-check,<br/>bootstrap fresh"]
    M --> PP["pre-push.sh dev<br/>(throwaway checkout, script tests)"]
    PP --> PR["PR to dev<br/>scripts/ci/open-dev-pr.sh"]
    PR --> CI["ci.yml"]
```

Golden cases live in `tests/cases/<kind>/`; `BAYAN_UPDATE=1 bayan test` rewrites expected files. An expected-only commit must name its cause (a sha, a Q number or a task id) in the message. The suite is long: run it on a remote host (wp1 under a memory cap), not on the working Mac.

## 4. What CI runs

`ci.yml` runs on every push and PR:

| Group | Jobs |
|---|---|
| Compiler build | `compiler-linux-x64`, `compiler-osx-arm64`, `compiler-win-x64` |
| Golden suite | `golden-linux-x64`, `golden-osx-arm64`, `golden-win-x64` |
| Other | `other`, `other-win-x64`, `slow-linux-x64`, `slow-osx-arm64`, `range-checks`, `site`, `windows-known-failures` |

Nightly and on-demand workflows: `laws-nightly`, `mutation`, `ddc`, `editor-gate`, `bench-nightly`, `result-cache-nightly`, `llm-eval-nightly`. `pages.yml` deploys the site when `main` changes.

## 5. Cutting a release

The owner merges to `main` and tags. Nothing here publishes by itself.

```mermaid
flowchart TD
    D["dev, VERSION = X.Y.Z-dev"] --> N["roadmap + site pages updated<br/>(install.page, whats-new.page)"]
    N --> CUT["scripts/release/cut.sh X.Y.Z<br/>VERSION, mirrors, doc headers,<br/>CHANGELOG [X.Y.Z]"]
    CUT --> RG["regenerate bootstrap/bayan.c<br/>(reports the new version)"]
    RG --> REV["review CHANGELOG<br/>docs/check.sh"]
    REV --> MG["memory gate<br/>scripts/release/memory-gate.sh"]
    REV --> FC["Fil-C gate<br/>scripts/hardening/filc.sh<br/>(wp1 Debian WSL)"]
    REV --> PF["scripts/release/preflight.sh"]
    MG --> C["release commit on a branch<br/>chore/release-X.Y.Z"]
    FC --> C
    PF --> C
    C --> DR["release.yml dry run<br/>dry_run: true, X.Y.Z-rc.N"]
    DR -->|"any job red: fix, re-dispatch"| C
    DR -->|all green| MM["owner: merge to main"]
    MM --> TAG["owner: tag vX.Y.Z"]
    TAG --> WF["release.yml on the tag:<br/>6 targets, gates, draft release"]
    WF --> PUB["owner: publish the draft"]
    PUB --> POST["PDFs (docs-pdf.sh),<br/>next-dev.sh X.Y.(Z+1),<br/>install the new release locally"]
```

Jobs in `release.yml`, and what each needs:

```mermaid
flowchart LR
    build["build<br/>6 targets"] --> docs
    build --> release
    memgate["memory-gate<br/>Linux + macOS"] --> release
    leak["leak-check<br/>LSan ratchet"] --> release
    editor["editor-gate"] --> release
    laws["laws<br/>(or laws-reuse)"] --> release
    ddc["ddc + reexport"] --> release
    docs --> release
    release["release (draft)<br/>skipped on a dry run"]
```

Gates, in one line each:

- **Memory gate** (`scripts/release/memory-gate.sh`, `docs/memory-leaks.md`): bounds on the runner, the compiler and the LSP; a golden shard checks that a run over `tests/cases` stays under 15 MB.
- **Leak check** (`scripts/hardening/sanitize.sh --lsan`, ratchet `scripts/hardening/lsan-ratchet.tsv`): each golden `run/` case may leak at most its recorded bytes; rows only go down. Runs only in `release.yml`.
- **Fil-C gate** (`scripts/hardening/filc.sh`, owner decision 020): every `run/` case built with Fil-C's memory-safe C compiler; exit 0 means 0 findings and every case built. Fiber cases need a Fil-C fiber backend and are listed as unchecked today.
- **Laws, editor gate, DDC**: the enacted laws' full tier, the language-server memory tests, and section 2's double-compiling.

## 6. Hosts

| Host | Used for |
|---|---|
| Working Mac | editing, quick single-case tests; no suites, no sanitizer runs |
| wp1 (Windows; Debian under WSL) | full golden suite, ASan/LSan, Fil-C, bootstrap regeneration; warm clone `~/code/warm`, locked with `~/code/warm.lock` |
| wlt1, bayan-test01 | golden shards |
| GitHub Actions | `ci.yml`, `release.yml` dry runs and releases |

## 7. Where things live

| Item | Path |
|---|---|
| Version source | `VERSION` (mirrors: `src/driver/main.byn`, `tests/cases/out/dist.tree`, `README.md`) |
| Bootstrap | `bootstrap/bayan.c`, `bootstrap/bayan-rt.c`, `bootstrap/bayan-rt.h` |
| Release scripts | `scripts/release/` (`cut.sh`, `set-version.sh`, `next-dev.sh`, `preflight.sh`, `memory-gate.sh`, `docs-pdf.sh`) |
| CI helper scripts | `scripts/ci/` |
| Hardening (ASan, LSan, Fil-C) | `scripts/hardening/` |
| Workflows | `.github/workflows/` |
| Release checklist | `docs/RELEASING.md` |
