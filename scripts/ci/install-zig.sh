#!/usr/bin/env bash
# Installs the pinned zig into DEST and prints its bin directory; checks the archive's sha256 first.
# Replaces mlugg/setup-zig, whose latest release (v2.2.1) still runs on Node 20.
# Usage: install-zig.sh DEST   (RUNNER_ARCH X64|ARM64 picks the architecture over uname; tests only: ZIG_BASE_URL replaces https://ziglang.org/download, ZIG_SHA256 the pinned sum)
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
sums_for=0.17.0  # the release the sums below belong to
version="$(tr -d '[:space:]' < "$root/.zig-version")"
if [ "$version" != "$sums_for" ]; then
  echo "install-zig: .zig-version is $version but the sums here are for $sums_for; copy $version's from https://ziglang.org/download/index.json" >&2
  exit 1
fi
dest="${1:?usage: install-zig.sh DEST}"
base="${ZIG_BASE_URL:-https://ziglang.org/download}"

# The runner's architecture when GitHub sets it (an x64 Git Bash on windows-11-arm still wants arm64 zig), else uname.
case "${RUNNER_ARCH:-}" in
  X64)   arch=x86_64 ;;
  ARM64) arch=arm64 ;;
  *)     arch="$(uname -m)" ;;
esac

# From https://ziglang.org/download/index.json, release 0.17.0.
case "$(uname -s)-$arch" in
  Linux-x86_64)                          target=x86_64-linux;    ext=tar.xz; sum=1cbe9df9f27e6b78d14ccbca43b6703a404ef79ef1c463de901d7f088d4e2026 ;;
  Linux-aarch64|Linux-arm64)             target=aarch64-linux;   ext=tar.xz; sum=9e8d11661d4ae3bd57702a3832781e23ad151dde5798e16a5ccd503f65234ff8 ;;
  Darwin-arm64)                          target=aarch64-macos;   ext=tar.xz; sum=b607e9b9234790a008116ae5bdb71c6243b84b9fb42a53a9e70fde41c06c536a ;;
  Darwin-x86_64)                         target=x86_64-macos;    ext=tar.xz; sum=4f9a1c5269aa17ebda5e6d3c2b89d6cbf36f7d2b22a0306e9ab98f25f95529c6 ;;
  # Git Bash and MSYS2: uname -s follows MSYSTEM (MINGW64_NT, MSYS_NT, CLANGARM64_NT, UCRT64_NT, ...)
  MINGW*-x86_64|MSYS*-x86_64|CLANG*-x86_64|UCRT*-x86_64) target=x86_64-windows; ext=zip; sum=b5663f69581dcf391293fbf16c06cb80d81d806545ce618b4d0bab7f0eb8c428 ;;
  MINGW*-aarch64|MINGW*-arm64|MSYS*-aarch64|MSYS*-arm64|CLANG*-aarch64|CLANG*-arm64|UCRT*-aarch64|UCRT*-arm64) target=aarch64-windows; ext=zip; sum=0a59d91fa1cb40cf068e9b0954434ce973500c7a2ea749f1e01af62cdab52d26 ;;
  *) echo "install-zig: no pinned zig $version for $(uname -s)-$arch" >&2; exit 1 ;;
esac
name="zig-$target-$version"
sum="${ZIG_SHA256:-$sum}"

# Skip download if the pinned version is already present (e.g. restored from CI cache).
zig_bin=""
if [ -x "$dest/$name/zig" ]; then zig_bin="$dest/$name/zig"
elif [ -x "$dest/$name/zig.exe" ]; then zig_bin="$dest/$name/zig.exe"; fi
if [ -n "$zig_bin" ] && [ "$("$zig_bin" version 2>/dev/null || true)" = "$version" ]; then
  echo "$version" >&2
  echo "$dest/$name"
  exit 0
fi

mkdir -p "$dest"
archive="$dest/$name.$ext"
# a reset connection (macOS run 45633022865: curl 56) is retried too where curl has --retry-all-errors (7.71 and later)
retry=(--retry 5 --retry-delay 2)
if curl --help all 2>/dev/null | grep -e --retry-all-errors >/dev/null; then retry+=(--retry-all-errors); fi
curl -fsSL "${retry[@]}" -o "$archive" "$base/$version/$name.$ext"
if command -v sha256sum >/dev/null; then got="$(sha256sum < "$archive" | cut -d' ' -f1)"; else got="$(shasum -a 256 < "$archive" | cut -d' ' -f1)"; fi # stdin: GNU sha256sum prefixes the sum with \ when the path holds one (Windows runners)
if [ "$got" != "$sum" ]; then
  echo "install-zig: sha256 mismatch for $name.$ext: got $got, want $sum" >&2
  rm -f "$archive"; exit 1
fi
case "$ext" in
  # A windows-latest image without unzip (PR #11 run 48341689592, exit 127): Windows' own bsdtar reads zip.
  zip) if command -v unzip >/dev/null; then unzip -q -o "$archive" -d "$dest"
       else "$(cygpath -u "$SYSTEMROOT")/System32/tar.exe" -xf "$(cygpath -w "$archive")" -C "$(cygpath -w "$dest")"; fi ;;
  *)   tar -xJf "$archive" -C "$dest" ;;
esac
rm -f "$archive"
"$dest/$name/zig" version >&2
echo "$dest/$name"
