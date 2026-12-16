Status: living
Release: unscheduled
Sources: `src/`, `runtime/`, `lib/`, `scripts/`, `docs/bayan-spec.md`, `docs/bayan-build-process.md`, `docs/memory-leaks.md`, `docs/specs/033-owned-text/033-spec.md`, `docs/specs/034-bayan-cc/034-spec.md`, `docs/specs/036-leak-free-by-construction/036-spec.md`.

# Bayān Architecture & Contributor Guide

> A visual, living map of Bayān for both **human engineers** and **AI agents** working side by side.

![Bayān Self-Hosted Architecture Overview](diagrams/bayan-overview.svg)

---

## 1. Compiler Pipeline (`src/`)

Bayān is 100% self-hosted. The compiler takes UTF-8 `.byn` source files through a strict, single-ownership pipeline with no reflection and no parser generators:

```mermaid
flowchart LR
    SRC[".byn Source Files"] --> LEX["Lexer<br/>src/lexer/"]
    LEX --> PAR["Parser<br/>src/parser/"]
    PAR --> SEM["Semantics<br/>src/semantics/<br/>Types · Effects · Regions · Ownership"]
    SEM --> LOW["Lowering (LTree)<br/>src/emitter/lower*.byn<br/>Drops · Handles · Fibers"]
    LOW --> CPRINT["C11 Emitter<br/>src/emitter/cprint/"]
    LOW --> SABK["Sabk Native Backend<br/>src/sabk/ (debug)"]
    CPRINT --> CC["zig cc / cc + runtime/bayan-rt.c"]
    CC --> BIN["Native Binary<br/>macOS · Linux · Windows"]
```

| Directory | Responsibility | Key Entry Files |
|---|---|---|
| `src/driver/` | CLI (`build`, `run`, `test`, `format`, `explain`, `check`), build cache, C driver | `main.byn`, `cc.byn`, `golden.byn` |
| `src/lexer/` | Zero-allocation UTF-8 scanner (`TextSpan` byte offsets) | `lexer.byn`, `token.byn` |
| `src/parser/` | Recursive-descent parser + AST | `parser.byn`, `syntax.byn` |
| `src/semantics/` | Name resolution, type checking, effects, typestate, regions, `t68Shape` | `bound.byn`, `checker.byn`, `shape.byn` |
| `src/emitter/` | LTree lowering, drop insertion (`lowerchannel.byn`), C11 printing (`cprint/`) | `emit.byn`, `cprint/fiber.byn`, `cprint/builtin.byn` |
| `src/sabk/` | Direct native debug backend (x86_64 / arm64) | `sabk/` |
| `runtime/` | Self-contained C11 runtime (allocators, arenas, M:N fibers, channels, IO) | `bayan-rt.h`, `bayan-rt.c`, `tests/` |
| `lib/` | Standard library written in Bayān (`std.io`, `std.path`, `std.time`, ...) | `lib/std/` |
| `bootstrap/` | Checked-in C11 seed (`bayan.c`, `bayan-rt.{c,h}`) for zero-dependency builds | `bootstrap/bayan.c` |
| `editors/` | Language server (`bayan-lsp`) + VS Code / TextMate grammars | `editors/language-server/` |
| `tools/` | Bayān-native developer tools, MCP server (`bayan-mcp`), quality scripts | `tools/` |

---

## 2. Deterministic Memory & Ownership Model

Bayān avoids garbage collection by separating **value lifetimes**, **unique heap owners**, and **scoped arenas**:

```mermaid
flowchart TD
    ALLOC["Heap Allocation"] --> KIND{"What owns it?"}
    KIND -->|"List / Map / Owned&lt;dyn I&gt;<br/>+ Spec 033 Text"| UNIQUE["Unique Owner<br/>Released by ldReleaseHelper<br/>on scope exit / overwrite / clear / remove"]
    KIND -->|"Child / CancelSource / Mutex<br/>Arc / Channel / Sender / Receiver"| HANDLE["Runtime Handle<br/>t81NoteDrop + Spec 036 R1<br/>recursive aggregate drops"]
    KIND -->|"Fiber-local scratch"| FIBER["Child Arena (byn_arena)<br/>Freed atomically when fiber returns<br/>(t68Writable eligibility)"]
    KIND -->|"Explicit Arena"| ARENA["Scoped Arena<br/>Spec 036 R2: unique Arena<br/>auto-freed on scope exit"]
```

- **Current hardening gates:** Linux ASan/LSan (`scripts/hardening/sanitize.sh`), macOS `leaks --atExit`, Fil-C memory safety (`scripts/hardening/filc.sh`), and `scripts/release/memory-gate.sh`.
- **Closing the remaining gaps:** Tracked in [Spec 033 (`Text` + `string`)](specs/033-owned-text/033-spec.md) and [Spec 036 (Leak-Free by Construction)](specs/036-leak-free-by-construction/036-spec.md).

