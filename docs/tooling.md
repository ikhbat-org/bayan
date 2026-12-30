# Tooling

Version: 0.5.10-dev (matches `bayan --version`)

Tools that sit beside the compiler. Plan 021 (`docs/plans/2026-11-27-021-tooling.md`) is where they are planned.

## The agent loop

An agent (an LLM or a script) that edits Bayān code runs one loop after each edit:

```sh
bayan format <path> && bayan check --diagnostics json <path>
```

`format` settles the layout first, so the spans in the diagnostics point at the text the agent reads next. `check` prints one JSON object per diagnostic on stderr (spec §21.2) and exits 0 when there are none. The agent fixes the first error, preferring a `fixes` entry when one is given, and runs the loop again. `mismatch` and `related` (when present) name the expected and actual types or effects and the other places involved, such as where a borrow starts or where a narrowing ends. A `???` typed hole (spec §3.6a) asks the compiler for the type expected at a position: BYN2365 names it. The `check` tool of `bayan-mcp` (below) runs the same `check`.

## MCP server (`bayan-mcp`)

**Experimental.** Its tools, arguments and results may change in any release. `bayan-mcp` is a Model Context Protocol server written in
Bayān, under `tools/mcp/`. It speaks MCP over stdio and runs the `bayan` CLI for the client. `bayan mcp [args]` runs it too (the
driver shim, below).

### Build and run

```
bayan build --package tools/mcp/src -o <out>/bayan-mcp tools/mcp/src/app
<out>/bayan-mcp [--root <dir>] [--allow-write]
```

- `--root <dir>`: every `path` argument must resolve inside this directory. The default is the server's working directory.
- `--allow-write`: adds the `format` and `fix` tools. Without it they are not listed, and a call to either gets `-32602`
  "Unknown tool".

The server runs `$BAYAN_EXE` when that is set and not empty, and otherwise `bayan` on `PATH`. It reads newline-delimited JSON-RPC on
stdin and writes one compact JSON object per line on stdout. Logs go to stderr. A line over 1 MiB is skipped and answered with
`-32700` (`id: null`). End of input exits 0; a standard-input read error logs and exits 1.

### `bayan mcp`

`bayan mcp [--root <dir>] [--allow-write]` (experimental, `src/driver/mcp.byn`) starts the server with the arguments after `mcp`
and relays stdin to it and its stdout and stderr back, line by line as they come, until it exits; the server's exit code is the
command's. The server lookup order (Q1328) is `$BAYAN_MCP` when set and not empty, else `bayan-mcp` (`.exe` on Windows) beside
the running `bayan` binary (or beside its resolved symlink target), else `bayan-mcp` on `PATH`. When it is not found, `bayan mcp`
prints a usage error and exits 2. The driver has no `exec`, so the server runs as a child process (`Io.start`). Release archives
ship `bayan-mcp` (`.exe` on Windows) beside `bayan` and `bayan-lsp`, so `bayan mcp` works out of the box after unpacking; to build
from source, run the command above.

### Tools

| Tool | Arguments | Runs | Result | Not an error |
|---|---|---|---|---|
| `check` | `path` | `bayan check --diagnostics json <path>` | `{exitCode, diagnostics}`, each diagnostic the JSON object the CLI prints; `truncated: true` when the 64 KiB capture cut some | exit 0, 1 |
| `explain` | `code` (`BYN` and four digits) | `bayan explain <code>` | `{exitCode, text}` | exit 0 |
| `test` | `path`, `only`? (not starting with `-`) | `bayan test <path> [--only <only>]` | `{exitCode, output}` | exit 0, 3 |
| `format_check` | `path` | `bayan format --check <path>` | `{exitCode, output}` | exit 0, 1 |
| `symbols` | `path`, `query`?, `kind`?, `file`?, `limit`?, `maxBytes`? | `bayan query symbols <path> ...` | `{total, truncated, symbols}`: deterministic declarations with `name`, `qualified`, `kind`, `container`?, `visibility`, `file`, `line`, `endLine`, `signature` | exit 0 |
| `definition` | `path`, `symbol`, `kind`?, `limit`?, `maxBytes`? | `bayan query definition <path> --symbol <symbol> ...` | `{symbol, total, truncated, definitions}`: exact compiler-resolved definition locations | exit 0 |
| `references` | `path`, `symbol`, `depth`? (1..8), `limit`?, `maxBytes`? | `bayan query references <path> --symbol <symbol> ...` | `{symbol, depth, total, truncated, definitions, references, impactedFiles}`: inbound callers and symbol/type references | exit 0 |
| `callees` | `path`, `symbol`, `depth`? (1..8), `limit`?, `maxBytes`? | `bayan query callees <path> --symbol <symbol> ...` | `{symbol, depth, total, truncated, sources, callees, impactedFiles}`: outbound callees and transitive file impact | exit 0 |
| `unused` | `path`, `kind`?, `file`?, `limit`?, `maxBytes`? | `bayan query unused <path> ...` | `{total, truncated, unused}`: unreferenced internal (non-public) declarations | exit 0 |
| `format` | `path` | `bayan format <path>` (with `--allow-write`) | `{exitCode, output}` | exit 0 |
| `fix` | `path` | `bayan fix <path>` (with `--allow-write`) | `{exitCode, output}` | exit 0 |

