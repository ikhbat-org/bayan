# 040 — AI-Era Tooling, `kit.llm`, and Tiny-LLM Sidecar

Status: draft
Release: unscheduled (target 0.6.0)
Sources: Neon architecture & eval sessions (2026-12-20, 2026-12-28); `docs/bayan-spec.md` §3.6, §3.17, §7.9, §12, §14, §15.1, §16.4–§16.5, §20, §21.2, §22, Appendix A; `docs/specs/020-test-result-cache/020-spec.md` (R13); `docs/specs/025-llm-eval-set/025-spec.md`; `docs/specs/033-owned-text/033-spec.md`; `docs/specs/037-fast-mutation-engine/037-spec.md`; `docs/specs/038-diagnostic-codes/038-spec.md`; `docs/handoffs/2026-12-29-1215-mcp-code-graph-0510.md` (commit `140be4169d`)
Created: 2026-12-29

## Problem

Bayān is a new systems language with strict compile-time guarantees (type-first syntax, particles and own-name labels, `uses` effects, `fails` error sets, `states`/`becomes` typestate, `Untrusted<T>` taint tracking, and `unique` ownership). General-purpose coding models lack training exposure to these rules, causing avoidable syntax and borrow retries. At the same time, Bayān applications that call LLMs need compile-time prompt-injection isolation, deterministic token budgets, and schema guarantees without expanding core compiler complexity or breaking deterministic builds.

