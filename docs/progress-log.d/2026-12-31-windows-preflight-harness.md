# 2026-12-31 — Fix Windows `wp1` preflight harness (`memory-gate` and `nightly-modes`)

## Summary
- `scripts/release/memory-gate.sh`: on `MINGW*|MSYS*|CYGWIN*`, accept `1 passed` + `1 (pending|skipped)` for T12 inputs-hash (`TheInputsHashDoesNotFollowLinks-2` is `macos linux` only); Unix keeps strict `2 passed`.
- `scripts/pinned-bayan.test.sh`: use `bin/bayan.exe` on `MINGW*|MSYS*|CYGWIN*` to match `scripts/pinned-bayan.sh:31`.
- `scripts/release/peak-rss.{sh,ps1}`: resolve `$1` via `command -v` + `.exe` + `cygpath -w` on Windows and switch `peak-rss.ps1` from `param(...)` to `$args` with `Get-Command` fallback (fixing `sh -c` `-Command` binding and `Win32Exception` in `tests/tooling/mcp/bound.sh`).
- `scripts/ci/nightly-modes.sh`: on Windows for non-`#!` executables, run/wait via native `System.Diagnostics.Process` (`win-run.ps1`) so `abort()` exit code `0xC0000409` (`3221226505` / `-1073740791`) maps to `134` instead of MSYS2 `wait`'s `127`.
- `tools/selfhost/result-cache.byn`: use `cygpath -w` in `resolveCommand`, `NUMBER_OF_PROCESSORS` instead of `getconf` on Windows, and handle Windows drive/UNC roots and `\` separators across path normalization and walking.

## Verification
- Local macOS: `memory-gate.test.sh` PASS, `pinned-bayan.test.sh` PASS, `peak-rss.test.sh` ok, `nightly-modes.test.sh` ok, `result-cache.byn` check + 2 unit tests pass.
- Full verification via `scripts/release/preflight.sh --host wsl,wp1`.
