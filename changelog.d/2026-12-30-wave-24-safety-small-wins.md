section: Added

- Warning `BYN8901` (`needlessUnsafe`) with a machine-applicable fix-it removing `unsafe because "…" { … }` wrappers that contain no unsafe operation (Spec 032 R1).
- `--sanitize [address|undefined|thread|leak,...]` flag on `bayan build`, `bayan run`, and `bayan test`, plus `BAYAN_CFLAGS_EXTRA` environment variable support with isolated build-cache keys (Plan 020 step 11).
- Emitted-C static linter `tools/clint.byn` and `-O2` clang/gcc non-null trap verifier `scripts/hardening/nonnull-o2.sh` (Plan 020 step 9, Spec 032 R10).
- Complete runtime libc boundary audit (`docs/security/runtime-libc-audit.md`) with automated libc/Zig pin, `setlocale`, and sentinel-surface checks (`scripts/ci/runtime-libc-audit.test.sh`), interior-NUL rejection in `Env.get`, and tightened `errno`/clock checks in `runtime/bayan-rt.c` (Plan 006 W1).
