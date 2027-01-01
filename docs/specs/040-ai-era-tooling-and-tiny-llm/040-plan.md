# 040 — Plan: AI-Era Tooling, `kit.llm`, and Tiny-LLM Sidecar

Status: draft
Release: unscheduled (target 0.6.0)
Sources: `docs/specs/040-ai-era-tooling-and-tiny-llm/040-spec.md`; `docs/specs/025-llm-eval-set/025-spec.md`; `docs/specs/033-owned-text/033-spec.md`; `docs/specs/037-fast-mutation-engine/037-spec.md`; `docs/specs/038-diagnostic-codes/038-spec.md`; `docs/handoffs/2026-12-29-1215-mcp-code-graph-0510.md`
Created: 2026-12-29

## Phased Rollout

Work lands in six sequential phases. Each phase is independently useful and never blocks core compiler or `0.5.x` release work.

### Phase 0 — `0.5.10` Runway (Compiler Oracle & Shared Query Engine)

1. **Shared compiler/LSP query engine (`R4`):** Extract a shared read-only workspace query module consumed by both `tools/mcp/` (`bayan-mcp`, shipping in `0.5.10` per handoff `2026-12-29-1215-mcp-code-graph-0510.md`) and a new `bayan query` CLI subcommand (`sig`, `members`, `effects`, `state-graph`, `callers`, `callees`, `--json`, `--budget`). One engine, zero duplicate symbol tables.
2. **Deterministic wrong-label fix-its (`R2`):** Extend `src/semantics/calls.byn` so unambiguous positional label/particle mismatches emit `mismatch` (`kind: "label"`) plus a machine-applicable `fixes` replacement span alongside existing `BYN5104` omission fix-its.
3. **`bayan test --mutate --json` (`R1`):** Add JSON emission to `src/driver/mutate.byn` aligned with Spec 037 R7 so surviving mutants, counts, timings, and warnings serialize cleanly for CI and agents.
4. **Typestate reachability and dead-sink warnings (`R3`):** Allocate two warning codes via `scripts/agents/alloc-id.sh diag --group 790` (or `700`/`701` per group availability) and implement the non-blocking intra-module graph pass in `src/semantics/`.

### Phase 1 — `0.6.0` Gate 1 (`bayan-eval`, `bayan-extract`, File Taint, and `kit.llm` 4A)

1. **`bayan-eval` extension (`R6`):** Extend `tools/llm-eval.byn` (Spec 025) with multi-turn `maxTurns`, `plain` vs `oracle` comparison mode, `hole`/`repair`/`mutate`/`migrate` buckets, `errorHistogram`, guardrail assertions, and the `surface: "code" | "prose"` seam. Author 50–100 verified agent-ergonomics tasks (strictly disjoint from `tests/` and training corpora).
2. **`bayan-extract` (`R7`):** Implement `tools/eval/bayan-extract.byn` (Bayān program per `AGENTS.md`) supporting `--mode holes`, `--mode repairs`, and `--mode mutants` with strict `evals/llm/` exclusion and `--max-compiler-share 0.20`.
3. **Baseline evaluation & conditional R5 check (`R5`, `R15`):** Run `plain` vs `oracle` baselines on `wp1` (or cloud endpoint via `llm-eval`) across at least one frontier model and one unadapted small local model. Inspect `errorHistogram`: implement `hole.fits` or multi-hop effect `related` chains only if the histogram proves they are top bottlenecks.
4. **Remaining I/O taint closure (`R8`):** Add `Io.openUntrusted(Untrusted<Path>)` returning `Untrusted<File>` (keeping trusted `Path` reads boilerplate-free).
5. **`kit.llm` Phase 4A (`R9`, `R11`):** Stand up `kit.llm` as an isolated path-dependency package from `starter/kit-llm-api.byn` (`LlmError`, `TokenBudget`, `LlmRequest`, `ILlmClient`, `infer<T>`, `FakeLlm`). Align string-owning fields with Spec 033 (`Text`) as `0.6.0` lands.

### Phase 2 — `0.6.0` Gate 2 (Canary Pilot & 5-Stage Synthetic Data Pipeline)

Triggered only after Gate 1 (`R15`) passes and `OD5` (M1 vs remote GPU) is decided.

