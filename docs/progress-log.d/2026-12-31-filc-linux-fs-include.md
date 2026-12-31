# 2026-12-31 — Guard `<linux/fs.h>` include for Fil-C

## Summary
- Guarded `#include <linux/fs.h>` in `runtime/bayan-rt.c` (and synced `bootstrap/bayan-rt.c`) with `#if defined(__has_include)` / `#if __has_include(<linux/fs.h>)` so Fil-C builds fall back to the existing `BYN_FS_IOC_GETFLAGS` / `FS_CASEFOLD_FL` definitions instead of failing C compilation on 973/1003 `filc` preflight cases.

## Verification
- `bash scripts/hosts/run.sh --host wp1 --ref HEAD regen` on `wp1`: `rc=0` (45s), only `bootstrap/bayan-rt.c` changed.
