# 040 — Tasks: AI-Era Tooling, `kit.llm`, and Tiny-LLM Sidecar

Status: draft
Release: unscheduled (target 0.6.0)
Sources: `docs/specs/040-ai-era-tooling-and-tiny-llm/040-spec.md`; `docs/specs/040-ai-era-tooling-and-tiny-llm/040-plan.md`
Created: 2026-12-29

## Phase 0 — `0.5.10` Runway (Compiler Oracle & Shared Query Engine)

- **T0.1 — Shared compiler/LSP query engine and `bayan query` CLI (`R4`)**
  - **Targets:** `src/query/` (or shared frontend index module), `src/driver/query.byn`, `src/driver/mcp.byn`, `tools/mcp/`, `tests/tooling/mcp/`, `docs/tooling.md`.
  - **Done when:** `bayan-mcp` and `bayan query` (`sig`, `members [--include-derived]`, `effects`, `state-graph`, `callers`, `callees`) call the same query engine; `--json` and `--budget <tokens>` never truncate mid-JSON and emit `"truncated": true, "remaining": N` when capped; exit codes `0`/`1`/`2` and RSS bounds pass on `wp1`.
- **T0.2 — Deterministic positional wrong-label replacement fix-its (`R2`)**
  - **Targets:** `src/semantics/calls.byn`, `tests/cases/diag/` (wrong-particle JSON fix-it golden).
  - **Done when:** Passing a wrong label in an unambiguous positional slot emits `mismatch` (`kind: "label"`, `expected`, `actual`) and a machine-applicable `fixes` replacement span; applying the fix compiles cleanly; emitted C is unchanged.
- **T0.3 — `bayan test --mutate --json` structured output (`R1`)**
  - **Targets:** `src/driver/mutate.byn`, `src/driver/test.byn`, `tests/cases/run/` (or mutation CLI test), `docs/bayan-spec.md` §20 / §21.2.
  - **Done when:** `bayan test --mutate --json` outputs schema-aligned JSON (`summary`, `surviving`, `warnings`) matching Spec 037 R7; default text output without `--json` is unchanged; non-zero exit code on threshold miss is preserved.
- **T0.4 — Typestate reachability and dead-sink warnings (`R3`)**
  - **Targets:** `scripts/agents/alloc-id.sh` (allocate two warning codes), `docs/diagnostics/`, `src/semantics/states.byn` (or flow pass), `tests/cases/diag/`.
  - **Done when:** Unreachable states and dead-sink states emit their allocated suppressible warnings on sealed/private structs; `@allow(BYN####) because "…"` silences them; valid builds keep exit `0` and byte-identical C.

## Phase 1 — `0.6.0` Gate 1 (`bayan-eval`, `bayan-extract`, File Taint, and `kit.llm` 4A)

- **T1.1 — Extend `tools/llm-eval.byn` with multi-turn oracle mode, buckets, and `surface` seam (`R6`)**
  - **Targets:** `tools/llm-eval.byn`, `evals/llm/tasks/` (50–100 new `dev` tasks across `greenfield`, `hole`, `repair`, `mutate`, `migrate`, seeded from `starter/eval-tasks-seed.py`), private `heldout` repo expansion.
  - **Done when:** `tools/llm-eval.byn` supports `--mode plain|oracle`, `--max-turns`, `--surface code|prose` (`prose` returning clean not-yet-active message pre-1.0), `errorHistogram`, and anti-hack guardrails; every new task's reference passes `recheck` on `wp1` with Spec 025 decontamination intact.
- **T1.2 — Implement `bayan-extract` deterministic AST harvester (`R7`)**
  - **Targets:** `tools/eval/bayan-extract.byn`, `tests/tooling/`.
  - **Done when:** `--mode holes`, `--mode repairs`, and `--mode mutants` emit deduplicated JSONL over `lib/std`; `evals/llm/` and `--heldout-dir` are strictly excluded; `--max-compiler-share 0.20` is enforced; every emitted repair pair reproduces its recorded `BYN####` code.
- **T1.3 — Run Gate 1 baseline scorecards and evaluate R5 triggers (`R5`, `R15`)**
  - **Targets:** `tmp/llm-eval/` run logs (on `wp1`), checked-in summary scorecard in `evals/llm/baselines/`.
  - **Done when:** `plain` vs `oracle` scorecards exist for at least one frontier model and one unadapted small local model; `errorHistogram` decides whether `hole.fits` or multi-hop effect `related` spans (`R5`) are warranted; any warranted R5 enhancement ships with golden `diag/` tests.
- **T1.4 — Close file path-origin taint with `Io.openUntrusted` (`R8`)**
  - **Targets:** `src/semantics/builtins.byn`, `lib/std/` (or runtime I/O), `tests/cases/diag/`, `tests/cases/run/`, `docs/bayan-spec.md` §15.1.
  - **Done when:** `Io.openUntrusted(Untrusted<Path>)` returns `Untrusted<File>` whose reads yield `Untrusted<…>` values rejected at sinks (`BYN8103`), while existing trusted `Path` reads compile unchanged.
- **T1.5 — Incubate `kit.llm` Phase 4A pure-library package (`R9`, `R11`)**
  - **Targets:** Package location per `OD3` (seeded from `starter/kit-llm-api.byn`), `docs/bayan-library-tiers.md` row for `kit.llm`.
  - **Done when:** `LlmError`, `TokenBudget`, `LlmRequest`, `ILlmClient`, `infer<T>`, and `FakeLlm` build and pass deterministic offline tests under `Io.Simulated` and `scope(timeout:)`; prompt-injection into `instruction` fails at compile time (`BYN2300`/`BYN8103`); `Text` alignment (`R11`) updates once Spec 033 lands.

