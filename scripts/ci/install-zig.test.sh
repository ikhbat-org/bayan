#!/usr/bin/env bash
# Tests scripts/ci/install-zig.sh against a fake download, and its wiring in .github/workflows/.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
script="$root/scripts/ci/install-zig.sh"
tmp="$root/tmp/install-zig-test"
rm -rf "$tmp"
mkdir -p "$tmp"
trap 'rm -rf "$tmp"' EXIT
fail() { echo "FAIL: $1" >&2; exit 1; }
unset RUNNER_ARCH
sha() { if command -v sha256sum >/dev/null; then sha256sum "$1" | cut -d' ' -f1; else shasum -a 256 "$1" | cut -d' ' -f1; fi; }

case "$(uname -s)-$(uname -m)" in
  Linux-x86_64) target=x86_64-linux ;;
  Darwin-arm64) target=aarch64-macos ;;
  *) echo "SKIP: no fake archive for $(uname -s)-$(uname -m)"; exit 0 ;;
esac
name="zig-$target-0.17.0"

# A fake release: a tarball whose zig prints its version.
mkdir -p "$tmp/src/$name" "$tmp/site/0.17.0"
printf '#!/bin/sh\necho 0.17.0\n' > "$tmp/src/$name/zig"; chmod +x "$tmp/src/$name/zig"
tar -cJf "$tmp/site/0.17.0/$name.tar.xz" -C "$tmp/src" "$name"
good="$(sha "$tmp/site/0.17.0/$name.tar.xz")"

# The pinned sum does not match the fake archive: refused, archive removed, nothing unpacked.
if out="$(ZIG_BASE_URL="file://$tmp/site" "$script" "$tmp/bad" 2>&1)"; then fail "a mismatched archive was installed"; fi
grep -q "sha256 mismatch for $name.tar.xz" <<<"$out" || fail "no mismatch message: $out"
[ ! -e "$tmp/bad/$name.tar.xz" ] && [ ! -e "$tmp/bad/$name" ] || fail "a mismatched archive was left or unpacked"

# The matching sum: unpacked, its zig runs, stdout is the bin directory only.
bin="$(ZIG_BASE_URL="file://$tmp/site" ZIG_SHA256="$good" "$script" "$tmp/good" 2>"$tmp/err")" || fail "matching archive refused: $(cat "$tmp/err")"
[ "$bin" = "$tmp/good/$name" ] || fail "stdout was '$bin'"
[ "$("$bin/zig" version)" = 0.17.0 ] || fail "installed zig does not run"
grep -qx 0.17.0 "$tmp/err" || fail "zig version not reported on stderr"
[ ! -e "$tmp/good/$name.tar.xz" ] || fail "archive not removed after unpacking"

# Already installed at the right version: reuses it without downloading, still prints bin dir and version.
bin2="$(ZIG_BASE_URL="file://$tmp/nonexistent" "$script" "$tmp/good" 2>"$tmp/err2")" || fail "cached install was not reused: $(cat "$tmp/err2")"
[ "$bin2" = "$bin" ] || fail "cached stdout was '$bin2', want '$bin'"
grep -qx 0.17.0 "$tmp/err2" || fail "cached zig version not reported on stderr"

# A destination path holding a backslash, as Windows runners' RUNNER_TEMP does.
ZIG_BASE_URL="file://$tmp/site" ZIG_SHA256="$good" "$script" "$tmp/back\\slash" >/dev/null 2>"$tmp/err" || fail "backslash path refused: $(cat "$tmp/err")"

# The download is retried, on any error where curl can (a fake curl logs its arguments, then runs the real one).
mkdir -p "$tmp/curlshim"; real_curl="$(command -v curl)"
printf '#!/bin/sh
[ "$1" = --help ] || echo "$*" >> "%s"
exec "%s" "$@"
' "$tmp/curl.log" "$real_curl" > "$tmp/curlshim/curl"; chmod +x "$tmp/curlshim/curl"
PATH="$tmp/curlshim:$PATH" ZIG_BASE_URL="file://$tmp/site" ZIG_SHA256="$good" "$script" "$tmp/retry" >/dev/null 2>"$tmp/err" || fail "the retry run failed: $(cat "$tmp/err")"
grep -e '--retry 5 ' "$tmp/curl.log" >/dev/null || fail "the download is not retried 5 times: $(cat "$tmp/curl.log")"
if "$real_curl" --help all 2>/dev/null | grep -e --retry-all-errors >/dev/null; then
  grep -e --retry-all-errors "$tmp/curl.log" >/dev/null || fail "curl has --retry-all-errors but the download does not pass it: $(cat "$tmp/curl.log")"
fi

# A host with no pinned build is refused by name.
mkdir -p "$tmp/shim"; printf '#!/bin/sh\ncase "$1" in -s) echo Plan9;; -m) echo mips;; esac\n' > "$tmp/shim/uname"; chmod +x "$tmp/shim/uname"
if out="$(PATH="$tmp/shim:$PATH" "$script" "$tmp/none" 2>&1)"; then fail "an unknown host was accepted"; fi
grep -q "no pinned zig 0.17.0 for Plan9-mips" <<<"$out" || fail "no unknown-host message: $out"

