#!/usr/bin/env bash
# Prints the BAYAN_CC value that builds a Linux release binary against glibc 2.28 (decision 034): the pinned zig cc with the
# target `<arch>-linux-gnu.2.28`. Usage: glibc-cc.sh <linux-x64|linux-arm64> [zig path, default: zig on PATH]
# release.yml sets BAYAN_CC to it for the stage 2 and bayan-lsp builds only; a user's `bayan build` is unchanged (no -target
# for the host, src/driver/cc.byn ccFlags). The path is absolute because the driver refuses a relative BAYAN_CC.
set -euo pipefail
[ $# -ge 1 ] && [ $# -le 2 ] || { echo "usage: $0 <linux-x64|linux-arm64> [zig]" >&2; exit 2; }
case "$1" in
  linux-x64)   triple=x86_64-linux-gnu.2.28 ;;
  linux-arm64) triple=aarch64-linux-gnu.2.28 ;;
  *) echo "glibc-cc: no glibc target for '$1' (linux-x64, linux-arm64)" >&2; exit 2 ;;
esac
zig="${2:-$(command -v zig || true)}"
[ -n "$zig" ] || { echo "glibc-cc: no zig on PATH" >&2; exit 2; }
case "$zig" in /*) ;; *) echo "glibc-cc: zig path must be absolute: $zig" >&2; exit 2 ;; esac
case "$zig" in *" "*) echo "glibc-cc: BAYAN_CC is split on spaces; zig path has one: $zig" >&2; exit 2 ;; esac
echo "$zig cc -target $triple -mcpu=baseline"