## Phase 2 — `0.6.0` Gate 2 (Canary Pilot & Synthetic Pipeline)

- **T2.1 — Build 5-stage compiler-verified synthetic data pipeline (`R16`)**
  - **Targets:** `tools/eval/` pipeline scripts (running verification workers on `wp1` under `MemoryMax=12G`), decontamination checker against Spec 025 R24 markers.
  - **Done when:** ~2,000 verified, deduplicated, decontaminated training pairs (single-turn + multi-turn diagnostic trajectories) pass `bayan format --check`, `bayan check`, and `bayan test` with `≤ 20%` compiler-source share.
- **T2.2 — Run Gate 2 small-model canary pilot (`R16`)**
  - **Targets:** Training run using `starter/mlx-lora-config.yaml` (if `OD5` approves M1) or `starter/train-unsloth-grpo.py` (cloud GPU); baseline model family verified at execution time (default recommendation `Qwen3.5-0.8B`).
  - **Done when:** Canary checkpoint is evaluated on `bayan-eval` (`plain` vs `oracle`), self-healing lift over the unadapted base model is recorded in a decision note, and pilot weights are discarded.

## Phase 3 — `0.8` / `1.0-RC` Gate 3 (`bayan-coder-2b` v1 & `bayan assist` Sidecar)

- **T3.1 — Verify Gate 3 readiness bar and generate full v1 corpus (`R17`)**
  - **Targets:** Corpus manifest, decontamination audit report, frontier baseline scorecard.
  - **Done when:** All five `R17` prerequisites hold (`lib/std` idioms landed, 2–3 non-compiler apps with `≤ 20–25%` compiler seed share, frontier `testPass3 ≥ 75–80%`, `heldout` `recheck` green with zero overlap).
- **T3.2 — Train, quantize, and benchmark `bayan-coder-2b` v1 (`R17`)**
  - **Targets:** Cloud GPU training run (`CPT → SFT → GRPO` from `starter/train-unsloth-grpo.py`), `Q4_K_M` / `Q8_0` GGUF + SHA-256 manifest, `heldout` scorecard with full hardware/quantization metadata (Spec 025 R32).
  - **Done when:** Quantized v1 model clears the `heldout` accuracy bar over the unadapted base model with zero contamination and reproducible inference latency benchmarks.
- **T3.3 — Implement `bayan assist` opt-in sidecar (`R12`, `R13`, `R14`)**
  - **Targets:** `tools/assist/` (or sidecar binary), `$BAYAN_CACHE/models/` installer with SHA-256 verification, `llama.cpp` / MLX client, compiler verification wrapper (`fill`, `fix`, `test`, `migrate`), `docs/tooling.md`.
  - **Done when:** `bayan assist install`, `fill`, `fix`, `test`, and `migrate` work offline against local weights, every verified suggestion passes `bayan format --check` + `bayan check` + `bayan test`, and core `bayan build` remains byte-identical with zero LLM dependency (I1, I2, I3).
- **T3.4 — Optional `bayan-lsp` code-action integration (`R13`)**
  - **Targets:** `editors/language-server/`.
  - **Done when:** Editors can invoke `bayan assist fill` / `fix` as explicit opt-in code actions when a local sidecar model is installed, with zero impact when absent.

## Phase 4 — Post-`comptime` (`kit.llm` Phase 4B)

- **T4.1 — Implement `ISchema<TSelf>` and `@derive(Schema)` (`R10`)**
  - **Targets:** `lib/std/` or `kit.llm` derivation module, `tests/cases/diag/`, `tests/cases/run/`.
  - **Done when:** `@derive(Schema)` lowers `struct`, `union`, `T?`, and `T.rules` (`length`, `range`, `kind`) into `.rodata` JSON Schema, rejects `Secret<T>` with `BYN8203` unless `@json(expose) because "…"` is set, and rejects `Uptime`.
- **T4.2 — Ship zero-boilerplate `kit.llm` `infer<T>` overload (`R10`, `R11`)**
  - **Targets:** `kit.llm` package tests and docs.
  - **Done when:** `infer<T>` for `T : ISchema<T>, IJsonDecode<T>` drops manual `schemaJson` and `parse` arguments while preserving `TokenBudget`, `LlmError`, `Untrusted<T>`, and leak-free `Text` ownership.

## Phase 5 — Post-1.0 Refresh, Prose Bridge, and Optional Micro-FIM

- **T5.1 — Activate `surface: "prose"` in `bayan-eval` and `--mode prose` in `bayan-extract` (`R6`, `R7`)**
  - **Targets:** `tools/llm-eval.byn`, `tools/eval/bayan-extract.byn`.
  - **Done when:** `bayan format --prose` / `--from-prose` round-trip harvesting and prose-surface scoring run cleanly and log prose-grammar gaps.
- **T5.2 — Train `bayan-coder-2b` v2 refresh (`R17`)**
  - **Targets:** Post-1.0 corpus + model release manifest.
  - **Done when:** v2 reflects frozen 1.0 grammar, `lib/std`, and prose pairs with updated `heldout` scorecard.
- **T5.3 — Optional sovereign `180M–350M` FIM micro-model (`R18`, gated on `OD6`)**
  - **Targets:** FIM corpus slice, micro-model checkpoint, `bayan-lsp` inline completion hook.
  - **Done when:** Local FIM completion achieves `< 50 ms` p95 latency on developer laptops and passes `bayan-eval` FIM slice benchmarks.