Before committing compute to any custom small model, Bayān needs:
1. Compiler-backed machine-readable context (`--mutate --json`, positional label fix-its, typestate reachability, and a shared `bayan query` / `bayan-mcp` query engine).
2. A pure-library `kit.llm` package plus remaining file-taint closure (`Io.openUntrusted`), with `@derive(Schema)` deferred cleanly behind `comptime`.
3. Extended deterministic evaluation (`bayan-eval`, building on Spec 025's `tools/llm-eval.byn`) and a zero-API-cost AST harvester (`bayan-extract`) with strict decontamination and gated progression toward an opt-in local tiny-LLM sidecar (`bayan assist`).

## Completed 0.5.9 Baseline

The following items from the design sessions landed in `0.5.9-dev` (verified at `9ee231616f`) and are not re-proposed here:

- **Doc-drift cleanup and `?.` specification (Prep 0):** `List.select` landed; `map` → `select` is diagnosed under `BYN2801` (`RenamedMember`, formerly `BYN2230` before Spec 038 renumbering); `I`-prefixed interface naming (`IDisplay`, `BYN5205`) is settled; `?.` semantics are documented in `docs/bayan-spec.md` §3.6 (runtime implementation remains scheduled post-0.5).
- **Structured diagnostics (`related` and `mismatch`):** `src/semantics/json.byn` emits additive `mismatch` (`kind` in `type|state|effects|error-set|label`, `expected`/`actual`, `extra`/`missing`) and `related` (up to 16 secondary spans with `role` in `origin|use|ends|moved|call|declaration|limit` and optional `step`).
- **Typed holes (`???`):** Landed as `BYN2365` (`TypedHole`, originally `BYN2249` before Spec 038) with Appendix A updated, `bayan check --allow-holes`, and structured `hole` JSON (`expected`, `uses`, `fails`, `scope` up to 64 locals, reserved empty `fits: []`).
- **Omitted-label fix-its and own-name labels:** Required parameters without particles take their own name as label (`BYN5104` `ArgumentNeedsParticle`, formerly `BYN5005`, already emits insertion `fixes`; `BYN2501` `UnknownParameter` emits suggestion `fixes` on fuzzy matches).
- **Bulk `stdin` taint closure:** `Io.stdin.readAll()` and `Io.stdin.readAllBytes()` return `Untrusted<string>` and `Untrusted<List<u8>>` (`changelog.d/2026-12-24-stdin-untrusted.md`), matching `readLine(max:)` and `read(to:)`.
- **Owned-text direction (superseding Q1400 Option A):** The December 20 Q1400 scratch-arena note for `List.select` string allocations is superseded by Spec 033 (`docs/specs/033-owned-text/033-spec.md`: `string` borrows, `Text` owns) for `0.6.0`, sequenced with Spec 036.
- **Spec 025 eval foundation:** `tools/llm-eval.byn` and 80 `dev` tasks under `evals/llm/tasks/` (plus the separate private `heldout` repository) already provide sandboxed `score`, `recheck`, and `run` with `--retry-diagnostics`.

## Architectural Invariants

Every track in this spec obeys five hard invariants:

- **I1 — No LLM in core compiler commands:** `bayan build`, `bayan check`, `bayan run`, `bayan test`, `bayan format`, and `bayan dist` never load weights, call an LLM endpoint, or depend on non-deterministic inference. Emitted C and native binaries remain byte-identical with or without any sidecar installed.
- **I2 — Opt-in sidecar only:** Local model assistance ships solely as an optional sidecar (`bayan assist`), with weights installed on explicit user command (`bayan assist install`) under `$BAYAN_CACHE/models/`.
- **I3 — Mandatory compiler-in-the-loop verification:** Any code produced or suggested by `bayan assist` passes `bayan format --check`, `bayan check --diagnostics json`, and (when tests exist) `bayan test` before being presented as verified. Unverified generations are labeled as draft suggestions.
- **I4 — Zero prompt-injection boundary:** `LlmRequest.instruction` accepts trusted `string` only (`Untrusted<string>` fails at compile time); external payloads travel through `Untrusted<string> input`; all model outputs return wrapped in `Untrusted<T>` until cleared by deterministic policy code.
- **I5 — Cache soundness and `mb1` memory safety:** All release, nightly full-tier, laws, pre-push, and `main` verification runs keep Spec 020 R13 cache reuse disabled (`BAYAN_RESULT_CACHE=off`). Per `AGENTS.md`, no heavy eval sweeps, mutation batches, or training runs execute on `mb1` without explicit owner approval; single small fixed probes on `mb1` run under `BAYAN_MAX_MEMORY=512M`, while sweeps and full suites run on `wp1` (`systemd-run --user --scope -p MemoryMax=4G` / `12G`), explicitly approved M1 sessions, or remote GPUs.

## Diagnostic Code Policy

Under Spec 038 (`038-diagnostic-codes`), diagnostic numbers are frozen after `0.5.9`. This spec never hardcodes unallocated codes (prior draft placeholders such as `BYN0900`, `BYN7013`, `BYN7014`, or `BYN_OPT_*` are invalid; `BYN7013` and `BYN7014` are already live for typestate transitions). Every new diagnostic added by this spec MUST be allocated through `scripts/agents/alloc-id.sh diag --group NNN` at implementation time:

- Optional chaining `?.` errors (when `?.` implements post-0.5): allocate in `232x` (optionals) and `311x` (mutability) via `alloc-id.sh`.
- Typestate reachability and dead-sink warnings (Track 1 R3): allocate as warnings in `79xx` (`contract/state lints`) or `70xx` via `alloc-id.sh`.

## Requirements

### Track 1 — Compiler Oracle, Shared Query Engine, and Eval/Extract Tooling

- **R1 — `bayan test --mutate --json`:** Extend `src/driver/mutate.byn` and `src/driver/test.byn` so `bayan test --mutate --json` prints one structured JSON report to stdout (and writes the matching `mutation` object alongside `bayan-quality.json`) containing `summary` (`total`, `killed`, `survived`, `timedOut`, `notReached`, `marked`, `notEmitted`, `scorePercent`, `buildMs`, `meanMutantMs`, `maxMutantMs`), `surviving` (`id`, `file`, `span`, `operator`, `original`, `mutated`, `suggestedCase`), and `warnings` (such as `markedMutantKilled`). Coordinate schema fields with Spec 037 R7 so one JSON format serves CLI, CI, and agents.
- **R2 — Deterministic wrong-label replacement fix-its:** `BYN5104` (`ArgumentNeedsParticle`, formerly `BYN5005`) already emits insertion `fixes` when a label is omitted. Extend call-site binding (`src/semantics/calls.byn`) so that when a wrong particle or label is passed in an unambiguous positional slot (for example `on:` where `at:` is declared), the diagnostic emits `mismatch` (`kind: "label"`, `expected`, `actual`) and a machine-applicable `fixes` replacement span rewriting the wrong label to the declared particle or own-name label.
- **R3 — Typestate reachability and dead-sink warnings:** Add a non-blocking sema pass over every `struct` declaring `states { … }` (`SPEC §3.17`) within its declaring module:
  - Build the directed transition graph from entry states (literals `T.s { … }` and factory return types) and edges (`becomes .toState` on `ref this` and consuming `move this` / `move T.a` → `T.b` transitions).
  - Emit a suppressible warning (allocated via `alloc-id.sh`) for any declared state unreachable from all entry states (scoped to private or `@sealed` structs where the module controls construction, or structs with no publicly constructible fields).
  - Emit a suppressible warning (allocated via `alloc-id.sh`) for any non-terminal state with zero outgoing transitions and zero read-only observer methods/properties.
  - Both warnings accept `@allow(BYN####) because "…"`, never change exit codes of valid builds, and leave emitted C byte-identical.
- **R4 — Shared query engine for `bayan query` CLI and `bayan-mcp`:** Rather than building separate analyzers for CLI and MCP, extract one read-only compiler/LSP query engine shared by `bayan-mcp` (`0.5.10` handoff `docs/handoffs/2026-12-29-1215-mcp-code-graph-0510.md`) and a thin `bayan query` CLI facade:
  - Subcommands: `bayan query sig <symbol>`, `members <Type> [--include-derived]`, `effects <symbol>`, `state-graph <Type>`, `callers <symbol>`, `callees <symbol>`.
  - Flags: `--json` and `--budget <tokens>` (token estimate `ceil(utf8_bytes / 4)`, zero external tokenizer). Budget enforcement never truncates mid-JSON; it drops lower-priority entries and sets `"truncated": true, "remaining": <n>`.
  - Exit codes follow `SPEC §21.2`: `0` success, `1` compile error in queried module, `2` unknown symbol or usage error.
- **R5 — Conditional `hole.fits` and transitive effect call-chain spans (eval-gated):** Keep `hole.fits` empty (`[]`, as shipped in `0.5.9`) and keep single-hop `related` spans until `bayan-eval` diagnostic histograms show a measured gap:
  - Populate `hole.fits` (top `k ≤ 8` in-scope values and zero-/one-arg expressions matching `expectedType` and `expectedState`, respecting move/borrow state) only if `bayan-eval` shows typed-hole `pass@1` trailing due to identifier lookup errors.
  - Extend `BYN6003`/`BYN6004`/`BYN6005` `related` entries with multi-hop `step` call-chain spans only if effect-repair tasks fail to resolve transitive origins in 1 turn.
- **R6 — `bayan-eval` extension over Spec 025 (`tools/llm-eval.byn`):** Extend `tools/llm-eval.byn` (keeping Spec 025's sandboxed `score`/`recheck`/`run` and `dev`/`heldout` split intact per `AGENTS.md` Bayān-tooling rules; `starter/eval-runner.py` is an audited bootstrap reference only) with:
  - Multi-turn `maxTurns` loop (`pass@1`, `pass@3`, `meanTurnsSolved`, `meanTokensPerTask`) and `plain` vs `oracle` comparison mode (`--diagnostics json`, `--allow-holes`, compact `bayan query --budget` context).
  - Additional task buckets: `greenfield`, `hole` (`BYN2365`), `repair` (`related`/`mismatch`), `mutate` (`bayan test --mutate --json`), and `migrate`.
  - Per-run diagnostic histogram (`errorHistogram` by `BYN####` code) and guardrail failures on unrequested `unsafe`, `trustUnchecked()`, or empty `test` bodies.
  - Explicit `surface: "code" | "prose"` seam in task metadata and runner CLI (`"code"` active now; `"prose"` activates post-1.0 when `bayan format --from-prose` lands per `SPEC §22`).
  - Target expansion: 50–100 new agent-ergonomics tasks complementing Spec 025's existing 80 `dev` tasks (and private `heldout` expansion).
- **R7 — `bayan-extract` deterministic AST harvester (`tools/eval/`):** Build a standalone Bayān tool in `tools/eval/` (zero LLM API cost) that walks verified `.byn` packages and emits deduplicated JSONL pairs across four modes:
  - `--mode holes`: replaces a target AST expression, argument, return value, or `become` payload with `???`, captures `bayan check --allow-holes --diagnostics json`, and emits `{input, hole, target}`.
  - `--mode repairs`: injects one controlled semantic/syntax perturbation (particle swap, missing `uses` effect, dropped `try`, `select`→`map` `BYN2801`, live-borrow mutation `BYN3323`), verifies the expected `BYN####` fires via `bayan check --diagnostics json`, and emits `{brokenFile, diagnostics, target}` (discarding silent mismatches and logging them as compiler-fuzzer findings).
  - `--mode mutants`: masks one `test` block, runs `bayan test --mutate --json`, and pairs newly surviving mutants with the masked `test` block.
  - `--mode prose` (post-1.0): runs `bayan format --prose` and verifies `format(fromProse(toProse(code))) == format(code)`, emitting parallel `{prose, code}` pairs and flagging round-trip drift as compiler bugs.
  - **Decontamination and balance controls:** Strictly exclude `evals/llm/` and any `heldout` path (preserving Spec 025 R20/R23/R24); enforce `--exclude-glob` and `--max-compiler-share 0.20` so compiler-internal workarounds never dominate `lib/std` and real Bayān applications.

### Track 2 — Remaining I/O Taint Closure, `kit.llm`, and `@derive(Schema)`

- **R8 — Path-origin file taint (`Io.openUntrusted`):** Because `Io.stdin.readAll()` and `Io.stdin.readAllBytes()` already return `Untrusted<…>` in `0.5.9`, close the remaining file-taint gap without adding boilerplate to trusted config loaders:
  - Trusted `Path` reads (`Io.readText`, `Io.readFile`, `Io.open`) keep returning plain `string`/`List<u8>`/`File`.
  - Add `Untrusted<File> Io.openUntrusted(Untrusted<Path> path) uses fs fails IoError` (or a type-based `Io.open(Untrusted<Path>)` overload once `SPEC §10` type overloads land) whose read methods return `Untrusted<…>` values.
- **R9 — `kit.llm` Phase 4A (pure-library package, pre-`comptime`):** Ship `kit.llm` as an isolated path-dependency package (`Dep { name: "local/llm", path: … }`, matching `kit.tz` and `kit.intl` in `docs/bayan-library-tiers.md`) with zero new core keywords, zero new core effects, and zero new `provide` handlers (preserving `BYN6101`):
  - Core types (starter skeleton in `starter/kit-llm-api.byn`): `LlmError` (`refused`, `budgetExceeded`, `invalidOutput`, `rateLimited`, `transport`), `struct unique TokenBudget` (`limit`, `spent`, `remaining`, `isExhausted`, `reserve`, `refund`), `LlmRequest` (trusted `string instruction`, `Untrusted<string> input`, `string schemaJson`, `i64 maxTokens = 512`), and `ILlmClient` (`complete(ref this, LlmRequest request, with ref TokenBudget budget) uses net, alloc, suspend fails LlmError`).
  - Generic helper `infer<T>` taking `ref ILlmClient`, trusted `instruction`, `from Untrusted<string> input`, `with string schemaJson`, `by (Untrusted<string> -> T fails DecodeError<T>) parse`, `ref TokenBudget budget`, returning `Untrusted<T>`.
  - Deterministic offline test double `FakeLlm : ILlmClient` accepting scripted replies (`.ok`, `.refused`, `.rateLimited`), runnable under `Io.Simulated` and `scope(timeout:)` with zero network access.
- **R10 — `kit.llm` Phase 4B (`@derive(Schema)` and `ISchema<TSelf>`, post-`comptime`):** Blocked on `SPEC §12` (`comptime`), `§5.3` (`@derive`), and `§3.15` (`static abstract`).
  - Define `public interface ISchema<TSelf> where TSelf : ISchema<TSelf> { static abstract string schemaJson() }`.
  - `@derive(Schema)` inspects `typeof(T).fields` and `T.rules` (`SPEC §7.9`) at compile time and emits static `.rodata` JSON Schema: `struct` → closed object (`"additionalProperties": false`, non-`T?` fields required); `union` → tagged `"oneOf"` over camelCase case names; `Rule.length(a..=b)` → `minLength`/`maxLength`; `Rule.range(a..=b)` → `minimum`/`maximum`; `Rule.kind(Email | Url | Date)` → `"format"`; `Secret<T>` field → `BYN8203` unless explicitly annotated (`@json(expose) because "…"`); `Uptime` field → compile error matching `SPEC §16.5`.
  - Add a zero-boilerplate `infer<T>` overload when `T : ISchema<T>, IJsonDecode<T>`, keeping `TokenBudget`, `LlmError`, and `Untrusted<T>` return guarantees identical.
- **R11 — Owned-text compatibility (Spec 033 alignment):** Once Spec 033 (`string` borrows, `Text` owns) lands in `0.6.0`, update `LlmError` payloads, `LlmRequest` owned fields, and `ILlmClient.complete` return type (`Untrusted<Text>`) so multi-turn LLM pipelines free response buffers deterministically without leaking under `General`.

### Track 3 — Opt-In Tiny-LLM Sidecar (`bayan assist`) and Training Gates

- **R12 — Sidecar lifecycle and local serving:** `bayan assist` is an opt-in sidecar subcommand (or sibling binary) outside core compilation:
  - `bayan assist install [--model <id>]` downloads verified quantized weights (GGUF or MLX safetensors, SHA-256 checked) into `$BAYAN_CACHE/models/`.
  - Local serving targets `llama.cpp` (cross-platform CPU/Metal/CUDA GGUF) or `mlx_lm` (Apple Silicon), never requiring cloud keys.
  - Decoding supports grammar-constrained output (GBNF / JSON Schema aligned with Bayān's grammar) wrapped inside the mandatory compiler verification loop (I3).
- **R13 — Four user-facing roles:**
  1. **Typed-hole fill (`bayan assist fill`):** Reads `BYN2365` `hole` JSON + `bayan query --budget` context and proposes verified replacements for `???`.
  2. **Diagnostic repair (`bayan assist fix`):** Reads `bayan check --diagnostics json` (`related` + `mismatch`) and proposes minimal verified patches.
  3. **Mutation-killing test synthesis (`bayan assist test`):** Reads `bayan test --mutate --json` surviving mutants and synthesizes tests that kill them and pass `bayan test`.
  4. **Foreign-language migration (`bayan assist migrate`):** Translates small snippets from mainstream languages into canonical Bayān, verified by `bayan format --check` and `bayan check`.
- **R14 — Three internal contributor roles:**
  1. **Golden/eval task authoring assist:** Drafts candidate `dev` tasks and reference checks (always verified by `tools/llm-eval.byn recheck`; never used to leak `heldout`).
  2. **Diagnostic-message and fix-it audit:** Identifies recurring `BYN####` failure clusters from `bayan-eval` histograms to prioritize compiler ergonomics fixes before throwing more model capacity at a problem.
  3. **Mutation-coverage gap closure:** Targets surviving mutants in `lib/std` and `tools/` using verified test patches (Spec 037 workflow).
- **R15 — Gate 1 (`bayan-eval` + `bayan-extract` readiness):** Before any fine-tuning spend, complete R1, R2, R4, R6, and R7; run baseline scorecards (`plain` vs `oracle`) across at least one strong frontier model and one unadapted small local model to prove compiler oracle context improves `pass@1` / `pass@3` and to capture initial `errorHistogram` baselines.
- **R16 — Gate 2 (Canary pilot on small baseline model):** Run a low-cost pilot (baseline recommendation: `Qwen3.5-0.8B` — verify current open-weight small-model family and cloud rates at execution time) on ~2,000 extracted/synthetic pairs against ≥ 50 held-out tasks. Goal: prove end-to-end CPT/SFT/GRPO plumbing and confirm that `???` + `related` + `mismatch` allow a sub-1B model to self-heal in ≤ 3 turns. Discard pilot weights afterward.
- **R17 — Gate 3 (Shippable `bayan-coder-2b` v1 readiness bar):** Commit full CPT → SFT → GRPO training for a shippable v1 sidecar (baseline recommendation: `Qwen3.5-2B`, quantized `Q4_K_M` / `Q8_0`; verify model family at execution time) only when all five criteria hold:
  1. Core `lib/std` idioms are landed (`Set<T>`, `select`, `?.`, generic `type` aliases, Spec 033 `Text`, uniform `Untrusted<T>` on I/O).
  2. At least 2–3 non-compiler Bayān applications exist in the gold seed corpus, with compiler-internal source capped at `≤ 20–25%` of total seed tokens.
  3. Frontier models reach `≥ 75–80%` `testPass3` on `bayan-eval` (confirming the spec, prompt context, and verifier are sound).
  4. Every held-out task passes `recheck` on the target compiler commit with strict decontamination verified (zero overlap with training JSONL).
  5. Trained checkpoint beats the unadapted base model by a clear margin on `heldout` `testPass1` and `testPass3` under identical hardware/quantization reporting (Spec 025 R32).
- **R18 — Optional sovereign micro-FIM model (Path 2, post-1.0):** After 1.0 stabilizes syntax and `lib/std`, optionally train a small sovereign fill-in-the-middle (FIM) completion model (`180M–350M` parameters) for sub-50 ms inline editor autocomplete in `bayan-lsp`, using the same verified corpus and decontamination pipeline.

## Acceptance Criteria

- Given `bayan test --mutate --json` on a module with an untested boundary, stdout is valid JSON listing the surviving mutant with `file`, `span`, `operator`, `original`, and `mutated`, and default text output without `--json` is unchanged (R1).
- Given a call passing a wrong particle in an unambiguous slot, `bayan check --diagnostics json` emits `mismatch` (`kind: "label"`) and a machine-applicable `fixes` replacement span that makes the call compile when applied (R2).
- Given a `@sealed` struct with an unreachable state and a dead-sink state, `bayan check` emits both allocated warnings, `@allow(BYN####) because "…"` silences each, and emitted C is byte-identical (R3).
- Given `bayan query state-graph Order --json` and `bayan query callers hotFn --budget 80 --json`, both return valid JSON backed by the same query engine as `bayan-mcp`, with `"truncated": true` and `remaining > 0` when over budget (R4).
- Given `Io.openUntrusted(untrustedPath)` read output passed directly into `LlmRequest.instruction` or `Io.run`, compilation fails with `BYN8103` / `BYN2300` (R8, R9).
- Given a `FakeLlm` test in `kit.llm` inside `scope(timeout: 2s)` under `Io.Simulated`, budget exhaustion (`LlmError.budgetExceeded`), refusal, and policy-gate rejection pass deterministically with zero network calls (R9).
- Given `bayan-extract --mode holes` and `--mode repairs` run over `lib/std`, zero records reference `evals/llm/` or `heldout`, compiler share stays `≤ 20%`, and every extracted repair record reproduces its recorded `BYN####` under `bayan check --diagnostics json` (R7).
- Given `bayan build` on any project with or without `bayan assist` installed, emitted C and compiled artifacts are byte-identical (I1, I2).

## Open Owner Decisions

- **OD1 — `style.align` default:** Keep `align: .runs` as the default in `docs/bayan-style.md` or switch default to `.none` to reduce token churn in diff-oriented AI edits?
- **OD2 — `BYN5921` (`UnknownWord`, formerly `BYN5014`) policy:** Keep `BYN5921` warning-on-by-default for domain/identifier vocabulary, or default it to note/opt-in for packages with non-English/domain acronyms so generated code does not hit false positives?
- **OD3 — `kit.llm` repository and package home:** Incubate `kit.llm` in a separate sibling repository (`ikhbat-org/bayan-kit-llm`, matching `lawh`/`midad` repo boundaries) or under an in-tree `kits/llm/` path dependency before 1.0?
- **OD4 — `bayan-eval` implementation path:** Extend `tools/llm-eval.byn` directly in Bayān from day one (strictly following `AGENTS.md` and Spec 025 R35) vs running a short-lived Python bootstrap (`starter/eval-runner.py`) only for initial Gate 1 cloud API probing before porting into `tools/llm-eval.byn`?
- **OD5 — Gate 2 canary training hardware:** Run the Gate 2 `0.8B` canary on the owner's M1 64 GB (`mlx-lm`, requires explicit `mb1` exception approval) or strictly on remote GPU (Modal / RunPod / Vast.ai) to keep `mb1` untouched?
- **OD6 — Path 2 sovereign micro-FIM (`180M–350M`) timing:** Keep strictly post-1.0 (recommended, after `lib/std` and grammar freeze) or prototype earlier alongside `bayan-lsp`?
