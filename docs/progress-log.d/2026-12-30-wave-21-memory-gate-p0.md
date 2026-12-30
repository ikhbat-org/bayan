# 2026-12-30: Wave 2.1 memory-gate audit P0 verification & docs closeout

Audited Wave 2.1 (`work/digest/2026-12-28-memory-gate-audit.md` P0) against `dev` (`2a59c870bc`). All four P0 code/CI items were already landed in `2c09265359` (`fix/wave2-memory-gate-p0`: `cdcdff3de1`, `3c4c3c2171`, `cd7207fc3c`, `b68d158149`) and freshly verified on Linux (`wp1`) at `2a59c870bc`:

- `src/driver/lsp.byn` + `src/driver/bounds.byn`: `bound: bayan lsp handles 500x64 KB didChange messages under 64 MB` passed at `8,080 KB` peak (504 replies, 502 clean, `0.98s`); `lsp:` unit tests `6 passed · 0.02s`.
- `tests/tooling/mcp/bound.sh`: `bayan-mcp` `2,848 → 2,912 KB` (+64 KB), `bayan mcp` relay shim `2,848 → 2,912 KB` (+64 KB), 100×1 MB blank lines `3,604 KB` (all under 8,192 KB bound / 1,024 KB growth).
- `scripts/hardening/sanitize.sh --leak-shapes`: `46 passed, 0 failed; leaking 0 keys, 0 bytes; over ratchet 0` (`rc=0`, `110s`).
- `scripts/hardening/sanitize.sh --tools`: `built 3/3, smoke 3/3; leaking 2 keys, 4184 bytes (unratcheted); findings 0` (`bayan-lsp` 0 B, `bayan-mcp` 89 B, `bayan` 4,095 B; `rc=0`).
- Local validation: `.github/workflows/ci.yml` YAML valid, `bash -n` clean on all scripts, `sanitize.test.sh` `115 passed, 0 failed`, `memory-gate.test.sh` `PASS`.

Updated `docs/memory-leaks.md` to record the verified `bayan lsp` and `bayan mcp` bounds and `ci.yml`'s `leak-shapes-linux-x64` (`--leak-shapes` + `--tools`) job.