1. **5-stage verified synthetic data pipeline (~2,000 canary pairs, scaling to 15k–30k for Gate 3):**
   - **Stage 1 (Seed harvesting):** Run `bayan-extract` over `lib/std`, curated apps (`lawh`, `midad`, sample CLI/service apps), and spec examples (excluding `evals/llm/`, `heldout`, and capping compiler code at `≤ 20%`).
   - **Stage 2 (Task synthesis):** Prompt a frontier teacher model with Bayān specs, `bayan query` signatures, and domain briefs to generate diverse greenfield, hole-fill, repair, and test-synthesis prompts.
   - **Stage 3 (Compiler-verified rejection sampling):** Every generated solution must pass `bayan format --check`, `bayan check --diagnostics json`, and `bayan test` (plus `bayan test --mutate --json` for test-synthesis samples) inside sandboxed workers on `wp1`. Reject any sample with unrequested `unsafe`, `trustUnchecked()`, or `@allow`.
   - **Stage 4 (Multi-turn trajectory capture):** Record authentic failed-attempt → `--diagnostics json` → repaired-code trajectories so the model learns compiler-guided self-healing rather than single-shot memorization.
   - **Stage 5 (Deduplication & decontamination):** Near-duplicate filter (MinHash/SimHash) and strict n-gram/marker decontamination sweep against `evals/llm/tasks/` and the private `heldout` marker (Spec 025 R24).
2. **Canary fine-tune (`R16`):** Train a small baseline checkpoint (`Qwen3.5-0.8B`, bf16 LoRA `r=64`, verify model availability at execution time) using either `starter/mlx-lora-config.yaml` (if owner approves M1) or `starter/train-unsloth-grpo.py` (cloud GPU). Score on `bayan-eval` (`plain` vs `oracle`), verify self-healing lift, and discard pilot weights.

### Phase 3 — `0.8` / `1.0-RC` Gate 3 (`bayan-coder-2b` v1 & `bayan assist` Sidecar)

Triggered only when all five Gate 3 criteria (`R17`) are satisfied.

1. **Three-stage training recipe (`CPT → SFT → GRPO`):**
   - **Stage A (Continued Pretraining, CPT):** 1–2 epochs, LR `5e-5`, packed verified `.byn` files + FIM spans + concise spec/grammar sections (`mask_prompt: false`).
   - **Stage B (Supervised Fine-Tuning, SFT):** 2–3 epochs, LR `5e-5..1e-4`, `mask_prompt: true`, `enable_thinking: false` for low-latency IDE/CLI turns; mix of greenfield (30%), typed-hole fill (30%), diagnostic repair (25%), and mutation-killing tests (15%).
   - **Stage C (GRPO with Bayān compiler reward):** Online RL over verified prompts with compiler-in-the-loop reward (`starter/train-unsloth-grpo.py`).
2. **Quantization and packaging (`R12`):** Export merged bf16 weights plus `Q4_K_M` and `Q8_0` GGUF builds with SHA-256 manifests.
3. **`bayan assist` sidecar (`R12`, `R13`, `R14`):** Implement `bayan assist install` (`$BAYAN_CACHE/models/`), `fill`, `fix`, `test`, and `migrate`, backed by local `llama.cpp` / MLX serving, optional grammar-constrained decoding, and mandatory `bayan format --check` + `bayan check` + `bayan test` verification. Wire optional code actions into `bayan-lsp`.

### Phase 4 — Post-`comptime` (`kit.llm` Phase 4B)

Blocked on `SPEC §12` (`comptime`), `§5.3` (`@derive`), and `§3.15` (`static abstract`).

1. Implement `ISchema<TSelf>` and `@derive(Schema)` mapping `typeof(T).fields` and `T.rules` (`SPEC §7.9`) to `.rodata` JSON Schema, enforcing `BYN8203` on `Secret<T>` and rejecting `Uptime`.
2. Ship the zero-boilerplate `kit.llm` `infer<T>` overload (`T : ISchema<T>, IJsonDecode<T>`).

### Phase 5 — Post-1.0 Refresh, Prose Bridge, and Optional Micro-FIM

1. Activate `surface: "prose"` in `bayan-eval` and `--mode prose` in `bayan-extract` once `bayan format --prose` / `--from-prose` lands (`SPEC §22`).
2. Refresh `bayan-coder-2b` v2 on post-1.0 syntax and `lib/std` idioms.
3. If `OD6` approves Path 2 (`R18`), train a `180M–350M` sovereign FIM model for sub-50 ms `bayan-lsp` ghost-text completion.

## Cost, Hardware, and Reward Reference

> All model names and cloud GPU rates below are late-2026 baseline estimates from the planning sessions. Re-verify current open-weight releases and provider pricing before executing Phase 2 or Phase 3.

### Hardware & Estimated Compute Budget