# Every pinned platform, through a fake uname: the archive name asked for and the unpacked directory. RUNNER_ARCH wins over uname -m.
host_row() { # os machine runner_arch target ext
  local d="$tmp/row-$1-$2-${3:-none}" n="zig-$4-0.17.0" b
  mkdir -p "$d/shim" "$d/src/$n" "$d/site/0.17.0"
  printf '#!/bin/sh\ncase "$1" in -s) echo %s;; -m) echo %s;; esac\n' "$1" "$2" > "$d/shim/uname"; chmod +x "$d/shim/uname"
  printf '#!/bin/sh\necho 0.17.0\n' > "$d/src/$n/zig"; chmod +x "$d/src/$n/zig"
  if [ "$5" = zip ]; then (cd "$d/src" && zip -qr "$d/site/0.17.0/$n.zip" "$n"); else tar -cJf "$d/site/0.17.0/$n.tar.xz" -C "$d/src" "$n"; fi
  b="$(PATH="$d/shim:$PATH" RUNNER_ARCH="$3" ZIG_BASE_URL="file://$d/site" ZIG_SHA256="$(sha "$d/site/0.17.0/$n.$5")" "$script" "$d/dest" 2>/dev/null)" \
    || fail "$1 $2 ${3:-no RUNNER_ARCH} was refused for $4"
  [ "$b" = "$d/dest/$n" ] || fail "$1 $2 ${3:-no RUNNER_ARCH}: stdout was '$b', want $n"
}
host_row Linux x86_64 "" x86_64-linux tar.xz
host_row Linux aarch64 "" aarch64-linux tar.xz
host_row Darwin arm64 "" aarch64-macos tar.xz
host_row Darwin x86_64 "" x86_64-macos tar.xz
host_row MINGW64_NT-10.0 x86_64 "" x86_64-windows zip
host_row MINGW64_NT-10.0 aarch64 "" aarch64-windows zip
host_row MSYS_NT-10.0 arm64 "" aarch64-windows zip
host_row CLANGARM64_NT-10.0 arm64 ARM64 aarch64-windows zip
host_row UCRT64_NT-10.0 x86_64 "" x86_64-windows zip
host_row MINGW64_NT-10.0 x86_64 ARM64 aarch64-windows zip
host_row MINGW64_NT-10.0 aarch64 X64 x86_64-windows zip
host_row Linux x86_64 ARM64 aarch64-linux tar.xz
host_row Darwin arm64 X64 x86_64-macos tar.xz

# A .zig-version the sums are not for is refused before anything is downloaded.
mkdir -p "$tmp/repo/scripts/ci"; cp "$script" "$tmp/repo/scripts/ci/"; echo 0.18.0 > "$tmp/repo/.zig-version"
if out="$(ZIG_BASE_URL="file://$tmp/site" "$tmp/repo/scripts/ci/install-zig.sh" "$tmp/other" 2>&1)"; then fail "a .zig-version without sums was installed"; fi
grep -q ".zig-version is 0.18.0 but the sums here are for 0.17.0" <<<"$out" || fail "no version-mismatch message: $out"
[ ! -e "$tmp/other" ] || fail "something was downloaded for an unpinned version"

# Wiring: no workflow uses a Node 20 action; every workflow gets zig only through install-zig.sh (the pinned version).
# zig_ok <workflow>: outside comments and step names, no line installs zig but through scripts/ci/install-zig.sh: no action
# (`uses: ...zig`), no download (a URL naming zig) and no package manager's install of it. Running the installed zig
# (`zig version`, `zig cc`) is fine.
zig_ok() {
  ! grep -vE '^[[:space:]]*(#|- name:)' "$1" | grep -v 'scripts/ci/install-zig' \
    | grep -iE 'uses:.*zig|https?://[^ ]*zig|(brew|apt|apt-get|choco|scoop|winget|snap|pip|pip3|npm|dnf|yum|pacman|port|nix-env)( [^ ]*)* (install|-S|add)( [^ ]*)* [^ ]*zig' >/dev/null
}
printf 'steps:\n  - uses: mlugg/setup-zig@v2\n' > "$tmp/bad1.yml"
printf 'steps:\n  - run: curl -O https://ziglang.org/download/0.17.0/zig-linux-x86_64-0.17.0.tar.xz\n' > "$tmp/bad2.yml"
printf 'steps:\n  - run: brew install zig\n' > "$tmp/bad3.yml"
printf 'steps:\n  - run: bash scripts/ci/install-zig.sh "$RUNNER_TEMP/zig"\n' > "$tmp/good.yml"
printf 'steps:\n  - run: choco install -y zig\n' > "$tmp/bad4.yml"
printf 'steps:\n  - run: |\n      zig version\n      zig cc -o a a.c\n' > "$tmp/good2.yml"
zig_ok "$tmp/good2.yml" || fail "zig_ok refuses a step that runs the installed zig"
for b in bad1 bad2 bad3 bad4; do ! zig_ok "$tmp/$b.yml" || fail "zig_ok accepts $b"; done
zig_ok "$tmp/good.yml" || fail "zig_ok refuses the pinned install"
for wf in "$root"/.github/workflows/*.yml; do
  zig_ok "$wf" || fail "$wf installs zig other than through scripts/ci/install-zig.sh"
  ! grep -qE "uses: actions/(checkout|setup-dotnet|upload-artifact|download-artifact)@v4" "$wf" || fail "$wf still pins a Node 20 action"
done
for wf in ci laws-nightly mutation release; do
  grep -q "scripts/ci/install-zig.sh" "$root/.github/workflows/$wf.yml" || fail "$wf.yml does not run install-zig.sh"
done
echo PASS
