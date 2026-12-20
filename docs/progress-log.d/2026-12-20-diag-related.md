## 2026-12-20: related and mismatch in --diagnostics json (LLM-oracle B3)

Extended `Related` and `Diag` with `role`, `step`, `file`, `jsonOnly`, and structured `mismatch` fields, and exposed them in `t26DiagnosticJson` (omitted when empty, `related` capped at 16) while keeping text rendering byte-identical. Wired initial emitters for BYN2202 (`type` mismatch and narrowing `ends`), BYN3004 (`origin`/`use`), and BYN6002 (`effects` mismatch and `declaration`).
