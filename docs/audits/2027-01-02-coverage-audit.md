# Bayān Code Coverage Audit & Roadmap to 100% (2027-01-02)

Status: Baseline measured on `dev` (`e08712c5da`, 49,594 counter files, 855 MB)
Release: 0.6.0
Sources: `tmp/quality/2027-01-02-bayan-quality.json`, `tests/quality-baseline.json`, `scripts/quality/coverage.sh`

## Executive summary

Full corpus coverage of the self-hosted Bayān compiler (`src/`) was measured on `wp1` (Linux Debian WSL, `MemoryMax=12G`) by running all 43,698 golden cases (`coverage.sh --corpus-run`) and aggregating 49,594 counter files (`coverage.sh --corpus`).

| Scope | Files | Line coverage | Uncovered lines | Branch coverage | Uncovered branches | Function/method coverage |
|---|---:|---:|---:|---:|---:|---|
| **Production `src/`** | 158 | **87.54%** (`58,550 / 66,881`) | 8,331 | **80.19%** (`44,369 / 55,330`) | 10,961 | Not emitted yet (Phase 0 / `0.6.3`) |
| **All `src/` (incl. `*.test.byn`)** | 267 | **86.94%** (`61,632 / 70,893`) | 9,261 | **79.40%** (`45,320 / 57,076`) | 11,756 | Not emitted yet (Phase 0 / `0.6.3`) |

Key findings:
1. **Core compiler is already 94.7%–96.7% line-covered:** `src/lexer` (96.73%), `src/parser` (96.31%), `src/sabk` (95.41%), `src/emitter` (95.06%), and `src/semantics` (94.72%).
2. **`src/driver` is the dominant gap:** at 66.47% lines and 60.43% branches, `src/driver` accounts for **70.9% of all uncovered production lines** (`5,904 / 8,331`) and **48.5% of all uncovered production branches** (`5,311 / 10,961`).
3. **51 of 158 production `src/` files are untracked** in `tests/quality-baseline.json` (107 tracked, 51 untracked).
4. **Native function/method coverage is missing:** `bayan test --coverage` emits line and branch counters only (`src/emitter/coverage.byn`, `src/driver/quality.byn`).
5. **Two stale `coverage-exempt` markers** were caught during aggregation (`src/driver/build.byn:761` citing `Q1114` and `src/driver/test.byn:1827` citing `Q1286` without `test.byn` listed in `Q1286`), fixed on `fix/coverage-exempt-markers` (`3b0138e`).

## Per-subsystem breakdown (production `src/`)

| Subsystem | Files | Lines covered / total | Line % | Uncovered lines | Branches covered / total | Branch % | Uncovered branches |
|---|---:|---:|---:|---:|---:|---:|---:|
| `src/lexer` | 6 | `1,005 / 1,039` | 96.73% | 34 | `1,075 / 1,138` | 94.46% | 63 |
| `src/parser` | 19 | `6,557 / 6,808` | 96.31% | 251 | `5,197 / 5,892` | 88.20% | 695 |
| `src/sabk` | 8 | `935 / 980` | 95.41% | 45 | `440 / 490` | 89.80% | 50 |
| `src/emitter` | 36 | `10,810 / 11,372` | 95.06% | 562 | `7,060 / 8,176` | 86.35% | 1,116 |
| `src/semantics` | 51 | `27,541 / 29,076` | 94.72% | 1,535 | `22,486 / 26,212` | 85.79% | 3,726 |
| `src/driver` | 38 | `11,702 / 17,606` | 66.47% | 5,904 | `8,111 / 13,422` | 60.43% | 5,311 |
| **Total** | **158** | **`58,550 / 66,881`** | **87.54%** | **8,331** | **`44,369 / 55,330`** | **80.19%** | **10,961** |

## Lowest-covered production files (≥20 lines)

| File | Lines | Line % | Missed lines | Branches | Branch % |
|---|---:|---:|---:|---:|---:|
| `src/driver/oldcodes.byn` | `0 / 480` | 0.00% | 480 | `0 / 0` | n/a |
| `src/driver/diagdocs.byn` | `2 / 486` | 0.41% | 484 | `0 / 0` | n/a |
| `src/driver/features.byn` | `13 / 207` | 6.28% | 194 | `0 / 36` | 0.00% |
| `src/driver/mcp.byn` | `9 / 75` | 12.00% | 66 | `7 / 32` | 21.88% |
| `src/driver/bundle.byn` | `22 / 150` | 14.67% | 128 | `8 / 74` | 10.81% |
| `src/driver/deps.byn` | `55 / 295` | 18.64% | 240 | `20 / 198` | 10.10% |
| `src/driver/scaffold.byn` | `36 / 157` | 22.93% | 121 | `30 / 126` | 23.81% |
| `src/driver/timings.byn` | `13 / 54` | 24.07% | 41 | `6 / 42` | 14.29% |
| `src/semantics/doctest.byn` | `63 / 203` | 31.03% | 140 | `35 / 138` | 25.36% |
| `src/driver/audit.byn` | `36 / 93` | 38.71% | 57 | `33 / 80` | 41.25% |
| `src/driver/commands.byn` | `47 / 119` | 39.50% | 72 | `20 / 70` | 28.57% |
| `src/driver/dist.byn` | `166 / 388` | 42.78% | 222 | `64 / 220` | 29.09% |
| `src/driver/main.byn` | `113 / 259` | 43.63% | 146 | `78 / 198` | 39.39% |
| `src/driver/doctor.byn` | `56 / 115` | 48.70% | 59 | `17 / 38` | 44.74% |
| `src/driver/build.byn` | `315 / 615` | 51.22% | 300 | `237 / 564` | 42.02% |
| `src/lexer/main.byn` | `35 / 63` | 55.56% | 28 | `31 / 72` | 43.06% |
| `src/emitter/cprint/split.byn` | `109 / 173` | 63.01% | 64 | `26 / 58` | 44.83% |
| `src/driver/query.byn` | `1,163 / 1,832` | 63.48% | 669 | `625 / 1,490` | 41.95% |
| `src/driver/lsp.byn` | `181 / 280` | 64.64% | 99 | `99 / 220` | 45.00% |
| `src/driver/cache.byn` | `911 / 1,387` | 65.68% | 476 | `553 / 858` | 64.45% |

