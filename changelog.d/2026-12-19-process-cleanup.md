section: Added
- `Process.cleanup = f`: a restore hook that runs at most once when `main` returns or fails, on a panic (after `Panic.handler`) and on an unclaimed SIGINT, SIGTERM, SIGHUP or SIGQUIT (or a Windows console event), before the process ends by the signal. Set it beside `Panic.handler` in the leading statements of `main` (§7.6).
