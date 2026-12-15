#!/usr/bin/env bash
# Installs the pinned zig (.zig-version, through scripts/ci/install-zig.sh and its checksums) on this host and puts it on PATH:
# a symlink <bin>/zig and, once, a PATH line for <bin> in ~/.bash_profile, ~/.bash_login or ~/.profile, the first that
# exists (bash login shells read only that one: `wsl -- bash -lc`, `su - bt -c`).
#   bash scripts/hosts/install-zig.sh [--dir DIR] [--bin BIN]
# DIR default $HOME/bayan-tools/zig, BIN default $HOME/.local/bin. Ends with scripts/hosts/env-check.sh --zig on the new PATH.
# Exit 0 installed or already there, 1 install failed, 2 usage error or the check failed.
set -u
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
dir="$HOME/bayan-tools/zig"; bin="$HOME/.local/bin"
while [ $# -gt 0 ]; do
  case "$1" in
    (--dir) [ $# -ge 2 ] || { echo "install-zig: --dir expects a directory" >&2; exit 2; }; dir=$2; shift 2 ;;
    (--bin) [ $# -ge 2 ] || { echo "install-zig: --bin expects a directory" >&2; exit 2; }; bin=$2; shift 2 ;;
    (*) echo "install-zig: unexpected argument '$1' (--dir DIR, --bin BIN)" >&2; exit 2 ;;
  esac
done
pin=$(tr -d ' \r\n' < "$root/.zig-version")
# an earlier install of the pin is reused (scripts/ci/install-zig.sh always downloads)
zbin=""
for d in "$dir"/zig-*-"$pin"; do
  [ -x "$d/zig" ] && [ "$("$d/zig" version 2>/dev/null)" = "$pin" ] && { zbin=$d; break; }
done
if [ -z "$zbin" ]; then
  zbin=$(bash "$root/scripts/ci/install-zig.sh" "$dir") || { echo "install-zig: scripts/ci/install-zig.sh failed" >&2; exit 1; }
fi
mkdir -p "$bin" || exit 1
ln -sfn "$zbin/zig" "$bin/zig" || exit 1
line="export PATH=\"$bin:\$PATH\"  # bayan: pinned zig (scripts/hosts/install-zig.sh)"
# bash -l reads the first of these that exists, so the line goes there
prof=$HOME/.profile
for p in "$HOME/.bash_profile" "$HOME/.bash_login"; do [ -f "$p" ] && { prof=$p; break; }; done
grep -qF "# bayan: pinned zig" "$prof" 2>/dev/null || printf '%s\n' "$line" >> "$prof"
PATH="$bin:$PATH" bash "$root/scripts/hosts/env-check.sh" --zig
