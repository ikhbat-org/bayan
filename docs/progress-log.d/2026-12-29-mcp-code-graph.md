# 2026-12-29: Wave 3.1 Phase 1 — Bayān MCP Code-Graph & Standard Handshake

Implemented Wave 3.1 Phase 1 on `feat/wave3-mcp-code-graph`:
- Added standard MCP `initialize` / `notifications/initialized` handshake (`2024-11-05`, `2025-03-26`, `2025-06-18`, `2025-11-25`, plus `ping`) in `tools/mcp/src/server/server.byn` alongside stateless `2026-07-28` (`server/discover`).
- Fixed `tools/mcp/src/transport/transport.byn` so stdin read errors log and exit 1 (`hasReadFailed`).
- Implemented Q1328 lookup in `src/driver/mcp.byn` (`$BAYAN_MCP` > sibling `bayan-mcp` beside `bayan` binary / resolved symlink > `PATH`), with unit test `src/driver/mcp.test.byn`.
- Added compiler-backed `bayan query` (`src/driver/query.byn`, `src/driver/query.test.byn`) and exposed read-only MCP code-graph tools `symbols`, `definition`, `references`, and `callees` with deterministic JSON, full AST declaration line ranges, cycle-safe BFS, and `limit`/`maxBytes` token caps.
- Updated `docs/tooling.md`, regenerated `bootstrap/bayan.c`, and added transcript replay sessions (`standard-handshake`, `initialize-negotiate`, `code-graph`).