## Largest contributors by missed lines (top 15)

| File | Missed lines | Line % | Missed branches | Branch % |
|---|---:|---:|---:|---:|
| `src/driver/query.byn` | 669 | 63.48% | 865 | 41.95% |
| `src/driver/diagdocs.byn` | 484 | 0.41% | 0 | n/a |
| `src/driver/oldcodes.byn` | 480 | 0.00% | 0 | n/a |
| `src/driver/cache.byn` | 476 | 65.68% | 305 | 64.45% |
| `src/driver/golden.byn` | 422 | 79.86% | 454 | 69.28% |
| `src/driver/goldenprograms.byn` | 374 | 70.74% | 504 | 59.81% |
| `src/driver/build.byn` | 300 | 51.22% | 327 | 42.02% |
| `src/semantics/region2.byn` | 244 | 94.00% | 863 | 84.02% |
| `src/driver/deps.byn` | 240 | 18.64% | 178 | 10.10% |
| `src/driver/goldenexport.byn` | 238 | 80.98% | 330 | 71.50% |
| `src/driver/mutate.byn` | 238 | 71.05% | 198 | 57.51% |
| `src/driver/test.byn` | 235 | 76.92% | 233 | 69.90% |
| `src/driver/dist.byn` | 222 | 42.78% | 156 | 29.09% |
| `src/driver/features.byn` | 194 | 6.28% | 36 | 0.00% |
| `src/driver/layout.byn` | 157 | 87.81% | 650 | 68.87% |

## Phased roadmap to 100% coverage (`0.6.3` → `0.12.4`)

Rule 7 of [docs/bayan-roadmap.md](../bayan-roadmap.md): line, branch, and function/method coverage never drop; every release raises at least one of them until the 100% gate in `0.12.4` (with audited `// coverage-exempt:` markers for truly unreachable lines such as defensive panics or non-host OS branches).

1. **Phase 0 — Infrastructure & ratchet (`0.6.3`):**
   - Emit native function/method entry counters in `src/emitter/coverage.byn`, report `functions` alongside `lines` and `branches` in `src/driver/quality.byn` (JSON + text), and merge/ratchet `functions` in `scripts/quality/coverage.sh`.
   - Baseline all 158 production `src/` files in `tests/quality-baseline.json` (eliminating the 51 untracked files).
   - Move the landing coverage ratchet check into CI so no PR can drop line, branch, or function coverage.
2. **Phase 1 — Quick wins in `src/lexer`, `src/sabk`, `src/parser` (`0.6.x`–`0.7.x`):**
   - Close `src/lexer` (34 lines, 63 branches) and `src/sabk` (45 lines, 50 branches) to 100% (with valid exemptions) first to prove the full-subsystem 100% workflow.
   - Close `src/parser` (251 lines, 695 branches), starting with `parser/comptime.byn` and `parser/contracts.byn`.
3. **Phase 2 — `src/driver` data tables & CLI commands (`0.7.x`–`0.8.x`):**
   - `diagdocs.byn` (484 missed) and `oldcodes.byn` (480 missed): add unit tests exercising every diagnostic doc lookup and old-code mapping (+964 lines in one pass).
   - `features.byn`, `mcp.byn`, `bundle.byn`, `deps.byn`, `scaffold.byn`, `timings.byn`, `audit.byn`, `commands.byn`, `doctor.byn`: add targeted CLI/unit tests per command module.
4. **Phase 3 — `src/driver` core (`query`, `cache`, `build`, `dist`, `test`, `mutate`, `golden*`) (`0.8.x`–`0.10.x`):**
   - Cover remaining error/edge branches in `query.byn`, `cache.byn`, `build.byn`, `dist.byn`, `test.byn`, `mutate.byn`, and golden harness files.
5. **Phase 4 — `src/emitter` and `src/semantics` tail (`0.10.x`–`0.12.x`):**
   - Close `src/emitter` (562 lines, 1,116 branches; focus on `cprint/program.byn`, `cprint/split.byn`) and `src/semantics` (1,535 lines, 3,726 branches; focus on `doctest.byn`, `region2.byn` branch matrix).
   - Bring `lib/` (`std` + `kit`) under the same line, branch, and function coverage ratchet as each module lands (`0.9.8` for `std`, `0.11.6` for `kit`).
6. **Phase 5 — 100% release gate (`0.12.4`):**
   - Enforce 100% line, branch, and function/method coverage across `src/` and `lib/` (except lines with audited `// coverage-exempt:` reasons) alongside mutation score gates in CI.