| Stage | Target Model (Baseline) | Hardware Option | Est. Wall Time | Est. Cloud Cost |
|---|---|---|---|---|
| Gate 1 baselines | Frontier API + base local 0.8B/2B | `wp1` + API | 1–2 hrs | $5–$15 API |
| Gate 2 canary (2k pairs) | `Qwen3.5-0.8B` (bf16 LoRA `r=64`) | M1 64 GB (`mlx-lm`) or 1× L40S/A100 (Modal/RunPod/Vast.ai) | 15–45 min | $0 (M1) / $5–$15 |
| Gate 3 synthetic data (15k–30k) | Frontier teacher + `wp1` compiler verification | `wp1` (12G cap) + Batch API | 1–2 days | $40–$120 API |
| Gate 3 v1 CPT + SFT | `Qwen3.5-2B` (bf16 LoRA/full) | 1× A100 80 GB or H100 | 3–6 hrs | $15–$40 |
| Gate 3 v1 GRPO | `Qwen3.5-2B` + sandboxed `bayan` workers | 1× H100 + CPU verifier pool | 6–12 hrs | $30–$90 |
| Path 2 micro-FIM (optional) | `180M–350M` sovereign FIM | 1× H100 / 2× A100 | 1–2 days | $80–$200 |

### GRPO Compiler-in-the-Loop Reward Weights

| Signal | Weight | Condition |
|---|---|---|
| Syntax & format clean | `+0.20` | `bayan format --check` exits `0` |
| Type, effect, & borrow clean | `+0.40` | `bayan check --diagnostics json` exits `0` with `0` errors |
| Hidden tests pass | `+1.00` | `bayan test` exits `0` (or target mutant killed for `mutate` tasks) |
| Diagnostic-count shaping | `0.00..+0.15` | Scaled reduction in `BYN####` error count vs initial broken starter (repair tasks only) |
| Lint-clean bonus | `+0.10` | Zero warnings/notes on `solution.byn` |
| Anti-hack penalty (hard fail) | `-1.00` | Unrequested `unsafe`, `trustUnchecked()`, `@allow`, or empty `test` body (caps total reward ≤ `0`) |

## Decontamination and Curriculum Rules

1. **Hard path fence:** `bayan-extract` hardcodes exclusions for `evals/llm/**`, any configured `--heldout-dir`, and Spec 025's unique heldout marker string (Spec 025 R24).
2. **Compiler-code cap:** Compiler internals (`src/`) never exceed `20%` of extracted seed tokens (`--max-compiler-share 0.20`) so pre-1.0 self-hosting idioms never bias user-facing Bayān generation.
3. **Zero synthetic contamination of `heldout`:** `heldout` prompts never leave private storage except to approved no-training endpoints (Spec 025 Open Questions); `dev` tasks are never added to training JSONL (Spec 025 R20).
4. **Curriculum ordering:** Train canonical `0.6+` idioms first (`select`, `Text`, `?.`, own-name labels, `Untrusted<T>` I/O); discard any extracted file that fails `bayan check` on the target compiler commit.

## Audited Starter Files (`starter/`)

Reusable reference seeds adapted from the Neon sessions live under `docs/specs/040-ai-era-tooling-and-tiny-llm/starter/`. Per `AGENTS.md`, production long-term tooling under `tools/eval/` and `tools/llm-eval.byn` is written in Bayān, and `kit.llm` incubates in its own package; `starter/` holds audited seeds until implementation starts:

| File | Role | Key Tweaks Applied |
|---|---|---|
| `starter/prompt-context.md` | Compact LLM prompt reference | Updated from `0.5.8` to `0.5.9`/`0.5.10` (`BYN2365`, `BYN2801`, `BYN5104`, own-name labels, `Untrusted` `stdin`, Spec 033 note); added record header for `scripts/docs/check.sh`. |
| `starter/kit-llm-api.byn` | Phase 4A `kit.llm` API skeleton | Validated against `docs/bayan-spec.md`; omitted redundant `in` modifiers; added `with` particle on `complete`, complete `FakeLlm` stub, and commented Phase 4B `ISchema<TSelf>` preview. |
| `starter/mlx-lora-config.yaml` | Apple Silicon `mlx-lm` LoRA config | Defaulted to Gate 2 canary (`Qwen/Qwen3.5-0.8B`) with Gate 3 `2B` comment and `mb1` approval note. |
| `starter/train-unsloth-grpo.py` | Unsloth/TRL CPT→SFT→GRPO seed | Added CLI stage selection (`cpt`/`sft`/`grpo`), `--vision-backbone` switch, Bayān compiler GRPO reward function with anti-hack checks, and `BAYAN_MAX_MEMORY=512M` cap; verified with `py_compile`. |
| `starter/eval-runner.py` | Bootstrap Python eval runner seed | Fixed missing `Any` import and unused `shutil`, stripped markdown fences (last-block rule), added `surface` seam, header-stripping on `prompt-context.md`, guardrail checks, `BAYAN_MAX_MEMORY=512M`, and JSON+TSV output; verified with `py_compile`. |
| `starter/eval-tasks-seed.py` | 25-task `A01–D02` seed generator | Reconciled all `0.5.8` diagnostic codes to Spec 038 `0.5.9` codes (`BYN2365`, `BYN3323`, `BYN2300`, `BYN3203`, `BYN5104`, `BYN2801`, `BYN1801`, `BYN6003`); expanded full 25-task catalog (`A01–A10`, `B01–B07`, `C01–C06`, `D01–D02`); verified with `py_compile`. |