A relative `path` is taken against the root. A path that is empty, holds a NUL character, does not exist, or resolves (links followed)
outside the root gives `isError: true`. So does an argument that is missing, unknown or of the wrong type/range, any other exit
code, a child that cannot be started, and a child stopped by its timeout (120 s; `test` 600 s) or by a signal. Child output is returned unchanged; code-graph tools enforce both `limit` (1..200) and `maxBytes` (256..65536, default 16384) to
cap token output, and reuse an incremental workspace code-graph index cache (`<BAYAN_CACHE>/v1/query/`, bounded to 64 LRU entries,
bypassed when `BAYAN_QUERY_CACHE=off`) plus a bounded in-memory response cache in `bayan-mcp` (capped at 32 entries / 128 KiB in a
fixed buffer, invalidated automatically on workspace file edits). A success has one text item in `content` and, in `2025-06-18`+
and `2026-07-28`, the same JSON in `structuredContent`.

### Protocol revisions

The server speaks both standard stateful MCP and stateless MCP **2026-07-28**:

- **Standard MCP (`initialize` / `notifications/initialized`):** supports revisions `2024-11-05`, `2025-03-26`, `2025-06-18`, and
  `2025-11-25` (negotiating down to `2025-11-25` for other version strings). After `initialize`, clients send
  `notifications/initialized` (no reply) and call `ping`, `tools/list`, and `tools/call` without `params._meta`. Replies follow
  standard MCP framing (`protocolVersion`, `capabilities`, `serverInfo`; `structuredContent` on `2025-06-18`+).
- **Stateless `2026-07-28` (`server/discover`):** when `initialize` has not been called, every request carries `params._meta` with
  `io.modelcontextprotocol/protocolVersion` (`"2026-07-28"`) and `io.modelcontextprotocol/clientCapabilities`. Missing keys get
  `-32602`; any other version gets `-32022` "Unsupported protocol version" with `data: {supported: ["2026-07-28"], requested}`.
  Every result carries `resultType: "complete"` and `_meta["io.modelcontextprotocol/serverInfo"]`.

### Registering it with a client

Standard MCP clients (Antigravity, Claude Code, Cursor, Codex, and worker agents) that read an `mcpServers` JSON configuration
can run `bayan mcp` (or `bayan-mcp` directly):

```json
{
  "mcpServers": {
    "bayan": {
      "command": "/path/to/bayan",
      "args": ["mcp", "--root", "/path/to/project"]
    }
  }
}
```

Put `bayan-mcp` beside `bayan` (or set `BAYAN_MCP` / `BAYAN_EXE` in `env`). Add `"--allow-write"` to `args` to let the client
format and fix files.

#### Scoping to Bayān projects only (Antigravity)

Do **not** register `bayan-mcp` in global `~/.gemini/config/mcp_config.json` if you also work on non-Bayān repositories.
Instead, add a workspace plugin under `.agents/plugins/bayan/` in each Bayān repository (as in this repo):

```text
.agents/plugins/bayan/
├── plugin.json        # { "name": "bayan" }
├── mcp_config.json    # { "mcpServers": { "bayan": { "command": "bayan", "args": ["mcp"] } } }
└── rules/AGENTS.md    # Agent instructions for using bayan-mcp tools
```

Antigravity auto-discovers `.agents/plugins/` per workspace, so `bayan-mcp` and its rules load only inside Bayān projects.

### Tests

- `bash tests/tooling/mcp/replay.sh [--driver] [session...]` replays the transcript sessions in `tests/tooling/mcp/<name>/`.
  `BAYAN_UPDATE=1` rewrites their `out.jsonl`. `--driver` runs every session through `$BAYAN_EXE mcp` instead of the server. A
  session with a `bayan-on-path` file runs the server with `BAYAN_EXE` unset and `bayan` on `PATH`.
- `bayan test tests/cases --only 'cli/McpShimTests/'` checks `bayan help mcp`, the not-found usage error, and (Linux and macOS)
  that a reply and the server's exit reach the client while its stdin is still open.
- `bash tests/tooling/mcp/bound.sh` is the memory bound test: 2,000 requests, and 100 blank lines of 1 MB, stay under 8 MiB
  peak RSS. The release memory gate (`scripts/release/memory-gate.sh`) runs it.
- `bayan test --package tools/mcp/src tools/mcp/src/server` runs the test blocks for the framing, `_meta`, paths and diagnostic lines.
- `BAYAN_MCP` points the scripts at a built server; `BAYAN_EXE` names the compiler.

### Compiler memory report

Weekly report-only peak RSS measurements of the selfhost build of `src/driver`, cold `bayan check src/driver`, and any optional bootstrap stages (`SELFHOST_RSS_STAGES`) run via `BAYAN_EXE=... bash scripts/release/selfhost-rss.sh --report` (one `<name> <exit> <peakKB>` line per measurement, no baseline gate). Always offload to `wp1` via `scripts/hosts/run.sh --host wp1 script scripts/release/selfhost-rss.sh --report`; never run on the working machine.
