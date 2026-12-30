# Bayān MCP (`bayan-mcp`)

This workspace uses the project-scoped `bayan` MCP server (`bayan mcp`). Use its tools for Bayān code navigation and diagnostics instead of grepping raw `.byn` files when a semantic query fits:

- **Diagnostics:** `check` for structured compiler diagnostics (and `fixes` suggestions).
- **Navigation & structure:** `outline`, `symbols`, `definition`, `references`, `hover`, `unused`.
- **Write tools:** `format` and `fix` are disabled by default (read-only server); only available when `--allow-write` is passed in `mcp_config.json`.
- **Scope:** Keep this plugin in Bayān project workspaces (`.agents/plugins/bayan/`), not in global `~/.gemini/config/mcp_config.json`, so it does not load in non-Bayān projects.
