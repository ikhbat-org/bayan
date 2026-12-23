## 2026-12-23: `bayan cc` phase B, and the bundled toolchain measured (spec 034)

`bayan build` and `bayan cc` now share one named refusal, BYN4004. `bayan cc` takes `--cpu` and uses the build's zig cache.
`bayan build --link-object` links the object files `bayan cc -c` makes (Q1419 asks which other commands should). Law L080
(proposed) says the two commands give the C compiler the same flags. Q1409 (`.byn` inputs) has a recommendation: stay C-only.

For phase C, `docs/specs/034-bayan-cc/034-toolchain.md` has the sizes, the discovery order, Apple's terms and the licenses. A
Mac without zig on `PATH` built ten `run/` programs for linux-x64 with only LLVM's clang and lld and the musl that
`tools/link-inputs/musl.byn` builds; all gave the expected output on Linux. mingw-w64 and macOS stubs are not started.