---

## 3. Structured Concurrency & Fiber Runtime

Every concurrent task lives inside a lexical `scope`. No detached background tasks can outlive their parent scope:

```mermaid
sequenceDiagram
    participant Parent as Parent Scope
    participant Cancel as CancelSource
    participant Fiber as Spawned Fiber (Child Arena)
    participant Chan as Channel<T> (Slot Arena)

    Parent->>Cancel: attach(cancel: src)
    Parent->>Fiber: spawn(f) [allocates child arena]
    Fiber->>Chan: send(val) [relocates non-pure val into slot arena]
    Parent->>Chan: recv() [moves val to receiver]
    Note over Fiber: Fiber exits -> child arena freed in O(1)
    Parent->>Cancel: drop temporary handle (t81LowerAttach)
    Note over Parent: Scope exits only after all fibers join
```

---

## 4. Build, Cache, Test & Release Pipeline

```mermaid
flowchart LR
    SEED["bootstrap/bayan.c<br/>+ bayan-rt.c"] -->|"cc / zig cc"| S0["Stage 0<br/>tmp/bootstrap-build/bayan-stage0"]
    S0 -->|"build src/driver"| S1["Stage 1<br/>tmp/bootstrap-build/bayan-stage1"]
    S1 <-->|"keyed by git trees<br/>+ cc + zig version"| CACHE["Local Stage-1 Cache<br/>tmp/stage1-cache/<br/>(0.6s hit)"]
    S1 -->|"--emit-c"| BCHK["bootstrap-check.sh<br/>Verifies bootstrap/ == emitted C"]
    S1 -->|"36 OS/shard jobs"| CI["GitHub Actions CI<br/>Linux · macOS · Windows"]
    CI --> GATE["Release Gates<br/>memory-gate · filc · sanitize · editor-gate"]
    GATE --> REL["Release Artifacts<br/>bayan + bayan-lsp"]
```

---

## 5. One-Command Developer Workflow (`scripts/dev.sh`)

Whether you are a human engineer or an AI agent, start with `scripts/dev.sh`:

```bash
bash scripts/dev.sh doctor                 # Verify zig, cc, branch, cache health
bash scripts/dev.sh build                  # Fast cached stage-1 build (0.6s warm)
bash scripts/dev.sh test run/map-clear     # Run targeted golden or unit tests
bash scripts/dev.sh leaks path/to/app.byn  # Compile & leak-check (macOS leaks / Linux LSan)
bash scripts/dev.sh regen-bootstrap        # Sync bootstrap/bayan-rt.{c,h} & regenerate bayan.c
bash scripts/dev.sh check                  # Run bootstrap-check.sh + docs/check.sh
bash scripts/dev.sh worktrees              # Summarize active vs. merged worktrees
```

---

## 6. Product Platform & Ecosystem Roadmap

Bayān is built to be a pragmatic, joyful systems + product platform alongside Zig, Rust, and Go:

```mermaid
flowchart BT
    BAYAN["Bayān Compiler & Stdlib<br/>(Native · Cross-compile · Zero GC)"]
    SUQ["Suq Package Registry & Workspaces"]
    LSP["IDE & AI Layer<br/>bayan-lsp · bayan-mcp · format · explain"]
    LAWH["Lawh<br/>(UI / Application Layer)"]
    MIDAD["Midad<br/>(Product Layer)"]

    BAYAN --> SUQ
    BAYAN --> LSP
    BAYAN --> LAWH
    LAWH --> MIDAD
```

| Milestone | Focus | Key Specs |
|---|---|---|
| **0.5.6** (now) | Leak fixes, clean Fil-C & LSan gates, deterministic preflight & CI (`actions/cache@v5`) | `fix/leaks-and-build`, `chore/release-0.5.6` |
| **0.5.7** | Unified runtime-handle drops + `Owned<dyn I>` param drop + error payload drops + `bayan cc` (zero external C compiler setup) | [Spec 036 R1/R3/R5](specs/036-leak-free-by-construction/036-spec.md), [Spec 034](specs/034-bayan-cc/034-spec.md), [Spec 035](specs/035-bayan-host-tools/035-spec.md) |
| **0.6.0** | Leak-free by construction (`Text` + `string` split, `unique Arena`) + WASM/Web target polish | [Spec 033](specs/033-owned-text/033-spec.md), [Spec 036 R2/R4](specs/036-leak-free-by-construction/036-spec.md) |
| **0.7+** | First-class product platform: `suq` workspaces, native/web/UI templates (`lawh` / `midad`), fast incremental debug builds (`sabk`) | [Spec 024](specs/024-sabk-native-backend/024-spec.md), [Roadmap](bayan-roadmap.md) |
