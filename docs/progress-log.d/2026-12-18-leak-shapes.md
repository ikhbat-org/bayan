## 2026-12-18 — leak shapes (lead-ng37)

- Corpus `tests/cases/run/leak-shape-*` (9 cases) and gate `sanitize.sh --leak-shapes` (gaps in `scripts/hardening/leak-shape-gaps.tsv`), run by `land-branch.sh` (run.sh step `leakshapes`) and `memory-gate.sh`.
- `lowerdrop.byn`: default-drop of call operands using `semantics.callMayKeep`/`callMayStore` (region return and store summaries); builtin function and member arguments; `.ownedValue` receivers; interpolations; `try`/`catch` values; while conditions and read-only switch subjects; `.bytes` iterables.
- Baseline 0.5.7: 2.3 GB leaked over the corpus; after: only the Q1399/Q1400 gap cases.
