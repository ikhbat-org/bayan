# 2026-12-30: Wave 3.1 `bayan-mcp` release bundling, incremental index cache, and `unused` tool

Completed the remaining Wave 3.1 (`bayan-mcp` code-graph) deliverables on branch `feat/wave-31-mcp-bundling-cache`:

- **Release archive bundling:** Updated `.github/workflows/release.yml` and `scripts/release/package.sh` to build `bayan-mcp` (`bayan-mcp.exe` on Windows) alongside `bayan` and `bayan-lsp`, enforce glibc 2.28 symbol checks on Linux and machine-header validation across all 6 release targets, and bundle `bayan-mcp` inside every release archive. Updated `scripts/release/package.test.sh`, `scripts/release/release-workflow.test.sh`, and `docs/tooling.md`.
- **Incremental index caching:**
  - `src/driver/query.byn`: extracted a serializable single-pass `QIndex` (`symbols`, `funcNodes`, `edges`, `staticRefs`) cached at `<BAYAN_CACHE>/v1/query/<sha256>.idx` (keyed by compiler stamp + bounded workspace/dependency walk + per-file Arena-scoped SHA-256 content hashes, with `CACHEDIR.TAG`, atomic `.tmp` rename, 24 h stale-temp sweep, 64-entry LRU eviction, and `BAYAN_QUERY_CACHE=off` opt-out). Unchanged workspaces reuse the cached index across all code-graph operations without re-parsing or re-checking.
  - `tools/mcp/src/server/server.byn`: added `QueryCache`, a bounded fixed-buffer in-memory response cache (32 entries / 128 KiB allocated once in `General`, zero reallocation in per-request arenas, automatically released on exit and invalidated on workspace stat-stamp changes or write tool runs).
- **`unused` code-graph tool:** Added `bayan query unused` (`src/driver/query.byn`, `src/driver/main.byn`) and the read-only `unused` MCP tool (`tools/mcp/src/server/server.byn`) returning deterministic, `limit`/`maxBytes`-capped JSON of unreferenced internal (non-public) declarations, plus transcript replay coverage (`tests/tooling/mcp/code-graph-unused/`) and cache/invalidation verification (`tests/tooling/mcp/cache.test.sh`).
- **Bootstrap:** Regenerated `bootstrap/bayan.c` on `wp1` (`230f0cb3af`).

Verification:
- Local: `scripts/release/package.test.sh` PASS, `scripts/release/release-workflow.test.sh` PASS, `.github/workflows/release.yml` YAML valid, `scripts/docs/check.sh` PASS.
- `wp1`: `tests/tooling/mcp/replay.sh` (32/32 sessions pass), `tests/tooling/mcp/replay.sh --driver` (32/32 sessions pass through `bayan mcp`), `tests/tooling/mcp/cache.test.sh` PASS (on-disk cache hit/parity/invalidation + `tools/mcp/src/server` 17 passed), `tests/tooling/mcp/bound.sh` PASS (`bayan-mcp` 2,956 -> 3,004 KB / +48 KB growth; `bayan mcp` 3,004 -> 3,004 KB / 0 KB growth; 100x1 MB blank lines 3,588 KB; all <= 8,192 KB bound / < 1,024 KB growth).