## Risks and Mitigations

| Risk | Mitigation |
|---|---|
| Duplicate analysis engines between `bayan query` and `bayan-mcp` | Build one shared compiler/LSP query engine in Phase 0 (`R4`) before adding subcommands. |
| Training on pre-1.0 compiler workarounds degrades user idioms | Hard `--max-compiler-share 0.20` cap in `bayan-extract` and Gate 3 requirement of 2–3 non-compiler apps (`R7`, `R17`). |
| Eval contamination inflates model scores | Automated path + marker decontamination sweep (`R7`, Spec 025 R24) and immutable private `heldout` split. |
| Heavy local eval or training freezes `mb1` | Enforce `AGENTS.md` `mb1` rule: single small probes capped at `BAYAN_MAX_MEMORY=512M`; sweeps on `wp1` (`MemoryMax=4G`/`12G`), approved M1 runs, or cloud GPUs (I5). |
| Spec 033 (`Text`) breaks Phase 4A `kit.llm` signatures | Incubate `kit.llm` as an external path dependency and schedule the `Text` signature pass explicitly in `R11`. |
| Model churn invalidates hardcoded weights/pricing | Treat `Qwen3.5-0.8B/2B` and GPU rates as baseline recommendations re-verified at Gate 2 and Gate 3 entry. |

## Requirement Coverage Matrix

| Requirement | Plan Phase | Task IDs | Verification |
|---|---|---|---|
| R1 (`--mutate --json`) | Phase 0 | T0.3 | `diag/` & `run/` golden JSON schema tests |
| R2 (label replacement fix-its) | Phase 0 | T0.2 | `diag/` JSON fix-it golden + `bayan fix` check |
| R3 (typestate reachability/sink) | Phase 0 | T0.4 | `diag/` warning + `@allow` + byte-identical C check |
| R4 (shared `bayan query` / MCP) | Phase 0 | T0.1 | CLI + `tests/tooling/mcp/` transcript & `--budget` tests |
| R5 (`hole.fits` / effect chain, gated) | Phase 1 | T1.3 | Triggered only by Gate 1 `errorHistogram` evidence |
| R6 (`bayan-eval` over Spec 025) | Phase 1 | T1.1 | `tools/llm-eval.byn recheck` on `wp1` |
| R7 (`bayan-extract`) | Phase 1 | T1.2 | Decontamination + share-cap + round-trip unit tests |
| R8 (`Io.openUntrusted`) | Phase 1 | T1.4 | `diag/` `BYN8103` + `run/` trusted-path parity tests |
| R9 (`kit.llm` Phase 4A) | Phase 1 | T1.5 | Offline `FakeLlm` + `Io.Simulated` + `scope(timeout:)` tests |
| R10 (`@derive(Schema)` 4B) | Phase 4 | T4.1, T4.2 | Post-`comptime` golden schema + `BYN8203` tests |
| R11 (Spec 033 `Text` sync) | Phase 1 / 4 | T1.5, T4.2 | Leak-check `run/` test under `General` |
| R12–R14 (`bayan assist` sidecar) | Phase 3 | T3.3, T3.4 | End-to-end verified `fill`/`fix`/`test`/`migrate` + byte-identical `bayan build` |
| R15 (Gate 1 baseline) | Phase 1 | T1.3 | Checked-in baseline scorecard JSON |
| R16 (Gate 2 canary) | Phase 2 | T2.1, T2.2 | Canary scorecard vs base model (`plain` vs `oracle`) |
| R17 (Gate 3 `bayan-coder-2b` v1) | Phase 3 | T3.1, T3.2 | Verified `heldout` scorecard meeting all 5 Gate 3 bars |
| R18 (optional micro-FIM) | Phase 5 | T5.3 | Latency (`< 50 ms`) + FIM accuracy benchmark |
